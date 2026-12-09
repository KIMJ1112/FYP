#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_psram.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sg_wire.h"

#define SSG_DOOR_CLOSED_GPIO GPIO_NUM_14
#define SSG_DOOR_OPEN_GPIO GPIO_NUM_21
#define SSG_PIR_GPIO GPIO_NUM_1
#define SSG_PAIR_KEY_GPIO GPIO_NUM_47
#define SSG_DOOR_DEBOUNCE_MS 50u
#define SSG_DOOR_FAULT_MS 500u
#define SSG_PIR_WARMUP_MS 60000u
#define SSG_HEARTBEAT_MS 5000u
#define SSG_UPLOAD_QUEUE_DEPTH 2u

#if __has_include("provision.local.h")
#include "provision.local.h"
#endif
#ifndef SSG_WIFI_SSID
#define SSG_WIFI_SSID ""
#define SSG_WIFI_PASSWORD ""
#endif
#ifndef SSG_IMAGE_UPLOAD_URL
#define SSG_IMAGE_UPLOAD_URL ""
#define SSG_IMAGE_UPLOAD_TOKEN ""
#endif
#ifndef SSG_PAIRED_BRIDGE_MAC
#define SSG_PAIRED_BRIDGE_MAC {0, 0, 0, 0, 0, 0}
#define SSG_ESPNOW_LMK {0}
#endif

typedef struct {
    uint8_t bytes[16];
} event_id_t;

typedef struct {
    uint8_t stable;
    uint8_t candidate;
    uint32_t candidate_since_ms;
} debounced_input_t;

static const char *TAG = "ssg_entrance";
static const uint8_t bridge_mac[6] = SSG_PAIRED_BRIDGE_MAC;
static const uint8_t peer_lmk[16] = SSG_ESPNOW_LMK;
static QueueHandle_t upload_queue;
static uint32_t boot_id;
static uint32_t sequence;
static uint32_t started_ms;
static uint32_t last_heartbeat_ms;
static uint32_t same_contact_since_ms;
static uint8_t wifi_connected;
static uint8_t wifi_retry_count;
static uint8_t previous_motion;
static uint8_t camera_ready;
static debounced_input_t closed_input;
static debounced_input_t open_input;

static bool bytes_nonzero(const uint8_t *bytes, size_t length)
{
    uint8_t value = 0u;
    for (size_t index = 0u; index < length; ++index) {
        value |= bytes[index];
    }
    return value != 0u;
}

static uint8_t debounce_update(debounced_input_t *input, uint8_t raw, uint32_t now_ms)
{
    if (raw != input->candidate) {
        input->candidate = raw;
        input->candidate_since_ms = now_ms;
    } else if (raw != input->stable &&
               (uint32_t)(now_ms - input->candidate_since_ms) >= SSG_DOOR_DEBOUNCE_MS) {
        input->stable = raw;
        return 1u;
    }
    return 0u;
}

static esp_err_t radio_send_packet(uint8_t type, const uint8_t *payload, uint16_t payload_len)
{
    if (!esp_now_is_peer_exist(bridge_mac)) {
        return ESP_ERR_INVALID_STATE;
    }
    sg_packet_t packet = {
        .version = SG_PROTOCOL_VERSION,
        .type = type,
        .flags = 0u,
        .src = SG_NODE_ENTRANCE,
        .dst = SG_NODE_BRIDGE,
        .boot_id = boot_id,
        .seq = ++sequence,
        .ref_boot_id = 0u,
        .ref_seq = 0u,
        .payload_len = payload_len,
        .payload = payload,
    };
    uint8_t frame[SG_MAX_PACKET_BYTES];
    size_t frame_len = 0u;
    if (sg_packet_encode(&packet, frame, sizeof(frame), &frame_len) != SG_WIRE_OK) {
        return ESP_ERR_INVALID_ARG;
    }
    return esp_now_send(bridge_mac, frame, frame_len);
}

