#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_event.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sg_wire.h"

#define SSG_TFT_WIDTH 240
#define SSG_TFT_HEIGHT 320
#define SSG_TFT_CS_GPIO 10
#define SSG_TFT_MOSI_GPIO 11
#define SSG_TFT_SCK_GPIO 12
#define SSG_TFT_DC_GPIO 9
#define SSG_TFT_RESET_GPIO 8
#define SSG_TFT_BACKLIGHT_GPIO 7
#define SSG_ENCODER_A_GPIO 4
#define SSG_ENCODER_B_GPIO 5
#define SSG_KEY_CH1_GPIO 15
#define SSG_KEY_CH2_GPIO 16
#define SSG_KEY_ACK_GPIO 17
#define SSG_LED_GPIO 18
#define SSG_LED_COUNT 24
#define SSG_ENCODER_DEBOUNCE_MS 2u
#define SSG_BUTTON_DEBOUNCE_MS 30u
#define SSG_PENDING_TIMEOUT_MS 1500u

#if __has_include("provision.local.h")
#include "provision.local.h"
#endif
#ifndef SSG_PAIRED_BRIDGE_MAC
#define SSG_PAIRED_BRIDGE_MAC {0, 0, 0, 0, 0, 0}
#define SSG_ESPNOW_LMK {0}
#endif

typedef struct {
    uint8_t stable;
    uint8_t candidate;
    uint32_t changed_at_ms;
} button_state_t;

typedef struct {
    uint8_t connected;
    uint8_t door;
    uint8_t pir;
    uint8_t mode;
    uint8_t severity;
    uint8_t phase[2];
    uint8_t observed[2];
    uint8_t requested[2];
    uint8_t quality[2];
    int32_t temperature_centi_c;
    int32_t humidity_centi_pct;
    uint32_t state_revision;
    uint32_t last_packet_ms;
    uint32_t command_started_ms[2];
    uint8_t command_pending[2];
} console_state_t;

static const char *TAG = "ssg_console";
static const uint8_t bridge_mac[6] = SSG_PAIRED_BRIDGE_MAC;
static const uint8_t peer_lmk[16] = SSG_ESPNOW_LMK;
static esp_lcd_panel_handle_t panel;
static rmt_channel_handle_t led_channel;
static rmt_encoder_handle_t led_encoder;
static SemaphoreHandle_t state_mutex;
static console_state_t state;
static uint32_t boot_id;
static uint32_t sequence;
static int32_t encoder_position;
static volatile uint8_t active_page;
static uint8_t radio_ready;
static uint32_t animation_frame;
static uint8_t led_pixels[SSG_LED_COUNT * 3];

static const uint8_t font_5x7[36][5] = {
    {0x3e,0x51,0x49,0x45,0x3e},{0x00,0x42,0x7f,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4b,0x31},
    {0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},
    {0x3c,0x4a,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1e},
    {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22},{0x7f,0x41,0x41,0x22,0x1c},
    {0x7f,0x49,0x49,0x49,0x41},{0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a},{0x7f,0x08,0x08,0x08,0x7f},
    {0x00,0x41,0x7f,0x41,0x00},{0x20,0x40,0x41,0x3f,0x01},
    {0x7f,0x08,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f},{0x7f,0x04,0x08,0x10,0x7f},
    {0x3e,0x41,0x41,0x41,0x3e},{0x7f,0x09,0x09,0x09,0x06},
    {0x3e,0x41,0x51,0x21,0x5e},{0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7f,0x01,0x01},
    {0x3f,0x40,0x40,0x40,0x3f},{0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
};

static uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue)
{
    return (uint16_t)(((uint16_t)(red & 0xf8u) << 8u) |
                      ((uint16_t)(green & 0xfcu) << 3u) | (blue >> 3u));
}

static uint8_t glyph_index(char character)
{
    if (character >= '0' && character <= '9') {
        return (uint8_t)(character - '0');
    }
    if (character >= 'A' && character <= 'Z') {
        return (uint8_t)(10 + character - 'A');
    }
    return 36u;
}

