#include "sg_control.h"

#include <assert.h>
#include <stdio.h>

static sg_channel_limits_t calibrated_limits(void)
{
    sg_channel_limits_t limits = {
        .calibrated = 1u,
        .min_on_ma = 10u,
        .max_on_ma = 500u,
        .max_off_ma = 5u,
    };
    return limits;
}

int main(void)
{
    sg_control_t control;
    sg_control_init(&control);

    sg_control_result_t result = sg_control_request(&control, 1u, 1u, 0u, 1000u, 10u);
    assert(!result.accepted);
    assert(result.reason == SG_REASON_SENSOR_FAULT);
    assert(!result.relay_level);
    assert(control.channel[0].phase == SG_PHASE_UNKNOWN);

    sg_channel_limits_t invalid = calibrated_limits();
    invalid.max_off_ma = invalid.min_on_ma;
    assert(!sg_control_set_limits(&control, 1u, &invalid));
    assert(!control.limits[0].calibrated);

    sg_channel_limits_t limits = calibrated_limits();
    assert(sg_control_set_limits(&control, 1u, &limits));
    result = sg_control_request(&control, 1u, 1u, 1u, 1000u, 20u);
    assert(!result.accepted);
    assert(result.reason == SG_REASON_STALE);

    result = sg_control_request(&control, 1u, 1u, 0u, 0u, 20u);
    assert(result.result == SG_RESULT_EXPIRED);

    result = sg_control_request(&control, 1u, 1u, 0u, 1000u, 20u);
    assert(result.accepted && result.relay_level_changed && result.relay_level);
    assert(control.channel[0].phase == SG_PHASE_PENDING);

    result = sg_control_feedback(&control, 1u, SG_QUALITY_VALID, 100, 319u);
    assert(result.result == SG_RESULT_PENDING);
    result = sg_control_feedback(&control, 1u, SG_QUALITY_VALID, 100, 320u);
    assert(result.result == SG_RESULT_EXECUTED);
    assert(control.channel[0].phase == SG_PHASE_ON);
    assert(control.channel[0].observed == SG_OBSERVED_ON);

    result = sg_control_latch_fault(&control, 1u, SG_REASON_OVERCURRENT);
    assert(result.result == SG_RESULT_FAILED);
    assert(result.relay_level_changed && !result.relay_level);
    result = sg_control_request(&control, 1u, 1u, control.channel[0].state_revision,
                                1000u, 400u);
    assert(!result.accepted && result.reason == SG_REASON_LOCKED);
    assert(!sg_control_unlock(&control, 1u, 1u, 1u, 4999u));
    assert(sg_control_unlock(&control, 1u, 1u, 1u, 5000u));

    result = sg_control_request(&control, 1u, 1u, control.channel[0].state_revision,
                                1000u, 500u);
    assert(result.accepted && result.relay_level);
    result = sg_control_feedback(&control, 2u, SG_QUALITY_VALID, 1, 1000u);
    assert(result.reason == SG_REASON_NONE);

    puts("Control state-machine tests passed");
    return 0;
}
