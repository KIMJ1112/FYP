#include "sg_sensor_decode.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static void test_sht31(void)
{
    const uint8_t check_data[2] = {0xBEu, 0xEFu};
    assert(sg_sht31_crc8(check_data, 2u) == 0x92u);

    const uint8_t raw[6] = {0x66u, 0x66u, 0x93u, 0x80u, 0x00u, 0xA2u};
    sg_sht31_sample_t sample;
    assert(sg_sht31_decode(raw, &sample) == SG_SENSOR_DECODE_OK);
    assert(sample.temperature_centi_c == 2500);
    assert(sample.humidity_centi_percent == 5000u);

    uint8_t corrupt[6];
    for (size_t index = 0u; index < sizeof(raw); ++index) {
        corrupt[index] = raw[index];
    }
    corrupt[5] ^= 0x01u;
    assert(sg_sht31_decode(corrupt, &sample) == SG_SENSOR_DECODE_CRC_ERROR);
    const uint8_t hot_raw[6] = {0xFFu, 0xFFu, 0xACu,
                                0x80u, 0x00u, 0xA2u};
    assert(sg_sht31_decode(hot_raw, &sample) == SG_SENSOR_DECODE_RANGE_ERROR);
    assert(sg_sht31_decode(NULL, &sample) == SG_SENSOR_DECODE_INVALID_ARGUMENT);
}

static void test_ina219(void)
{
    sg_ina219_sample_t sample;
    assert(sg_ina219_decode((uint16_t)((3000u << 3u) | 4u), 2100u,
                            2100u, 1050u, &sample) == SG_SENSOR_DECODE_OK);
    assert(sample.bus_millivolts == 12000u);
    assert(sample.shunt_microvolts == 21000);
    assert(sample.current_microamps == 210000);
    assert(sample.power_microwatts == 2100000u);

    assert(sg_ina219_decode((uint16_t)((100u << 3u) | 4u),
                            0xFFFEu, 0xFFFFu, 0u, &sample) ==
           SG_SENSOR_DECODE_OK);
    assert(sample.shunt_microvolts == -20);
    assert(sample.current_microamps == -100);
    assert(sg_ina219_decode((uint16_t)((100u << 3u) | 1u),
                            0u, 0u, 0u, &sample) ==
           SG_SENSOR_DECODE_NOT_READY);
    assert(sg_ina219_decode((uint16_t)((100u << 3u) | 3u),
                            0u, 0u, 0u, &sample) ==
           SG_SENSOR_DECODE_RANGE_ERROR);
}

static void test_mq2_scaling(void)
{
    sg_mq2_sample_t sample;
    assert(sg_mq2_scale_adc(3909u, 3300u, 10000u, 15000u, &sample) ==
           SG_SENSOR_DECODE_OK);
    assert(sample.adc_pin_millivolts == 3150u);
    assert(sample.sensor_millivolts == 5250u);
    assert(sg_mq2_scale_adc(4096u, 3300u, 10000u, 15000u, &sample) ==
           SG_SENSOR_DECODE_RANGE_ERROR);
    assert(sg_mq2_scale_adc(1u, 0u, 10000u, 15000u, &sample) ==
           SG_SENSOR_DECODE_INVALID_ARGUMENT);
}

static void test_ds18b20(void)
{
    const uint8_t scratchpad[9] = {
        0x50u, 0x05u, 0x4Bu, 0x46u, 0x7Fu, 0xFFu, 0x0Cu, 0x10u, 0x1Cu};
    int16_t temperature_centi;
    assert(sg_ds18b20_crc8(scratchpad, 8u) == scratchpad[8]);
    assert(sg_ds18b20_decode(scratchpad, &temperature_centi) ==
           SG_SENSOR_DECODE_OK);
    assert(temperature_centi == 8500);

    uint8_t corrupt[9];
    for (size_t index = 0u; index < sizeof(scratchpad); ++index) {
        corrupt[index] = scratchpad[index];
    }
    corrupt[0] ^= 0x01u;
    assert(sg_ds18b20_decode(corrupt, &temperature_centi) ==
           SG_SENSOR_DECODE_CRC_ERROR);
    const uint8_t too_hot[9] = {
        0xD1u, 0x07u, 0x4Bu, 0x46u, 0x7Fu, 0xFFu, 0x0Cu, 0x10u, 0xB7u};
    assert(sg_ds18b20_decode(too_hot, &temperature_centi) ==
           SG_SENSOR_DECODE_RANGE_ERROR);
    assert(sg_ds18b20_decode(scratchpad, NULL) ==
           SG_SENSOR_DECODE_INVALID_ARGUMENT);
}

int main(void)
{
    test_sht31();
    test_ina219();
    test_mq2_scaling();
    test_ds18b20();
    puts("sensor decode tests passed");
    return 0;
}