static void draw_rect(int x, int y, int width, int height, uint16_t color)
{
    uint16_t block[SSG_TFT_WIDTH * 16];
    if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > SSG_TFT_WIDTH ||
        y + height > SSG_TFT_HEIGHT) {
        return;
    }
    for (int row = y; row < y + height;) {
        int rows = y + height - row;
        if (rows > 16) {
            rows = 16;
        }
        for (int pixel = 0; pixel < width * rows; ++pixel) {
            block[pixel] = color;
        }
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, x, row, x + width, row + rows, block));
        row += rows;
    }
}

static void draw_char(int x, int y, char character, uint16_t foreground,
                      uint16_t background, uint8_t scale)
{
    uint8_t index = glyph_index(character);
    uint16_t pixels[10u * 14u];
    uint8_t width = (uint8_t)(5u * scale);
    uint8_t height = (uint8_t)(7u * scale);
    if (index >= 36u) {
        memset(pixels, 0, sizeof(pixels));
    }
    for (uint8_t row = 0u; row < 7u; ++row) {
        for (uint8_t column = 0u; column < 5u; ++column) {
            uint16_t color = index < 36u &&
                             (font_5x7[index][column] & (uint8_t)(1u << row))
                                 ? foreground : background;
            for (uint8_t dy = 0u; dy < scale; ++dy) {
                for (uint8_t dx = 0u; dx < scale; ++dx) {
                    pixels[(row * scale + dy) * width + column * scale + dx] = color;
                }
            }
        }
    }
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, x, y, x + width, y + height, pixels));
}

static void draw_text(int x, int y, const char *text, uint16_t foreground,
                      uint16_t background, uint8_t scale)
{
    for (size_t index = 0u; text[index] != '\0'; ++index) {
        draw_char(x + (int)(index * 6u * scale), y, text[index], foreground,
                  background, scale);
    }
}

static void update_display(void)
{
    console_state_t current;
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50u)) != pdTRUE) {
        return;
    }
    current = state;
    xSemaphoreGive(state_mutex);

    uint16_t background = rgb565(10, 16, 25);
    uint16_t card = rgb565(16, 22, 32);
    uint16_t white = rgb565(230, 238, 248);
    uint16_t muted = rgb565(128, 148, 168);
    uint16_t green = rgb565(64, 210, 150);
    uint16_t amber = rgb565(255, 180, 64);
    uint16_t red = rgb565(244, 86, 96);
    uint16_t blue = rgb565(76, 160, 255);
    draw_rect(0, 0, SSG_TFT_WIDTH, SSG_TFT_HEIGHT, background);
    draw_rect(0, 0, SSG_TFT_WIDTH, 48, rgb565(18, 34, 48));
    draw_text(14, 14, "STUDIO GUARD", white, rgb565(18, 34, 48), 2u);
    const char *page_title = active_page == 0u ? "OVERVIEW" :
                             active_page == 1u ? "DEVICES" : "SETTINGS";
    draw_text(14, 61, page_title, blue, background, 2u);

    draw_rect(12, 94, 216, 72, card);
    draw_text(22, 104, "ENVIRONMENT", muted, card, 1u);
    if (current.connected && current.temperature_centi_c != INT32_MIN) {
        int32_t temperature = current.temperature_centi_c / 100;
        char value[16];
        (void)snprintf(value, sizeof(value), "%ld C", (long)temperature);
        draw_text(22, 128, value, white, card, 2u);
    } else {
        draw_text(22, 128, "-- C", muted, card, 2u);
    }
    if (current.connected && current.humidity_centi_pct != INT32_MIN) {
        char value[16];
        (void)snprintf(value, sizeof(value), "%ld %%", (long)(current.humidity_centi_pct / 100));
        draw_text(132, 132, value, blue, card, 1u);
    } else {
        draw_text(132, 132, "-- %", muted, card, 1u);
    }

    draw_rect(12, 178, 104, 62, card);
    draw_rect(124, 178, 104, 62, card);
    draw_text(22, 188, "DOOR", muted, card, 1u);
    draw_text(134, 188, "MOTION", muted, card, 1u);
    const char *door_text = current.door == SG_DOOR_CLOSED ? "CLOSED" :
                            current.door == SG_DOOR_OPEN ? "OPEN" :
                            current.door == SG_DOOR_FAULT ? "FAULT" : "UNKNOWN";
    draw_text(22, 211, door_text,
              current.door == SG_DOOR_FAULT ? red : current.door == SG_DOOR_OPEN ? amber : white,
              card, 1u);
    draw_text(134, 211, current.pir ? "ACTIVE" : "CLEAR",
              current.pir ? amber : green, card, 1u);

    for (uint8_t channel = 0u; channel < 2u; ++channel) {
        int x = channel == 0u ? 12 : 124;
        draw_rect(x, 252, 104, 58, card);
        draw_text(x + 10, 260, channel == 0u ? "FAN CH1" : "LIGHT CH2", muted, card, 1u);
        const char *status = current.command_pending[channel] ? "PENDING" :
                             current.phase[channel] == SG_PHASE_ON ? "ON" :
                             current.phase[channel] == SG_PHASE_OFF ? "OFF" :
                             current.phase[channel] == SG_PHASE_LOCKED ? "LOCKED" : "UNKNOWN";
        uint16_t color = current.command_pending[channel] ? amber :
                         current.phase[channel] == SG_PHASE_ON ? green :
                         current.phase[channel] == SG_PHASE_LOCKED ? red : muted;
        draw_text(x + 10, 284, status, color, card, 1u);
    }
    draw_rect(12, 311, 216, 1, current.connected ? green : red);
    draw_text(14, 312, current.connected ? "BRIDGE ONLINE" : "BRIDGE OFFLINE",
              current.connected ? green : red, background, 1u);
}

