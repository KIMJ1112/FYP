#ifndef HUB_SENSORS_H
#define HUB_SENSORS_H

#include <stdint.h>

typedef enum {
    HUB_SENSOR_NO_SAMPLE = 0,
    HUB_SENSOR_VALID,
    HUB_SENSOR_VALID_UNCALIBRATED,
    HUB_SENSOR_NOT_READY,
    HUB_SENSOR_IO_ERROR,
    HUB_SENSOR_BUS_ERROR,
    HUB_SENSOR_CRC_ERROR,
    HUB_SENSOR_OUT_OF_RANGE,
} hub_sensor_quality_t;

typedef struct {
    uint32_t updated_at_ms;
    uint16_t bus_millivolts;
    int32_t shunt_microvolts;
    int32_t current_microamps;
    uint32_t power_microwatts;
    hub_sensor_quality_t quality;
} hub_ina219_reading_t;

typedef struct {
    uint32_t sampled_at_ms;
    uint16_t adc_raw;
    uint16_t adc_pin_millivolts;
    uint32_t sensor_millivolts;
    uint8_t warmup_configured;
    hub_sensor_quality_t quality;
} hub_mq2_reading_t;

typedef struct {
    uint32_t sampled_at_ms;
    int16_t temperature_centi_c;
    uint16_t humidity_centi_percent;
    hub_sensor_quality_t quality;
} hub_sht31_reading_t;

typedef struct {
    uint32_t sampled_at_ms;
    int16_t temperature_centi_c;
    hub_sensor_quality_t quality;
} hub_ds18b20_reading_t;

typedef struct {
    hub_ina219_reading_t ina219[2];
    hub_mq2_reading_t mq2;
    hub_sht31_reading_t sht31;
    hub_ds18b20_reading_t ds18b20;
} hub_sensor_snapshot_t;

/* Call before the scheduler. Local peripheral setup failure is fatal. */
int hub_sensors_init(void);
/* Called only by SensorTask; performs due bounded conversions and reads. */
void hub_sensors_step(uint32_t now_ms);
/* Task-context snapshot copy for LinkTask/diagnostics; not ISR-safe. */
void hub_sensors_snapshot_read(hub_sensor_snapshot_t *snapshot);

#endif
