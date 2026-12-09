#ifndef SG_CONTROL_H
#define SG_CONTROL_H

#include <stdint.h>

#include "sg_wire_contract.h"

typedef struct {
    uint8_t calibrated;
    uint16_t min_on_ma;
    uint16_t max_on_ma;
    uint16_t max_off_ma;
} sg_channel_limits_t;

typedef struct {
    uint8_t requested;
    uint8_t actuated;
    uint8_t observed;
    uint8_t phase;
    uint8_t lock_reason;
    uint8_t quality;
    uint32_t state_revision;
    uint32_t pending_since_ms;
} sg_channel_state_t;

typedef struct {
    sg_channel_limits_t limits[2];
    sg_channel_state_t channel[2];
} sg_control_t;

typedef struct {
    uint8_t accepted;
    uint8_t result;
    uint8_t reason;
    uint8_t channel;
    uint8_t relay_level;
    uint8_t relay_level_changed;
    uint32_t state_revision;
} sg_control_result_t;

void sg_control_init(sg_control_t *control);
uint8_t sg_control_set_limits(sg_control_t *control, uint8_t channel,
                               const sg_channel_limits_t *limits);
sg_control_result_t sg_control_request(sg_control_t *control, uint8_t channel,
                                       uint8_t target_on, uint32_t expected_revision,
                                       uint16_t ttl_ms, uint32_t now_ms);
sg_control_result_t sg_control_feedback(sg_control_t *control, uint8_t channel,
                                        uint8_t quality, int32_t current_ma,
                                        uint32_t now_ms);
sg_control_result_t sg_control_latch_fault(sg_control_t *control, uint8_t channel,
                                            uint8_t reason);
uint8_t sg_control_unlock(sg_control_t *control, uint8_t channel,
                          uint8_t locally_authorized, uint8_t measurements_healthy,
                          uint32_t healthy_duration_ms);

#endif