static bool address_configured(void)
{
    uint8_t mac_bits = 0u;
    uint8_t key_bits = 0u;
    for (size_t index = 0u; index < sizeof(bridge_mac); ++index) {
        mac_bits |= bridge_mac[index];
    }
    for (size_t index = 0u; index < sizeof(peer_lmk); ++index) {
        key_bits |= peer_lmk[index];
    }
    return mac_bits != 0u && key_bits != 0u;
}

static esp_err_t send_console_command(uint8_t operation, uint8_t target, uint8_t value)
{
    if (!radio_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t payload[SG_PAYLOAD_BYTES_COMMAND] = {0};
    for (size_t index = 0u; index < 16u; index += 4u) {
        uint32_t random_value = esp_random();
        payload[index] = (uint8_t)random_value;
        payload[index + 1u] = (uint8_t)(random_value >> 8u);
        payload[index + 2u] = (uint8_t)(random_value >> 16u);
        payload[index + 3u] = (uint8_t)(random_value >> 24u);
    }
    payload[16] = operation;
    payload[17] = target;
    payload[18] = value;
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50u)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    uint32_t revision = state.state_revision;
    xSemaphoreGive(state_mutex);
    for (uint8_t index = 0u; index < 4u; ++index) {
        payload[19u + index] = (uint8_t)(revision >> (index * 8u));
    }
    payload[23] = 0xe8u;
    payload[24] = 0x03u;

    sg_packet_t packet = {
        .version = SG_PROTOCOL_VERSION,
        .type = SG_MSG_COMMAND,
        .flags = SG_FLAG_ACK_REQUESTED,
        .src = SG_NODE_CONSOLE,
        .dst = SG_NODE_HUB,
        .boot_id = boot_id,
        .seq = ++sequence,
        .payload_len = sizeof(payload),
        .payload = payload,
    };
    uint8_t encoded[SG_MAX_PACKET_BYTES];
    size_t encoded_length = 0u;
    if (sg_packet_encode(&packet, encoded, sizeof(encoded), &encoded_length) != SG_WIRE_OK) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t result = esp_now_send(bridge_mac, encoded, encoded_length);
    if (result == ESP_OK && operation == SG_OP_SET_CHANNEL && target >= 1u && target <= 2u &&
        xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50u)) == pdTRUE) {
        uint8_t index = (uint8_t)(target - 1u);
        state.command_pending[index] = 1u;
        state.command_started_ms[index] = (uint32_t)(esp_timer_get_time() / 1000u);
        state.requested[index] = value;
        state.phase[index] = SG_PHASE_PENDING;
        xSemaphoreGive(state_mutex);
    }
    return result;
}

