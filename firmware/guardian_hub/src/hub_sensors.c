#include "hub_sensors.h"

#include "sg_sensor_decode.h"
#include "stm32f4xx_hal.h"

#include "FreeRTOS.h"
#include "task.h"

#include <stddef.h>
#include <string.h>

#define SENSOR_I2C_TIMEOUT_MS 5u
#define INA219_REG_CONFIG 0x00u
#define INA219_REG_SHUNT 0x01u
#define INA219_REG_BUS 0x02u
#define INA219_REG_POWER 0x03u
#define INA219_REG_CURRENT 0x04u
#define INA219_REG_CALIBRATION 0x05u
#define INA219_CONFIG_32V_80MV_CONTINUOUS 0x299Fu
#define INA219_CALIBRATION_R100 4096u
#define ONEWIRE_PORT GPIOB
#define ONEWIRE_PIN GPIO_PIN_5

static const uint8_t ina219_addresses[2] = {0x40u, 0x41u};
static I2C_HandleTypeDef hi2c1;
static ADC_HandleTypeDef hadc1;
static hub_sensor_snapshot_t sensor_snapshot;
static uint8_t ina219_ready[2];
static uint8_t sht31_pending;
static uint8_t ds18b20_pending;
static uint8_t schedule_started;
static uint32_t last_ina219_ms;
static uint32_t last_mq2_ms;
static uint32_t last_sht31_start_ms;
static uint32_t sht31_ready_ms;
static uint32_t last_ds18b20_start_ms;
static uint32_t ds18b20_ready_ms;

static uint8_t deadline_reached(uint32_t now_ms, uint32_t deadline_ms)
{
    return (int32_t)(now_ms - deadline_ms) >= 0 ? 1u : 0u;
}

static void set_dwt_delay_timer(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static void delay_microseconds(uint32_t microseconds)
{
    uint32_t cycles = (SystemCoreClock / 1000000u) * microseconds;
    uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
    }
}

static uint32_t interrupts_lock(void)
{
    uint32_t previous = __get_PRIMASK();
    __disable_irq();
    return previous;
}

static void interrupts_restore(uint32_t previous)
{
    __set_PRIMASK(previous);
}

static void onewire_drive_low(void)
{
    HAL_GPIO_WritePin(ONEWIRE_PORT, ONEWIRE_PIN, GPIO_PIN_RESET);
}

static void onewire_release(void)
{
    HAL_GPIO_WritePin(ONEWIRE_PORT, ONEWIRE_PIN, GPIO_PIN_SET);
}

static uint8_t onewire_reset_presence(void)
{
    uint32_t previous = interrupts_lock();
    onewire_drive_low();
    delay_microseconds(480u);
    onewire_release();
    delay_microseconds(70u);
    uint8_t present = HAL_GPIO_ReadPin(ONEWIRE_PORT, ONEWIRE_PIN) == GPIO_PIN_RESET
                          ? 1u
                          : 0u;
    interrupts_restore(previous);
    delay_microseconds(410u);
    return present;
}

static void onewire_write_byte(uint8_t value)
{
    for (uint8_t bit = 0u; bit < 8u; ++bit) {
        uint32_t previous = interrupts_lock();
        onewire_drive_low();
        if ((value & 0x01u) != 0u) {
            delay_microseconds(6u);
            onewire_release();
            delay_microseconds(54u);
        } else {
            delay_microseconds(60u);
            onewire_release();
        }
        interrupts_restore(previous);
        delay_microseconds(5u);
        value >>= 1u;
    }
}

static uint8_t onewire_read_byte(void)
{
    uint8_t value = 0u;
    for (uint8_t bit = 0u; bit < 8u; ++bit) {
        uint32_t previous = interrupts_lock();
        onewire_drive_low();
        delay_microseconds(3u);
        onewire_release();
        delay_microseconds(10u);
        if (HAL_GPIO_ReadPin(ONEWIRE_PORT, ONEWIRE_PIN) == GPIO_PIN_SET) {
            value |= (uint8_t)(1u << bit);
        }
        delay_microseconds(50u);
        interrupts_restore(previous);
    }
    return value;
}