static uint8_t door_state(uint32_t now_ms)
{
    uint8_t closed = closed_input.stable;
    uint8_t open = open_input.stable;
    if (closed == 0u && open == 1u) {
        same_contact_since_ms = 0u;
        return SG_DOOR_CLOSED;
    }
    if (closed == 1u && open == 0u) {
        same_contact_since_ms = 0u;
        return SG_DOOR_OPEN;
    }
    if (same_contact_since_ms == 0u) {
        same_contact_since_ms = now_ms;
    }
    return (uint32_t)(now_ms - same_contact_since_ms) >= SSG_DOOR_FAULT_MS
               ? SG_DOOR_FAULT
               : SG_DOOR_UNKNOWN;
}

static void send_entrance_event(uint32_t now_ms, uint8_t motion, uint8_t pir_quality)
{
    uint8_t payload[SG_PAYLOAD_BYTES_ENTRANCE_EVENT] = {
        closed_input.stable,
        open_input.stable,
        door_state(now_ms),
        motion,
        pir_quality,
        (uint8_t)(now_ms & 0xffu),
        (uint8_t)((now_ms >> 8u) & 0xffu),
        (uint8_t)((now_ms >> 16u) & 0xffu),
        (uint8_t)((now_ms >> 24u) & 0xffu),
    };
    (void)radio_send_packet(SG_MSG_ENTRANCE_EVENT, payload, sizeof(payload));
}

static void format_event_id(const event_id_t *event_id, char output[33])
{
    for (size_t index = 0u; index < sizeof(event_id->bytes); ++index) {
        (void)snprintf(&output[index * 2u], 3u, "%02x", event_id->bytes[index]);
    }
}