static void espnow_receive(const esp_now_recv_info_t *info, const uint8_t *data,
                           int data_len)
{
    if (info == NULL || memcmp(info->src_addr, bridge_mac, sizeof(bridge_mac)) != 0 ||
        data == NULL || data_len < (int)(SG_HEADER_BYTES + SG_CRC_BYTES) ||
        data_len > (int)SG_MAX_PACKET_BYTES) {
        return;
    }
    sg_packet_t packet;
    const uint8_t *payload = NULL;
    if (sg_packet_decode(data, (size_t)data_len, &packet, &payload) != SG_WIRE_OK ||
        (packet.src != SG_NODE_BRIDGE && packet.src != SG_NODE_HUB) ||
        packet.dst != SG_NODE_CONSOLE) {
        return;
    }
    if (packet.type == SG_MSG_SNAPSHOT && packet.payload_len == SG_PAYLOAD_BYTES_SNAPSHOT) {
        if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20u)) != pdTRUE) {
            return;
        }
        state.connected = 1u;
        state.state_revision = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8u) |
                               ((uint32_t)payload[2] << 16u) | ((uint32_t)payload[3] << 24u);
        state.mode = payload[4];
        state.severity = payload[5];
        state.door = payload[8];
        state.pir = payload[9];
        state.temperature_centi_c = (int32_t)((uint32_t)payload[11] |
            ((uint32_t)payload[12] << 8u) | ((uint32_t)payload[13] << 16u) |
            ((uint32_t)payload[14] << 24u));
        state.humidity_centi_pct = (int32_t)((uint32_t)payload[15] |
            ((uint32_t)payload[16] << 8u) | ((uint32_t)payload[17] << 16u) |
            ((uint32_t)payload[18] << 24u));
        const size_t record_offsets[2] = {29u, 51u};
        for (uint8_t channel = 0u; channel < 2u; ++channel) {
            size_t offset = record_offsets[channel];
            state.requested[channel] = payload[offset];
            state.observed[channel] = payload[offset + 2u];
            state.phase[channel] = payload[offset + 3u];
            state.quality[channel] = payload[offset + 5u];
            state.command_pending[channel] = state.phase[channel] == SG_PHASE_PENDING;
        }
        state.last_packet_ms = (uint32_t)(esp_timer_get_time() / 1000u);
        xSemaphoreGive(state_mutex);
    } else if (packet.type == SG_MSG_COMMAND_RESULT &&
               packet.payload_len == SG_PAYLOAD_BYTES_COMMAND_RESULT) {
        uint8_t channel = payload[22];
        if (channel >= 1u && channel <= 2u &&
            xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20u)) == pdTRUE) {
            state.command_pending[channel - 1u] = payload[16] == SG_RESULT_PENDING;
            state.observed[channel - 1u] = payload[23];
            xSemaphoreGive(state_mutex);
        }
    }
}

static void init_radio(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_receive));
    if (!address_configured()) {
        ESP_LOGW(TAG, "radio control disabled until an encrypted Bridge peer is provisioned");
        return;
    }
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, bridge_mac, sizeof(bridge_mac));
    memcpy(peer.lmk, peer_lmk, sizeof(peer_lmk));
    peer.channel = 6;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = true;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    radio_ready = 1u;
}

static void configure_display(void)
{
    spi_bus_config_t bus = {
        .sclk_io_num = SSG_TFT_SCK_GPIO,
        .mosi_io_num = SSG_TFT_MOSI_GPIO,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = SSG_TFT_WIDTH * 16 * (int)sizeof(uint16_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = SSG_TFT_DC_GPIO,
        .cs_gpio_num = SSG_TFT_CS_GPIO,
        .pclk_hz = 1000000,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,
                                              &io_config, &io));
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = SSG_TFT_RESET_GPIO,
        .color_space = ESP_LCD_COLOR_SPACE_RGB,
        .bits_per_pixel = 16,
        .flags.reset_active_high = false,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &panel_config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel, 0, 0));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 2000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t backlight = {
        .gpio_num = SSG_TFT_BACKLIGHT_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 102,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&backlight));
}