static uint8_t i2c_read_register(uint8_t address7, uint8_t reg, uint16_t *value)
{
    uint8_t bytes[2];
    if (HAL_I2C_Mem_Read(&hi2c1, (uint16_t)((uint16_t)address7 << 1u), reg,
                         I2C_MEMADD_SIZE_8BIT, bytes, sizeof(bytes),
                         SENSOR_I2C_TIMEOUT_MS) != HAL_OK) {
        return 0u;
    }
    *value = (uint16_t)(((uint16_t)bytes[0] << 8u) | bytes[1]);
    return 1u;
}

static uint8_t i2c_write_register(uint8_t address7, uint8_t reg, uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)(value >> 8u), (uint8_t)value};
    return HAL_I2C_Mem_Write(&hi2c1, (uint16_t)((uint16_t)address7 << 1u), reg,
                             I2C_MEMADD_SIZE_8BIT, bytes, sizeof(bytes),
                             SENSOR_I2C_TIMEOUT_MS) == HAL_OK
               ? 1u
               : 0u;
}

static uint8_t ina219_initialize(uint8_t index)
{
    uint8_t address = ina219_addresses[index];
    if (!i2c_write_register(address, INA219_REG_CONFIG,
                            INA219_CONFIG_32V_80MV_CONTINUOUS) ||
        !i2c_write_register(address, INA219_REG_CALIBRATION,
                            INA219_CALIBRATION_R100)) {
        return 0u;
    }
    ina219_ready[index] = 1u;
    return 1u;
}

static hub_sensor_quality_t decode_quality(sg_sensor_decode_status_t status)
{
    switch (status) {
    case SG_SENSOR_DECODE_OK:
        return HUB_SENSOR_VALID;
    case SG_SENSOR_DECODE_NOT_READY:
        return HUB_SENSOR_NOT_READY;
    case SG_SENSOR_DECODE_CRC_ERROR:
        return HUB_SENSOR_CRC_ERROR;
    case SG_SENSOR_DECODE_RANGE_ERROR:
        return HUB_SENSOR_OUT_OF_RANGE;
    case SG_SENSOR_DECODE_INVALID_ARGUMENT:
    default:
        return HUB_SENSOR_IO_ERROR;
    }
}

static void publish_ina219(uint8_t index, const hub_ina219_reading_t *reading)
{
    taskENTER_CRITICAL();
    sensor_snapshot.ina219[index] = *reading;
    taskEXIT_CRITICAL();
}

static void publish_mq2(const hub_mq2_reading_t *reading)
{
    taskENTER_CRITICAL();
    sensor_snapshot.mq2 = *reading;
    taskEXIT_CRITICAL();
}

static void publish_sht31(const hub_sht31_reading_t *reading)
{
    taskENTER_CRITICAL();
    sensor_snapshot.sht31 = *reading;
    taskEXIT_CRITICAL();
}

static void publish_ds18b20(const hub_ds18b20_reading_t *reading)
{
    taskENTER_CRITICAL();
    sensor_snapshot.ds18b20 = *reading;
    taskEXIT_CRITICAL();
}

static void sample_ina219(uint8_t index, uint32_t now_ms)
{
    hub_ina219_reading_t reading = {0};
    uint16_t bus_reg;
    uint16_t shunt_reg;
    uint16_t current_reg;
    uint16_t power_reg;
    uint8_t address = ina219_addresses[index];

    if (!ina219_ready[index] && !ina219_initialize(index)) {
        reading.quality = HUB_SENSOR_BUS_ERROR;
    } else if (!i2c_read_register(address, INA219_REG_BUS, &bus_reg) ||
               !i2c_read_register(address, INA219_REG_SHUNT, &shunt_reg) ||
               !i2c_read_register(address, INA219_REG_CURRENT, &current_reg) ||
               !i2c_read_register(address, INA219_REG_POWER, &power_reg)) {
        ina219_ready[index] = 0u;
        reading.quality = HUB_SENSOR_BUS_ERROR;
    } else {
        sg_ina219_sample_t decoded;
        sg_sensor_decode_status_t status = sg_ina219_decode(
            bus_reg, shunt_reg, current_reg, power_reg, &decoded);
        reading.quality = decode_quality(status);
        if (status == SG_SENSOR_DECODE_OK) {
            reading.bus_millivolts = decoded.bus_millivolts;
            reading.shunt_microvolts = decoded.shunt_microvolts;
            reading.current_microamps = decoded.current_microamps;
            reading.power_microwatts = decoded.power_microwatts;
            /* Counts are converted with an unverified R100/current-LSB profile. */
            reading.quality = HUB_SENSOR_VALID_UNCALIBRATED;
        }
    }
    reading.updated_at_ms = now_ms;
    publish_ina219(index, &reading);
}

