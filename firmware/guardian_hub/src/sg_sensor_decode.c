#include "sg_sensor_decode.h"

#include <stddef.h>

uint8_t sg_sht31_crc8(const uint8_t *data, uint32_t length)
{
    uint8_t crc = 0xFFu;
    for (uint32_t index = 0u; index < length; ++index) {
        crc ^= data[index];
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            crc = (crc & 0x80u) != 0u
                      ? (uint8_t)((crc << 1u) ^ 0x31u)
                      : (uint8_t)(crc << 1u);
        }
    }
    return crc;
}

sg_sensor_decode_status_t sg_sht31_decode(
    const uint8_t raw[6], sg_sht31_sample_t *sample)
{
    if (raw == NULL || sample == NULL) {
        return SG_SENSOR_DECODE_INVALID_ARGUMENT;
    }
    if (sg_sht31_crc8(raw, 2u) != raw[2] ||
        sg_sht31_crc8(&raw[3], 2u) != raw[5]) {
        return SG_SENSOR_DECODE_CRC_ERROR;
    }

    uint16_t temperature_raw = (uint16_t)(((uint16_t)raw[0] << 8u) | raw[1]);
    uint16_t humidity_raw = (uint16_t)(((uint16_t)raw[3] << 8u) | raw[4]);
    int32_t temperature_centi = -4500 +
        (int32_t)(((uint32_t)temperature_raw * 17500u) / 65535u);
    uint32_t humidity_centi =
        ((uint32_t)humidity_raw * 10000u) / 65535u;

    if (temperature_centi < -4000 || temperature_centi > 12500 ||
        humidity_centi > 10000u) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }

    sample->temperature_centi_c = (int16_t)temperature_centi;
    sample->humidity_centi_percent = (uint16_t)humidity_centi;
    return SG_SENSOR_DECODE_OK;
}

static int32_t signed_register(uint16_t value)
{
    return (value & 0x8000u) != 0u
               ? (int32_t)value - 65536
               : (int32_t)value;
}

sg_sensor_decode_status_t sg_ina219_decode(
    uint16_t bus_register, uint16_t shunt_register,
    uint16_t current_register, uint16_t power_register,
    sg_ina219_sample_t *sample)
{
    if (sample == NULL) {
        return SG_SENSOR_DECODE_INVALID_ARGUMENT;
    }
    if ((bus_register & 0x0002u) != 0u) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }
    /* INA219 bus register bit 2 is CNVR; bit 0 is reserved. */
    if ((bus_register & 0x0004u) == 0u) {
        return SG_SENSOR_DECODE_NOT_READY;
    }

    uint32_t bus_millivolts = (uint32_t)(bus_register >> 3u) * 4u;
    if (bus_millivolts > UINT16_MAX) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }
    sample->bus_millivolts = (uint16_t)bus_millivolts;
    sample->shunt_microvolts = signed_register(shunt_register) * 10;
    /* The provisional 100 uA current LSB follows the R100 design input. */
    sample->current_microamps = signed_register(current_register) * 100;
    sample->power_microwatts = (uint32_t)power_register * 2000u;
    return SG_SENSOR_DECODE_OK;
}

sg_sensor_decode_status_t sg_mq2_scale_adc(
    uint16_t raw_adc, uint16_t vdda_millivolts,
    uint32_t divider_top_ohms, uint32_t divider_bottom_ohms,
    sg_mq2_sample_t *sample)
{
    if (sample == NULL || vdda_millivolts == 0u ||
        divider_top_ohms == 0u || divider_bottom_ohms == 0u) {
        return SG_SENSOR_DECODE_INVALID_ARGUMENT;
    }
    if (raw_adc > 4095u) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }

    uint64_t pin_mv_numerator =
        (uint64_t)raw_adc * vdda_millivolts + 2047u;
    uint32_t pin_mv = (uint32_t)(pin_mv_numerator / 4095u);
    uint64_t divider_total =
        (uint64_t)divider_top_ohms + divider_bottom_ohms;
    uint64_t sensor_mv =
        ((uint64_t)pin_mv * divider_total + divider_bottom_ohms / 2u) /
        divider_bottom_ohms;
    if (pin_mv > UINT16_MAX || sensor_mv > UINT32_MAX) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }

    sample->adc_pin_millivolts = (uint16_t)pin_mv;
    sample->sensor_millivolts = (uint32_t)sensor_mv;
    return SG_SENSOR_DECODE_OK;
}

uint8_t sg_ds18b20_crc8(const uint8_t *data, uint32_t length)
{
    uint8_t crc = 0u;
    for (uint32_t index = 0u; index < length; ++index) {
        uint8_t value = data[index];
        for (uint8_t bit = 0u; bit < 8u; ++bit) {
            uint8_t mix = (uint8_t)((crc ^ value) & 0x01u);
            crc >>= 1u;
            if (mix != 0u) {
                crc ^= 0x8Cu;
            }
            value >>= 1u;
        }
    }
    return crc;
}

sg_sensor_decode_status_t sg_ds18b20_decode(
    const uint8_t scratchpad[9], int16_t *temperature_centi_c)
{
    if (scratchpad == NULL || temperature_centi_c == NULL) {
        return SG_SENSOR_DECODE_INVALID_ARGUMENT;
    }
    if (sg_ds18b20_crc8(scratchpad, 8u) != scratchpad[8]) {
        return SG_SENSOR_DECODE_CRC_ERROR;
    }

    uint16_t raw = (uint16_t)(((uint16_t)scratchpad[1] << 8u) | scratchpad[0]);
    int32_t signed_raw = (raw & 0x8000u) != 0u
                             ? (int32_t)raw - 65536
                             : (int32_t)raw;
    int32_t temperature_centi = signed_raw >= 0
        ? (signed_raw * 100 + 8) / 16
        : (signed_raw * 100 - 8) / 16;
    if (temperature_centi < -5500 || temperature_centi > 12500) {
        return SG_SENSOR_DECODE_RANGE_ERROR;
    }
    *temperature_centi_c = (int16_t)temperature_centi;
    return SG_SENSOR_DECODE_OK;
}