static uint8_t button_update(button_state_t *button, gpio_num_t pin, uint32_t now_ms)
{
    uint8_t raw = gpio_get_level(pin) == 0;
    if (raw != button->candidate) {
        button->candidate = raw;
        button->changed_at_ms = now_ms;
    } else if (raw != button->stable &&
               (uint32_t)(now_ms - button->changed_at_ms) >= SSG_BUTTON_DEBOUNCE_MS) {
        button->stable = raw;
        return raw ? 1u : 2u;
    }
    return 0u;
}

static void handle_channel_button(uint8_t channel)
{
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(50u)) != pdTRUE) {
        return;
    }
    uint8_t index = (uint8_t)(channel - 1u);
    uint8_t current_phase = state.phase[index];
    if (!state.connected || state.command_pending[index] ||
        (current_phase != SG_PHASE_ON && current_phase != SG_PHASE_OFF)) {
        xSemaphoreGive(state_mutex);
        return;
    }
    uint8_t target_on = current_phase == SG_PHASE_OFF;
    xSemaphoreGive(state_mutex);
    esp_err_t result = send_console_command(SG_OP_SET_CHANNEL, channel, target_on);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "channel %u request could not be sent: %s", channel,
                 esp_err_to_name(result));
    }
}

static void button_task(void *argument)
{
    (void)argument;
    const gpio_num_t pins[3] = {SSG_KEY_CH1_GPIO, SSG_KEY_CH2_GPIO, SSG_KEY_ACK_GPIO};
    button_state_t buttons[3] = {0};
    uint32_t ack_press_started_ms = 0u;
    uint8_t ack_long_press_handled = 0u;
    int previous_encoder = (gpio_get_level(SSG_ENCODER_A_GPIO) << 1) |
                           gpio_get_level(SSG_ENCODER_B_GPIO);
    for (;;) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000u);
        for (uint8_t index = 0u; index < 2u; ++index) {
            if (button_update(&buttons[index], pins[index], now_ms) == 1u) {
                handle_channel_button((uint8_t)(index + 1u));
            }
        }
        uint8_t ack_edge = button_update(&buttons[2], pins[2], now_ms);
        if (ack_edge == 1u) {
            ack_press_started_ms = now_ms;
            ack_long_press_handled = 0u;
        } else if (ack_edge == 2u && !ack_long_press_handled) {
            esp_err_t result = send_console_command(SG_OP_ACK_ALARM, 0u, 0u);
            if (result != ESP_OK) {
                ESP_LOGW(TAG, "alarm acknowledgement was not sent: %s", esp_err_to_name(result));
            }
        }
        if (buttons[2].stable && !ack_long_press_handled &&
            (uint32_t)(now_ms - ack_press_started_ms) >= 800u) {
            active_page = 2u;
            ack_long_press_handled = 1u;
        }
        int current_encoder = (gpio_get_level(SSG_ENCODER_A_GPIO) << 1) |
                              gpio_get_level(SSG_ENCODER_B_GPIO);
        if (current_encoder != previous_encoder &&
            ((previous_encoder == 0 && current_encoder == 1) ||
             (previous_encoder == 1 && current_encoder == 3) ||
             (previous_encoder == 3 && current_encoder == 2) ||
             (previous_encoder == 2 && current_encoder == 0))) {
            ++encoder_position;
        } else if ((previous_encoder == 0 && current_encoder == 2) ||
                   (previous_encoder == 2 && current_encoder == 3) ||
                   (previous_encoder == 3 && current_encoder == 1) ||
                   (previous_encoder == 1 && current_encoder == 0)) {
            --encoder_position;
        }
        if (encoder_position >= 4) {
            active_page = (uint8_t)((active_page + 1u) % 3u);
            encoder_position = 0;
        } else if (encoder_position <= -4) {
            active_page = (uint8_t)((active_page + 2u) % 3u);
            encoder_position = 0;
        }
        previous_encoder = current_encoder;
        if (xSemaphoreTake(state_mutex, 0u) == pdTRUE) {
            for (uint8_t channel = 0u; channel < 2u; ++channel) {
                if (state.command_pending[channel] &&
                    (uint32_t)(now_ms - state.command_started_ms[channel]) >= SSG_PENDING_TIMEOUT_MS) {
                    state.command_pending[channel] = 0u;
                }
            }
            if (state.connected && (uint32_t)(now_ms - state.last_packet_ms) > 10000u) {
                state.connected = 0u;
            }
            xSemaphoreGive(state_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(SSG_ENCODER_DEBOUNCE_MS));
    }
}