static void start_sht31(uint32_t now_ms)
{
    const uint8_t command[2] = {0x24u, 0x00u};
    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(0x44u << 1u),
                                (uint8_t *)command, sizeof(command),
                                SENSOR_I2C_TIMEOUT_MS) == HAL_OK) {
        sht31_pending = 1u;
        sht31_ready_ms = now_ms + 20u;
    } else {
        hub_sht31_reading_t reading = {0};
        reading.quality = HUB_SENSOR_BUS_ERROR;
        reading.sampled_at_ms = now_ms;
        publish_sht31(&reading);
    }
    last_sht31_start_ms = now_ms;
}

static void read_sht31(uint32_t now_ms)
{
    uint8_t raw[6];
    sg_sht31_sample_t decoded;
    hub_sht31_reading_t reading = {0};
    if (HAL_I2C_Master_Receive(&hi2c1, (uint16_t)(0x44u << 1u), raw,
                               sizeof(raw), SENSOR_I2C_TIMEOUT_MS) != HAL_OK) {
        reading.quality = HUB_SENSOR_BUS_ERROR;
    } else {
        reading.quality = decode_quality(sg_sht31_decode(raw, &decoded));
        if (reading.quality == HUB_SENSOR_VALID) {
            reading.temperature_centi_c = decoded.temperature_centi_c;
            reading.humidity_centi_percent = decoded.humidity_centi_percent;
        }
    }
    reading.sampled_at_ms = now_ms;
    publish_sht31(&reading);
    sht31_pending = 0u;
}

static void sample_mq2(uint32_t now_ms)
{
    hub_mq2_reading_t reading = {0};
    ADC_ChannelConfTypeDef channel = {0};
    channel.Channel = ADC_CHANNEL_0;
    channel.Rank = 1u;
    channel.SamplingTime = ADC_SAMPLETIME_480CYCLES;

    if (HAL_ADC_ConfigChannel(&hadc1, &channel) != HAL_OK ||
        HAL_ADC_Start(&hadc1) != HAL_OK ||
        HAL_ADC_PollForConversion(&hadc1, 5u) != HAL_OK) {
        (void)HAL_ADC_Stop(&hadc1);
        reading.quality = HUB_SENSOR_IO_ERROR;
    } else {
        uint32_t raw = HAL_ADC_GetValue(&hadc1);
        (void)HAL_ADC_Stop(&hadc1);
        reading.adc_raw = (uint16_t)raw;
        sg_mq2_sample_t decoded;
        sg_sensor_decode_status_t status = sg_mq2_scale_adc(
            reading.adc_raw, 3300u, 10000u, 15000u, &decoded);
        reading.quality = status == SG_SENSOR_DECODE_OK
                              ? HUB_SENSOR_VALID_UNCALIBRATED
                              : decode_quality(status);
        if (status == SG_SENSOR_DECODE_OK) {
            reading.adc_pin_millivolts = decoded.adc_pin_millivolts;
            reading.sensor_millivolts = decoded.sensor_millivolts;
        }
    }
    /* Warm-up duration and ADC/divider calibration have not been measured. */
    reading.warmup_configured = 0u;
    reading.sampled_at_ms = now_ms;
    publish_mq2(&reading);
}

static void start_ds18b20(uint32_t now_ms)
{
    if (!onewire_reset_presence()) {
        hub_ds18b20_reading_t reading = {0};
        reading.quality = HUB_SENSOR_IO_ERROR;
        reading.sampled_at_ms = now_ms;
        publish_ds18b20(&reading);
        last_ds18b20_start_ms = now_ms;
        return;
    }
    onewire_write_byte(0xCCu); /* Skip ROM: one sensor is defined on this bus. */
    onewire_write_byte(0x44u); /* Convert T, then return to scheduled work. */
    ds18b20_pending = 1u;
    ds18b20_ready_ms = now_ms + 750u;
    last_ds18b20_start_ms = now_ms;
}

