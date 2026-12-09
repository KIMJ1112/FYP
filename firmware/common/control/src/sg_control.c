#include "sg_control.h"

#include <string.h>

static sg_control_result_t make_result(const sg_channel_state_t *state, uint8_t channel)
{
    sg_control_result_t result;
    result.accepted = 0u;
    result.result = SG_RESULT_REJECTED;
    result.reason = SG_REASON_NONE;
    result.channel = channel;
    result.relay_level = state->actuated;
    result.relay_level_changed = 0u;
    result.state_revision = state->state_revision;
    return result;
}

void sg_control_init(sg_control_t *control)
{
    if (control == NULL) {
        return;
    }
    memset(control, 0, sizeof(*control));
    for (uint8_t index = 0u; index < 2u; ++index) {
        control->channel[index].observed = SG_OBSERVED_UNKNOWN;
        control->channel[index].phase = SG_PHASE_UNKNOWN;
        control->channel[index].quality = SG_QUALITY_ERROR;
    }
}

uint8_t sg_control_set_limits(sg_control_t *control, uint8_t channel,
                              const sg_channel_limits_t *limits)
{
    if (control == NULL || limits == NULL || channel < 1u || channel > 2u) {
        return 0u;
    }
    sg_channel_limits_t *destination = &control->limits[channel - 1u];
    if (!limits->calibrated || limits->min_on_ma == 0u ||
        limits->max_on_ma <= limits->min_on_ma || limits->max_off_ma >= limits->min_on_ma) {
        memset(destination, 0, sizeof(*destination));
        return 0u;
    }
    *destination = *limits;
    destination->calibrated = 1u;
    return 1u;
}

sg_control_result_t sg_control_request(sg_control_t *control, uint8_t channel,
                                       uint8_t target_on, uint32_t expected_revision,
                                       uint16_t ttl_ms, uint32_t now_ms)
{
    sg_control_result_t result = {0};
    if (control == NULL || channel < 1u || channel > 2u || target_on > 1u) {
        result.result = SG_RESULT_REJECTED;
        result.reason = SG_REASON_INVALID;
        return result;
    }
    sg_channel_state_t *state = &control->channel[channel - 1u];
    result = make_result(state, channel);
    if (ttl_ms == 0u) {
        result.result = SG_RESULT_EXPIRED;
        result.reason = SG_REASON_STALE;
        return result;
    }
    if (expected_revision != state->state_revision) {
        result.reason = SG_REASON_STALE;
        return result;
    }
    if (target_on && state->lock_reason != SG_REASON_NONE) {
        result.reason = SG_REASON_LOCKED;
        return result;
    }
    if (target_on && !control->limits[channel - 1u].calibrated) {
        result.reason = SG_REASON_SENSOR_FAULT;
        return result;
    }

    state->requested = target_on;
    state->phase = SG_PHASE_PENDING;
    state->pending_since_ms = now_ms;
    ++state->state_revision;
    result.accepted = 1u;
    result.result = SG_RESULT_PENDING;
    result.reason = SG_REASON_NONE;
    result.state_revision = state->state_revision;
    result.relay_level_changed = (state->actuated != target_on);
    result.relay_level = target_on;
    state->actuated = target_on;
    return result;
}