static void init_led_strip(void)
{
    rmt_tx_channel_config_t channel_config = {
        .gpio_num = SSG_LED_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000,
        .mem_block_symbols = 64,
        .trans_queue_depth = 2,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&channel_config, &led_channel));
    rmt_bytes_encoder_config_t encoder_config = {
        .bit0 = {.duration0 = 3, .level0 = 1, .duration1 = 9, .level1 = 0},
        .bit1 = {.duration0 = 7, .level0 = 1, .duration1 = 5, .level1 = 0},
        .flags.msb_first = true,
    };
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&encoder_config, &led_encoder));
    ESP_ERROR_CHECK(rmt_enable(led_channel));
}

static void set_led_zone(uint8_t zone, uint8_t red, uint8_t green, uint8_t blue)
{
    for (uint8_t led = 0u; led < 6u; ++led) {
        uint8_t index = (uint8_t)(zone * 6u + led);
        led_pixels[index * 3u] = green;
        led_pixels[index * 3u + 1u] = red;
        led_pixels[index * 3u + 2u] = blue;
    }
}

static void render_leds(void)
{
    console_state_t current;
    if (xSemaphoreTake(state_mutex, pdMS_TO_TICKS(20u)) != pdTRUE) {
        return;
    }
    current = state;
    xSemaphoreGive(state_mutex);
    uint8_t pulse = (uint8_t)(2u + (animation_frame % 10u));
    set_led_zone(0u, 0u, 0u, 16u);
    set_led_zone(1u, current.pir ? 20u : 0u, current.pir ? 6u : 0u, 0u);
    set_led_zone(2u, 0u, current.phase[0] == SG_PHASE_ON ? 18u : 0u,
                 current.phase[1] == SG_PHASE_ON ? 18u : 0u);
    if (!current.connected) {
        set_led_zone(3u, 18u, 0u, 0u);
    } else if (current.severity >= SG_SEVERITY_ALARM) {
        set_led_zone(3u, 24u, 2u, 0u);
    } else {
        set_led_zone(3u, 0u, pulse, 0u);
    }
    rmt_transmit_config_t transmit = {.loop_count = 0};
    if (rmt_transmit(led_channel, led_encoder, led_pixels, sizeof(led_pixels), &transmit) == ESP_OK) {
        (void)rmt_tx_wait_all_done(led_channel, pdMS_TO_TICKS(50u));
    }
    ++animation_frame;
}

static void display_task(void *argument)
{
    (void)argument;
    for (;;) {
        update_display();
        render_leds();
        vTaskDelay(pdMS_TO_TICKS(500u));
    }
}

void app_main(void)
{
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_result);
    state_mutex = xSemaphoreCreateMutex();
    if (state_mutex == NULL) {
        abort();
    }
    state.temperature_centi_c = INT32_MIN;
    state.humidity_centi_pct = INT32_MIN;
    state.door = SG_DOOR_UNKNOWN;
    state.phase[0] = SG_PHASE_UNKNOWN;
    state.phase[1] = SG_PHASE_UNKNOWN;

    gpio_config_t inputs = {
        .pin_bit_mask = (1ULL << SSG_ENCODER_A_GPIO) | (1ULL << SSG_ENCODER_B_GPIO) |
                        (1ULL << SSG_KEY_CH1_GPIO) | (1ULL << SSG_KEY_CH2_GPIO) |
                        (1ULL << SSG_KEY_ACK_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&inputs));
    boot_id = esp_random();
    if (boot_id == 0u) {
        boot_id = 1u;
    }

    configure_display();
    init_led_strip();
    init_radio();
    if (xTaskCreate(button_task, "console_input", 3072, NULL, 5, NULL) != pdPASS ||
        xTaskCreate(display_task, "console_display", 4096, NULL, 3, NULL) != pdPASS) {
        ESP_LOGE(TAG, "console task creation failed");
        abort();
    }
}