static esp_err_t upload_jpeg(const event_id_t *event_id, const uint8_t *jpeg, size_t length)
{
    if (!wifi_connected || SSG_IMAGE_UPLOAD_URL[0] == '\0' || SSG_IMAGE_UPLOAD_TOKEN[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }
    esp_http_client_config_t config = {
        .url = SSG_IMAGE_UPLOAD_URL,
        .timeout_ms = 8000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char event_header[33];
    char auth_header[160];
    format_event_id(event_id, event_header);
    int auth_length = snprintf(auth_header, sizeof(auth_header), "Bearer %s",
                               SSG_IMAGE_UPLOAD_TOKEN);
    esp_err_t result = ESP_FAIL;
    if (auth_length > 0 && (size_t)auth_length < sizeof(auth_header) &&
        esp_http_client_set_method(client, HTTP_METHOD_POST) == ESP_OK &&
        esp_http_client_set_header(client, "Content-Type", "image/jpeg") == ESP_OK &&
        esp_http_client_set_header(client, "Authorization", auth_header) == ESP_OK &&
        esp_http_client_set_header(client, "X-Event-ID", event_header) == ESP_OK &&
        esp_http_client_set_post_field(client, (const char *)jpeg, (int)length) == ESP_OK) {
        result = esp_http_client_perform(client);
        if (result == ESP_OK) {
            int status = esp_http_client_get_status_code(client);
            if (status < 200 || status >= 300) {
                result = ESP_FAIL;
            }
        }
    }
    esp_http_client_cleanup(client);
    return result;
}

static void send_capture_status(const event_id_t *event_id, uint8_t status)
{
    uint8_t payload[SG_PAYLOAD_BYTES_CAPTURE_STATUS];
    memcpy(payload, event_id->bytes, sizeof(event_id->bytes));
    payload[16] = status;
    (void)radio_send_packet(SG_MSG_CAPTURE_STATUS, payload, sizeof(payload));
}

static void camera_upload_task(void *argument)
{
    (void)argument;
    event_id_t event_id;
    for (;;) {
        if (xQueueReceive(upload_queue, &event_id, portMAX_DELAY) != pdPASS) {
            continue;
        }
        if (!camera_ready) {
            ESP_LOGW(TAG, "capture unavailable: camera wiring or PSRAM is not verified");
            send_capture_status(&event_id, SG_CAPTURE_STATUS_FAILED);
            continue;
        }
        camera_fb_t *frame = esp_camera_fb_get();
        if (frame == NULL) {
            ESP_LOGW(TAG, "camera capture failed");
            send_capture_status(&event_id, SG_CAPTURE_STATUS_FAILED);
            continue;
        }
        esp_err_t result = ESP_FAIL;
        for (uint8_t attempt = 0u; attempt < 3u; ++attempt) {
            result = upload_jpeg(&event_id, frame->buf, frame->len);
            if (result == ESP_OK) {
                break;
            }
            if (attempt < 2u) {
                vTaskDelay(pdMS_TO_TICKS(500u * (attempt + 1u)));
            }
        }
        esp_camera_fb_return(frame);
        if (result != ESP_OK) {
            ESP_LOGW(TAG, "event image upload failed: %s", esp_err_to_name(result));
            send_capture_status(&event_id, SG_CAPTURE_STATUS_FAILED);
        } else {
            send_capture_status(&event_id, SG_CAPTURE_STATUS_UPLOADED);
        }
    }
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
        packet.dst != SG_NODE_ENTRANCE ||
        packet.type != SG_MSG_CAPTURE_REQUEST ||
        packet.payload_len != SG_PAYLOAD_BYTES_CAPTURE_REQUEST) {
        return;
    }
    event_id_t event_id;
    memcpy(event_id.bytes, payload, sizeof(event_id.bytes));
    if (xQueueSend(upload_queue, &event_id, 0u) != pdPASS) {
        ESP_LOGW(TAG, "capture request rejected: bounded upload queue is full");
    }
}

static void init_camera_if_verified(void)
{
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
    if (!esp_psram_is_initialized() || esp_psram_get_size() == 0u) {
        ESP_LOGW(TAG, "camera disabled: PSRAM is not enabled and detected");
        return;
    }
#if defined(SSG_CAM_CONTROL_PINS_VERIFIED)
    camera_config_t config = {
        .pin_pwdn = SSG_CAM_PWDN_GPIO,
        .pin_reset = SSG_CAM_RESET_GPIO,
        .pin_xclk = 15,
        .pin_sccb_sda = 4,
        .pin_sccb_scl = 5,
        .pin_d7 = 16,
        .pin_d6 = 17,
        .pin_d5 = 18,
        .pin_d4 = 12,
        .pin_d3 = 10,
        .pin_d2 = 8,
        .pin_d1 = 9,
        .pin_d0 = 11,
        .pin_vsync = 6,
        .pin_href = 7,
        .pin_pclk = 13,
        .xclk_freq_hz = 20000000,
        .ledc_timer = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size = FRAMESIZE_QVGA,
        .jpeg_quality = 14,
        .fb_count = 1,
        .fb_location = CAMERA_FB_IN_PSRAM,
        .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
    };
    if (esp_camera_init(&config) == ESP_OK) {
        camera_ready = 1u;
        ESP_LOGI(TAG, "OV3660 camera ready with one QVGA JPEG buffer");
        return;
    }
    ESP_LOGE(TAG, "OV3660 initialization failed");
#else
    ESP_LOGW(TAG, "camera disabled until PWDN/RESET pins are verified in provisioning");
#endif
#else
    ESP_LOGW(TAG, "camera disabled until the verified PSRAM mode is enabled in sdkconfig");
#endif
}

static void wifi_event_handler(void *argument, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    (void)argument;
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        const wifi_event_sta_connected_t *connected = event_data;
        if (connected->channel != 6u) {
            ESP_LOGE(TAG, "Wi-Fi AP channel %u differs from ESP-NOW channel 6",
                     connected->channel);
            wifi_connected = 0u;
            (void)esp_wifi_disconnect();
        }
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_connected = 0u;
        if (wifi_retry_count < 5u && SSG_WIFI_SSID[0] != '\0') {
            ++wifi_retry_count;
            (void)esp_wifi_connect();
        }
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        wifi_connected = 1u;
        wifi_retry_count = 0u;
        ESP_LOGI(TAG, "HTTPS image path is online");
    }
}

