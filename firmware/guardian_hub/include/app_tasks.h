#ifndef APP_TASKS_H
#define APP_TASKS_H

#include <stdint.h>

typedef struct {
    uint8_t channel;
    uint8_t target_on;
    uint8_t safety_fault;
    uint16_t ttl_ms;
    uint32_t expected_revision;
    uint32_t received_at_ms;
} hub_control_request_t;

void app_tasks_start(void);
void Error_Handler(void);
uint8_t hub_control_request_submit(const hub_control_request_t *request);
/* Task-context only; channel faults are latched and coalesced without a queue. */
uint8_t hub_safety_trip_submit(uint8_t channel);

#endif