sg_control_result_t sg_control_feedback(sg_control_t *control, uint8_t channel,
                                        uint8_t quality, int32_t current_ma,
                                        uint32_t now_ms)
{
    sg_control_result_t result = {0};
    if (control == NULL || channel < 1u || channel > 2u) {
        result.result = SG_RESULT_REJECTED;
        result.reason = SG_REASON_INVALID;
        return result;
    }
    sg_channel_state_t *state = &control->channel[channel - 1u];
    result = make_result(state, channel);
    if (state->phase != SG_PHASE_PENDING) {
        return result;
    }
    state->quality = quality;
    result.result = SG_RESULT_PENDING;
    if (quality != SG_QUALITY_VALID) {
        return result;
    }

    uint32_t elapsed = now_ms - state->pending_since_ms;
    const sg_channel_limits_t *limits = &control->limits[channel - 1u];
    uint8_t observed = (current_ma >= 0 && current_ma <= (int32_t)limits->max_off_ma)
                           ? SG_OBSERVED_OFF
                           : SG_OBSERVED_ON;
    if (!state->requested) {
        if (elapsed < 1000u) {
            return result;
        }
        if (observed != SG_OBSERVED_OFF) {
            state->lock_reason = SG_REASON_FEEDBACK;
            state->phase = SG_PHASE_LOCKED;
            state->requested = 0u;
            if (state->actuated) {
                state->actuated = 0u;
                result.relay_level_changed = 1u;
                result.relay_level = 0u;
            }
            ++state->state_revision;
            result.result = SG_RESULT_FAILED;
            result.reason = SG_REASON_FEEDBACK;
        } else {
            state->observed = SG_OBSERVED_OFF;
            state->phase = SG_PHASE_OFF;
            result.result = SG_RESULT_EXECUTED;
        }
    } else {
        if (elapsed < 300u) {
            return result;
        }
        if (!limits->calibrated || current_ma < (int32_t)limits->min_on_ma ||
            current_ma > (int32_t)limits->max_on_ma) {
            state->lock_reason = (current_ma > (int32_t)limits->max_on_ma)
                                     ? SG_REASON_OVERCURRENT
                                     : SG_REASON_FEEDBACK;
            state->phase = SG_PHASE_LOCKED;
            state->requested = 0u;
            state->observed = observed;
            if (state->actuated) {
                state->actuated = 0u;
                result.relay_level_changed = 1u;
                result.relay_level = 0u;
            }
            ++state->state_revision;
            result.result = SG_RESULT_FAILED;
            result.reason = state->lock_reason;
        } else {
            state->observed = SG_OBSERVED_ON;
            state->phase = SG_PHASE_ON;
            result.result = SG_RESULT_EXECUTED;
        }
    }
    result.state_revision = state->state_revision;
    return result;
}

sg_control_result_t sg_control_latch_fault(sg_control_t *control, uint8_t channel,
                                            uint8_t reason)
{
    sg_control_result_t result = {0};
    if (control == NULL || channel < 1u || channel > 2u || reason == SG_REASON_NONE) {
        result.result = SG_RESULT_REJECTED;
        result.reason = SG_REASON_INVALID;
        return result;
    }
    sg_channel_state_t *state = &control->channel[channel - 1u];
    result = make_result(state, channel);
    state->lock_reason = reason;
    state->requested = 0u;
    state->phase = SG_PHASE_LOCKED;
    ++state->state_revision;
    if (state->actuated) {
        state->actuated = 0u;
        result.relay_level_changed = 1u;
        result.relay_level = 0u;
    }
    result.result = SG_RESULT_FAILED;
    result.reason = reason;
    result.state_revision = state->state_revision;
    return result;
}

uint8_t sg_control_unlock(sg_control_t *control, uint8_t channel,
                          uint8_t locally_authorized, uint8_t measurements_healthy,
                          uint32_t healthy_duration_ms)
{
    if (control == NULL || channel < 1u || channel > 2u || !locally_authorized ||
        !measurements_healthy || healthy_duration_ms < 5000u) {
        return 0u;
    }
    sg_channel_state_t *state = &control->channel[channel - 1u];
    if (state->actuated != 0u || state->phase != SG_PHASE_LOCKED) {
        return 0u;
    }
    state->lock_reason = SG_REASON_NONE;
    state->requested = 0u;
    state->observed = SG_OBSERVED_UNKNOWN;
    state->quality = SG_QUALITY_STALE;
    state->phase = SG_PHASE_OFF;
    ++state->state_revision;
    return 1u;
}