static void read_ds18b20(uint32_t now_ms)
{
    uint8_t scratchpad[9];
    int16_t temperature_centi;
    hub_ds18b20_reading_t reading = {0};
    if (!onewire_reset_presence()) {
        reading.quality = HUB_SENSOR_IO_ERROR;
    } else {
        onewire_write_byte(0xCCu);
        onewire_write_byte(0xBEu);
        for (uint8_t index = 0u; index < sizeof(scratchpad); ++index) {
            scratchpad[index] = onewire_read_byte();
        }
        reading.quality = decode_quality(
            sg_ds18b20_decode(scratchpad, &temperature_centi));
        if (reading.quality == HUB_SENSOR_VALID) {
            reading.temperature_centi_c = temperature_centi;
        }
    }
    reading.sampled_at_ms = now_ms;
    publish_ds18b20(&reading);
    ds18b20_pending = 0u;
}

int hub_sensors_init(void)
{
    memset(&sensor_snapshot, 0, sizeof(sensor_snapshot));
    memset(ina219_ready, 0, sizeof(ina219_ready));
    set_dwt_delay_timer();

    hi2c1.Instance = I2C1;
    hi2c1.Init.ClockSpeed = 100000u;
    hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1 = 0u;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0u;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        return 0;
    }

    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    hadc1.Init.Resolution = ADC_RESOLUTION_12B;
    hadc1.Init.ScanConvMode = DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.NbrOfDiscConversion = 0u;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1u;
    hadc1.Init.DMAContinuousRequests = DISABLE;
    hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        return 0;
    }

    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin = ONEWIRE_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ONEWIRE_PORT, &gpio);
    onewire_release();
    return SystemCoreClock >= 1000000u ? 1 : 0;
}

void hub_sensors_step(uint32_t now_ms)
{
    if (!schedule_started) {
        schedule_started = 1u;
        last_ina219_ms = now_ms - 100u;
        last_mq2_ms = now_ms - 200u;
        last_sht31_start_ms = now_ms - 1000u;
        last_ds18b20_start_ms = now_ms - 1000u;
    }

    if ((uint32_t)(now_ms - last_ina219_ms) >= 100u) {
        last_ina219_ms = now_ms;
        sample_ina219(0u, now_ms);
        sample_ina219(1u, now_ms);
    }
    if ((uint32_t)(now_ms - last_mq2_ms) >= 200u) {
        last_mq2_ms = now_ms;
        sample_mq2(now_ms);
    }
    if (sht31_pending && deadline_reached(now_ms, sht31_ready_ms)) {
        read_sht31(now_ms);
    }
    if (!sht31_pending &&
        (uint32_t)(now_ms - last_sht31_start_ms) >= 1000u) {
        start_sht31(now_ms);
    }
    if (ds18b20_pending && deadline_reached(now_ms, ds18b20_ready_ms)) {
        read_ds18b20(now_ms);
    }
    if (!ds18b20_pending &&
        (uint32_t)(now_ms - last_ds18b20_start_ms) >= 1000u) {
        start_ds18b20(now_ms);
    }
}

void hub_sensors_snapshot_read(hub_sensor_snapshot_t *snapshot)
{
    if (snapshot == NULL) {
        return;
    }
    taskENTER_CRITICAL();
    *snapshot = sensor_snapshot;
    taskEXIT_CRITICAL();
}

void HAL_I2C_MspInit(I2C_HandleTypeDef *i2c)
{
    if (i2c->Instance == I2C1) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
        __HAL_RCC_I2C1_CLK_ENABLE();
        GPIO_InitTypeDef gpio = {0};
        gpio.Pin = GPIO_PIN_8 | GPIO_PIN_9;
        gpio.Mode = GPIO_MODE_AF_OD;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
        gpio.Alternate = GPIO_AF4_I2C1;
        HAL_GPIO_Init(GPIOB, &gpio);
    }
}

void HAL_ADC_MspInit(ADC_HandleTypeDef *adc)
{
    if (adc->Instance == ADC1) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
        __HAL_RCC_ADC1_CLK_ENABLE();
        GPIO_InitTypeDef gpio = {0};
        gpio.Pin = GPIO_PIN_0;
        gpio.Mode = GPIO_MODE_ANALOG;
        gpio.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOA, &gpio);
    }
}
