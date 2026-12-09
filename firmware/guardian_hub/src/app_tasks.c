#include "app_tasks.h"
#include "hub_link.h"
#include "hub_sensors.h"

#include "stm32f4xx_hal.h"
#include "sg_control.h"

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"

enum {
    TASK_SAFETY = 0,
    TASK_CONTROL,
    TASK_SENSOR,
    TASK_LINK,
    TASK_HEALTH,
    TASK_COUNT,
};

static sg_control_t control_state;
static QueueHandle_t control_queue;
static TaskHandle_t task_handles[TASK_COUNT];
static uint8_t safety_trip_mask;
static volatile uint16_t stack_high_water_words[TASK_COUNT];

static void relay_write(uint8_t channel, uint8_t energized)
{
    GPIO_TypeDef *port = channel == 1u ? GPIOC : GPIOB;
    uint16_t pin = channel == 1u ? GPIO_PIN_7 : GPIO_PIN_6;
    HAL_GPIO_WritePin(port, pin, energized ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void apply_safety_trips(void)
{
    uint8_t pending;
    taskENTER_CRITICAL();
    pending = safety_trip_mask;
    safety_trip_mask = 0u;
    taskEXIT_CRITICAL();

    for (uint8_t channel = 1u; channel <= 2u; ++channel) {
        if ((pending & (uint8_t)(1u << (channel - 1u))) != 0u) {
            sg_control_result_t result = sg_control_latch_fault(
                &control_state, channel, SG_REASON_SENSOR_FAULT);
            if (result.relay_level_changed) {
                relay_write(channel, result.relay_level);
            }
        }
    }
}

static void process_control_request(const hub_control_request_t *request)
{
    if (request->channel < 1u || request->channel > 2u) {
        return;
    }

    uint32_t now_ms = HAL_GetTick();
    if ((uint32_t)(now_ms - request->received_at_ms) >= request->ttl_ms) {
        return;
    }

    sg_control_result_t result = sg_control_request(
        &control_state, request->channel, request->target_on,
        request->expected_revision, request->ttl_ms, now_ms);
    if (result.relay_level_changed) {
        taskENTER_CRITICAL();
        uint8_t safety_pending = safety_trip_mask;
        if (safety_pending == 0u) {
            relay_write(request->channel, result.relay_level);
        }
        taskEXIT_CRITICAL();
        if (safety_pending != 0u) {
            apply_safety_trips();
        }
    }
}

uint8_t hub_control_request_submit(const hub_control_request_t *request)
{
    if (request == NULL || control_queue == NULL || request->safety_fault != 0u) {
        return 0u;
    }
    if (xQueueSend(control_queue, request, 0u) != pdPASS) {
        return 0u;
    }
    xTaskNotifyGive(task_handles[TASK_CONTROL]);
    return 1u;
}

uint8_t hub_safety_trip_submit(uint8_t channel)
{
    if (channel < 1u || channel > 2u ||
        task_handles[TASK_SAFETY] == NULL || task_handles[TASK_CONTROL] == NULL) {
        return 0u;
    }
    taskENTER_CRITICAL();
    safety_trip_mask |= (uint8_t)(1u << (channel - 1u));
    taskEXIT_CRITICAL();
    xTaskNotifyGive(task_handles[TASK_SAFETY]);
    return 1u;
}

static void safety_task(void *argument)
{
    (void)argument;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xTaskNotifyGive(task_handles[TASK_CONTROL]);
    }
}

static void control_task(void *argument)
{
    (void)argument;
    hub_control_request_t request;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100u));
        apply_safety_trips();
        while (xQueueReceive(control_queue, &request, 0u) == pdPASS) {
            process_control_request(&request);
            apply_safety_trips();
        }
    }
}

static void sensor_task(void *argument)
{
    (void)argument;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        hub_sensors_step(HAL_GetTick());
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10u));
    }
}

static void link_task(void *argument)
{
    (void)argument;
    for (;;) {
        hub_link_step();
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20u));
    }
}

static void health_task(void *argument)
{
    (void)argument;
    for (;;) {
        for (size_t index = 0u; index < TASK_COUNT; ++index) {
            if (task_handles[index] != NULL) {
                stack_high_water_words[index] =
                    (uint16_t)uxTaskGetStackHighWaterMark(task_handles[index]);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(500u));
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    __disable_irq();
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void)
{
    __disable_irq();
    for (;;) {
    }
}

void app_tasks_start(void)
{
    sg_control_init(&control_state);
    control_queue = xQueueCreate(16u, sizeof(hub_control_request_t));
    if (control_queue == NULL ||
        xTaskCreate(safety_task, "SafetyTask", 384u, NULL, 5u,
                    &task_handles[TASK_SAFETY]) != pdPASS ||
        xTaskCreate(control_task, "ControlTask", 512u, NULL, 4u,
                    &task_handles[TASK_CONTROL]) != pdPASS ||
        xTaskCreate(sensor_task, "SensorTask", 768u, NULL, 3u,
                    &task_handles[TASK_SENSOR]) != pdPASS ||
        xTaskCreate(link_task, "LinkTask", 768u, NULL, 3u,
                    &task_handles[TASK_LINK]) != pdPASS ||
        xTaskCreate(health_task, "HealthTask", 384u, NULL, 2u,
                    &task_handles[TASK_HEALTH]) != pdPASS) {
        Error_Handler();
    }
}