static void init_wifi_and_espnow(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               wifi_event_handler, NULL));
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_receive));

    if (bytes_nonzero(bridge_mac, sizeof(bridge_mac)) && bytes_nonzero(peer_lmk, sizeof(peer_lmk))) {
        esp_now_peer_info_t peer = {0};
        memcpy(peer.peer_addr, bridge_mac, sizeof(bridge_mac));
        memcpy(peer.lmk, peer_lmk, sizeof(peer_lmk));
        peer.channel = 6;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = true;
        ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    } else {
        ESP_LOGW(TAG, "ESP-NOW application traffic disabled until an authorized encrypted peer is provisioned");
    }

    if (SSG_WIFI_SSID[0] != '\0') {
        wifi_config_t station = {0};
        strlcpy((char *)station.sta.ssid, SSG_WIFI_SSID, sizeof(station.sta.ssid));
        strlcpy((char *)station.sta.password, SSG_WIFI_PASSWORD, sizeof(station.sta.password));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &station));
        ESP_ERROR_CHECK(esp_wifi_connect());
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

    gpio_config_t inputs = {
        .pin_bit_mask = (1ULL << SSG_DOOR_CLOSED_GPIO) | (1ULL << SSG_DOOR_OPEN_GPIO) |
                        (1ULL << SSG_PIR_GPIO) | (1ULL << SSG_PAIR_KEY_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&inputs));

    boot_id = esp_random();
    if (boot_id == 0u) {
        boot_id = 1u;
    }
    started_ms = (uint32_t)(esp_timer_get_time() / 1000u);
    closed_input.stable = closed_input.candidate = (uint8_t)gpio_get_level(SSG_DOOR_CLOSED_GPIO);
    open_input.stable = open_input.candidate = (uint8_t)gpio_get_level(SSG_DOOR_OPEN_GPIO);
    upload_queue = xQueueCreate(SSG_UPLOAD_QUEUE_DEPTH, sizeof(event_id_t));
    if (upload_queue == NULL ||
        xTaskCreate(camera_upload_task, "camera_upload", 6144, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "camera upload task initialization failed");
        abort();
    }
    init_camera_if_verified();
    init_wifi_and_espnow();

    for (;;) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000u);
        uint8_t changed = debounce_update(&closed_input,
            (uint8_t)gpio_get_level(SSG_DOOR_CLOSED_GPIO), now_ms);
        changed |= debounce_update(&open_input,
            (uint8_t)gpio_get_level(SSG_DOOR_OPEN_GPIO), now_ms);
        uint8_t pir_quality = (uint32_t)(now_ms - started_ms) < SSG_PIR_WARMUP_MS
                                  ? SG_QUALITY_WARMUP
                                  : SG_QUALITY_VALID;
        uint8_t motion = (uint8_t)gpio_get_level(SSG_PIR_GPIO);
        if (pir_quality == SG_QUALITY_WARMUP) {
            motion = 0u;
        }
        uint8_t current_door = door_state(now_ms);
        if (changed || motion != previous_motion ||
            (uint32_t)(now_ms - last_heartbeat_ms) >= SSG_HEARTBEAT_MS) {
            send_entrance_event(now_ms, motion, pir_quality);
            last_heartbeat_ms = now_ms;
        }
        if (current_door == SG_DOOR_FAULT) {
            ESP_LOGW(TAG, "door contact pair is persistently inconsistent");
        }
        previous_motion = motion;
        vTaskDelay(pdMS_TO_TICKS(10u));
    }
}
