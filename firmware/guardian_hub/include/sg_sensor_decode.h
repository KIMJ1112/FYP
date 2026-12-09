#ifndef SG_SENSOR_DECODE_H
#define SG_SENSOR_DECODE_H

#include <stdint.h>

typedef enum {
    SG_SENSOR_DECODE_OK = 0,
    SG_SENSOR_DECODE_NOT_READY,
    SG_SENSOR_DECODE_CRC_ERROR,
    SG_SENSOR_DECODE_RANGE_ERROR,
    SG_SENSOR_DECODE_INVALID_ARGUMENT,
} sg_sensor_decode_status_t;

typedef struct {
    int16_t temperature_centi_c;
    uint16_t humidity_centi_percent;
} sg_sht31_sample_t;

typedef struct {
    uint16_t bus_millivolts;
    int32_t shunt_microvolts;
    int32_t current_microamps;
    uint32_t power_microwatts;
} sg_ina219_sample_t;

typedef struct {
    uint16_t adc_pin_millivolts;
    uint32_t sensor_millivolts;
} sg_mq2_sample_t;

uint8_t sg_sht31_crc8(const uint8_t *data, uint32_t length);
sg_sensor_decode_status_t sg_sht31_decode(
    const uint8_t raw[6], sg_sht31_sample_t *sample);
sg_sensor_decode_status_t sg_ina219_decode(
    uint16_t bus_register, uint16_t shunt_register,
    uint16_t current_register, uint16_t power_register,
    sg_ina219_sample_t *sample);
sg_sensor_decode_status_t sg_mq2_scale_adc(
    uint16_t raw_adc, uint16_t vdda_millivolts,
    uint32_t divider_top_ohms, uint32_t divider_bottom_ohms,
    sg_mq2_sample_t *sample);
uint8_t sg_ds18b20_crc8(const uint8_t *data, uint32_t length);
sg_sensor_decode_status_t sg_ds18b20_decode(
    const uint8_t scratchpad[9], int16_t *temperature_centi_c);

#endif
