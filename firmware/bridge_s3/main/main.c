#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "sg_wire.h"
#include "sg_uart_stream.h"

#define SSG_UART_PORT UART_NUM_1
#define SSG_UART_RX_GPIO 4
#define SSG_UART_TX_GPIO 5
#define SSG_RADIO_CHANNEL 6
#define SSG_RX_BUFFER_SIZE 512
#define SSG_FRAME_BUFFER_SIZE (SG_MAX_PACKET_BYTES + 3)
#define SSG_ROUTING_QUEUE_DEPTH 8u
#define SSG_LINK_RETRIES 3u

#if __has_include("provision.local.h")
#include "provision.local.h"
#endif
#ifndef SSG_WIFI_SSID
#define SSG_WIFI_SSID ""
#define SSG_WIFI_PASSWORD ""
#define SSG_MQTT_URI ""
#define SSG_MQTT_USERNAME ""
#define SSG_MQTT_PASSWORD ""
#endif
#ifndef SSG_ENTRANCE_MAC
#define SSG_ENTRANCE_MAC {0}
#define SSG_ENTRANCE_LMK {0}
#define SSG_CONSOLE_MAC {0}
#define SSG_CONSOLE_LMK {0}
#endif

typedef enum {
    BRIDGE_WIFI_DISABLED,
    BRIDGE_WIFI_DISCONNECTED,
    BRIDGE_WIFI_CONNECTED,
    BRIDGE_MQTT_DISCONNECTED,
    BRIDGE_MQTT_CONNECTED,
    BRIDGE_UART_ERROR,
} bridge_network_state_t;

typedef struct {
    uint16_t length;
    uint8_t bytes[SG_MAX_PACKET_BYTES];
} packet_item_t;

typedef struct {
    uint8_t node_id;
    uint8_t mac[6];
    uint8_t lmk[16];
} paired_node_t;

static const char *TAG = "ssg_bridge";
static volatile bridge_network_state_t network_state = BRIDGE_WIFI_DISABLED;
static volatile uint8_t wifi_retry_count;
static volatile uint8_t radio_send_result;
static esp_mqtt_client_handle_t mqtt_client;
static QueueHandle_t to_hub_queue;
static QueueHandle_t radio_tx_queue;
static QueueHandle_t cloud_tx_queue;
static TaskHandle_t radio_tx_task_handle;
static paired_node_t paired_nodes[2] = {
    {.node_id = SG_NODE_ENTRANCE, .mac = SSG_ENTRANCE_MAC, .lmk = SSG_ENTRANCE_LMK},
    {.node_id = SG_NODE_CONSOLE, .mac = SSG_CONSOLE_MAC, .lmk = SSG_CONSOLE_LMK},
};

static bool key_configured(const uint8_t *key, size_t length)
{
    uint8_t bits = 0u;
    for (size_t index = 0u; index < length; ++index) {
        bits |= key[index];
    }
    return bits != 0u;
}

static paired_node_t *paired_node(uint8_t node_id)
{
    for (size_t index = 0u; index < sizeof(paired_nodes) / sizeof(paired_nodes[0]); ++index) {
        if (paired_nodes[index].node_id == node_id &&
            key_configured(paired_nodes[index].mac, sizeof(paired_nodes[index].mac)) &&
            key_configured(paired_nodes[index].lmk, sizeof(paired_nodes[index].lmk))) {
            return &paired_nodes[index];
        }
    }
    return NULL;
}

static paired_node_t *authorized_mac(const uint8_t mac[6])
{
    for (size_t index = 0u; index < sizeof(paired_nodes) / sizeof(paired_nodes[0]); ++index) {
        if (paired_node(paired_nodes[index].node_id) != NULL &&
            memcmp(paired_nodes[index].mac, mac, 6u) == 0) {
            return &paired_nodes[index];
        }
    }
    return NULL;
}

static bool enqueue_packet(QueueHandle_t queue, const uint8_t *bytes, size_t length)
{
    if (queue == NULL || bytes == NULL || length == 0u || length > SG_MAX_PACKET_BYTES) {
        return false;
    }
    packet_item_t item = {.length = (uint16_t)length};
    memcpy(item.bytes, bytes, length);
    return xQueueSend(queue, &item, 0u) == pdPASS;
}

static void mqtt_event_handler(void *argument, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    (void)argument;
    (void)base;
    esp_mqtt_event_handle_t event = event_data;
    if (event_id == MQTT_EVENT_CONNECTED) {
        network_state = BRIDGE_MQTT_CONNECTED;
        ESP_LOGI(TAG, "MQTTS connected; STM32 retains local control authority");
        (void)esp_mqtt_client_subscribe(mqtt_client, "ssg/v1/down", 1);
    } else if (event_id == MQTT_EVENT_DISCONNECTED) {
        network_state = BRIDGE_MQTT_DISCONNECTED;
        ESP_LOGW(TAG, "MQTTS disconnected");
    } else if (event_id == MQTT_EVENT_DATA) {
        if (event->topic_len == (int)strlen("ssg/v1/down") &&
            memcmp(event->topic, "ssg/v1/down", (size_t)event->topic_len) == 0 &&
            event->current_data_offset == 0 && event->data_len == event->total_data_len &&
            event->data_len <= (int)SG_MAX_PACKET_BYTES) {
            sg_packet_t packet;
            const uint8_t *payload = NULL;
            if (sg_packet_decode((const uint8_t *)event->data, (size_t)event->data_len,
                                 &packet, &payload) == SG_WIRE_OK &&
                packet.src == SG_NODE_CLOUD && packet.dst == SG_NODE_HUB &&
                !enqueue_packet(to_hub_queue, (const uint8_t *)event->data,
                                (size_t)event->data_len)) {
                ESP_LOGW(TAG, "cloud packet dropped: bounded UART route queue is full");
            }
        }
    } else if (event_id == MQTT_EVENT_ERROR) {
        ESP_LOGE(TAG, "MQTTS transport error");
    }
}

static void start_mqtt_if_provisioned(void)
{
    if (mqtt_client != NULL) {
        return;
    }
    if (SSG_MQTT_URI[0] == '\0' || SSG_MQTT_USERNAME[0] == '\0' ||
        SSG_MQTT_PASSWORD[0] == '\0') {
        network_state = BRIDGE_MQTT_DISCONNECTED;
        ESP_LOGW(TAG, "MQTTS is disabled until private credentials are provisioned");
        return;
    }

    esp_mqtt_client_config_t config = {
        .broker.address.uri = SSG_MQTT_URI,
        .broker.verification.crt_bundle_attach = esp_crt_bundle_attach,
        .credentials.username = SSG_MQTT_USERNAME,
        .credentials.authentication.password = SSG_MQTT_PASSWORD,
        .session.disable_clean_session = false,
    };
    mqtt_client = esp_mqtt_client_init(&config);
    if (mqtt_client == NULL ||
        esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID,
                                       mqtt_event_handler, NULL) != ESP_OK ||
        esp_mqtt_client_start(mqtt_client) != ESP_OK) {
        network_state = BRIDGE_MQTT_DISCONNECTED;
        ESP_LOGE(TAG, "MQTTS client could not start");
        mqtt_client = NULL;
    }
}

static void wifi_event_handler(void *argument, esp_event_base_t base,
                               int32_t event_id, void *event_data)
{
    (void)argument;
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        const wifi_event_sta_connected_t *connected = event_data;
        if (connected->channel != SSG_RADIO_CHANNEL) {
            ESP_LOGE(TAG, "AP channel %u conflicts with ESP-NOW channel %u",
                     connected->channel, SSG_RADIO_CHANNEL);
            (void)esp_wifi_disconnect();
        }
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        network_state = BRIDGE_WIFI_DISCONNECTED;
        ESP_LOGW(TAG, "Wi-Fi down; local UART and ESP-NOW remain available");
        if (wifi_retry_count < 5u && SSG_WIFI_SSID[0] != '\0') {
            ++wifi_retry_count;
            (void)esp_wifi_connect();
        }
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        network_state = BRIDGE_WIFI_CONNECTED;
        wifi_retry_count = 0u;
        start_mqtt_if_provisioned();
    }
}

static void espnow_receive(const esp_now_recv_info_t *info, const uint8_t *data,
                           int data_len)
{
    if (info == NULL || data == NULL || data_len < (int)(SG_HEADER_BYTES + SG_CRC_BYTES) ||
        data_len > (int)SG_MAX_PACKET_BYTES) {
        return;
    }
    paired_node_t *node = authorized_mac(info->src_addr);
    sg_packet_t packet;
    const uint8_t *payload = NULL;
    if (node == NULL || sg_packet_decode(data, (size_t)data_len, &packet, &payload) != SG_WIRE_OK ||
        packet.src != node->node_id ||
        (packet.dst != SG_NODE_BRIDGE && packet.dst != SG_NODE_HUB)) {
        return;
    }
    (void)payload;
    if (!enqueue_packet(to_hub_queue, data, (size_t)data_len)) {
        ESP_LOGW(TAG, "ESP-NOW packet dropped: bounded UART route queue is full");
    }
}

static void espnow_send_callback(const uint8_t *mac, esp_now_send_status_t status)
{
    (void)mac;
    radio_send_result = status == ESP_NOW_SEND_SUCCESS ? 1u : 2u;
    if (radio_tx_task_handle != NULL) {
        xTaskNotifyGive(radio_tx_task_handle);
    }
}

static void init_network(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_config));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(SSG_RADIO_CHANNEL, WIFI_SECOND_CHAN_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(espnow_receive));
    ESP_ERROR_CHECK(esp_now_register_send_cb(espnow_send_callback));

    for (size_t index = 0u; index < sizeof(paired_nodes) / sizeof(paired_nodes[0]); ++index) {
        paired_node_t *node = paired_node(paired_nodes[index].node_id);
        if (node == NULL) {
            continue;
        }
        esp_now_peer_info_t peer = {0};
        memcpy(peer.peer_addr, node->mac, sizeof(node->mac));
        memcpy(peer.lmk, node->lmk, sizeof(node->lmk));
        peer.channel = SSG_RADIO_CHANNEL;
        peer.ifidx = WIFI_IF_STA;
        peer.encrypt = true;
        ESP_ERROR_CHECK(esp_now_add_peer(&peer));
    }

    if (SSG_WIFI_SSID[0] == '\0') {
        network_state = BRIDGE_WIFI_DISABLED;
        ESP_LOGW(TAG, "Wi-Fi is disabled until local credentials are provisioned");
        return;
    }
    wifi_config_t station = {0};
    strlcpy((char *)station.sta.ssid, SSG_WIFI_SSID, sizeof(station.sta.ssid));
    strlcpy((char *)station.sta.password, SSG_WIFI_PASSWORD, sizeof(station.sta.password));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &station));
    ESP_ERROR_CHECK(esp_wifi_connect());
}

static void route_hub_packet(const sg_packet_t *packet, const uint8_t *bytes, size_t length)
{
    if (packet->dst == SG_NODE_ENTRANCE || packet->dst == SG_NODE_CONSOLE) {
        paired_node_t *node = paired_node(packet->dst);
        if (node == NULL) {
            ESP_LOGW(TAG, "packet route denied for unpaired node %u", packet->dst);
            return;
        }
        (void)enqueue_packet(radio_tx_queue, bytes, length);
    } else if (packet->dst == SG_NODE_CLOUD || packet->dst == SG_NODE_BRIDGE ||
               packet->dst == SG_NODE_HUB) {
        if (!enqueue_packet(cloud_tx_queue, bytes, length)) {
            ESP_LOGW(TAG, "cloud uplink dropped: bounded MQTT queue is full");
        }
    }
}

static void on_hub_uart_packet(const sg_packet_t *packet,
                               const uint8_t *payload, void *context)
{
    (void)context;
    if (packet == NULL || payload == NULL || packet->src != SG_NODE_HUB) {
        return;
    }
    const uint8_t *raw = payload - SG_HEADER_BYTES;
    size_t length = SG_HEADER_BYTES + packet->payload_len + SG_CRC_BYTES;
    route_hub_packet(packet, raw, length);
}

static void uart_task(void *argument)
{
    (void)argument;
    uint8_t input[128];
    sg_uart_stream_t stream;
    sg_uart_stream_init(&stream);
    for (;;) {
        int count = uart_read_bytes(SSG_UART_PORT, input, sizeof(input), pdMS_TO_TICKS(50u));
        if (count < 0) {
            network_state = BRIDGE_UART_ERROR;
            vTaskDelay(pdMS_TO_TICKS(100u));
            continue;
        }
        if (count > 0) {
            sg_uart_stream_feed(&stream, input, (size_t)count,
                                on_hub_uart_packet, NULL);
        }
    }
}

static void hub_tx_task(void *argument)
{
    (void)argument;
    packet_item_t packet;
    uint8_t encoded[SSG_FRAME_BUFFER_SIZE];
    for (;;) {
        if (xQueueReceive(to_hub_queue, &packet, portMAX_DELAY) != pdPASS) {
            continue;
        }
        size_t encoded_len = 0u;
        if (sg_uart_encode(packet.bytes, packet.length, encoded, sizeof(encoded),
                           &encoded_len) == SG_WIRE_OK) {
            int written = uart_write_bytes(SSG_UART_PORT, (const char *)encoded, encoded_len);
            if (written != (int)encoded_len) {
                ESP_LOGW(TAG, "UART packet write was incomplete");
            }
        }
    }
}

static void radio_tx_task(void *argument)
{
    (void)argument;
    radio_tx_task_handle = xTaskGetCurrentTaskHandle();
    packet_item_t packet;
    for (;;) {
        if (xQueueReceive(radio_tx_queue, &packet, portMAX_DELAY) != pdPASS) {
            continue;
        }
        sg_packet_t decoded;
        const uint8_t *payload = NULL;
        if (sg_packet_decode(packet.bytes, packet.length, &decoded, &payload) != SG_WIRE_OK) {
            continue;
        }
        paired_node_t *node = paired_node(decoded.dst);
        if (node == NULL) {
            continue;
        }
        bool delivered = false;
        for (uint8_t attempt = 0u; attempt < SSG_LINK_RETRIES; ++attempt) {
            radio_send_result = 0u;
            (void)ulTaskNotifyTake(pdTRUE, 0u);
            if (esp_now_send(node->mac, packet.bytes, packet.length) == ESP_OK &&
                ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250u)) != 0u &&
                radio_send_result == 1u) {
                delivered = true;
                break;
            }
            if (attempt + 1u < SSG_LINK_RETRIES) {
                vTaskDelay(pdMS_TO_TICKS(100u * (attempt + 1u)));
            }
        }
        if (!delivered) {
            ESP_LOGW(TAG, "ESP-NOW link delivery failed after bounded retries");
        }
        (void)payload;
    }
}

static void cloud_tx_task(void *argument)
{
    (void)argument;
    packet_item_t packet;
    for (;;) {
        if (network_state != BRIDGE_MQTT_CONNECTED || mqtt_client == NULL) {
            vTaskDelay(pdMS_TO_TICKS(250u));
            continue;
        }
        if (xQueueReceive(cloud_tx_queue, &packet, pdMS_TO_TICKS(250u)) != pdPASS) {
            continue;
        }
        bool published = false;
        for (uint8_t attempt = 0u; attempt < SSG_LINK_RETRIES; ++attempt) {
            int message_id = esp_mqtt_client_publish(mqtt_client, "ssg/v1/up",
                (const char *)packet.bytes, packet.length, 1, 0);
            if (message_id >= 0) {
                published = true;
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(200u * (attempt + 1u)));
        }
        if (!published) {
            ESP_LOGW(TAG, "MQTTS publish failed after bounded retries");
        }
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
    to_hub_queue = xQueueCreate(SSG_ROUTING_QUEUE_DEPTH, sizeof(packet_item_t));
    radio_tx_queue = xQueueCreate(SSG_ROUTING_QUEUE_DEPTH, sizeof(packet_item_t));
    cloud_tx_queue = xQueueCreate(SSG_ROUTING_QUEUE_DEPTH, sizeof(packet_item_t));
    if (to_hub_queue == NULL || radio_tx_queue == NULL || cloud_tx_queue == NULL) {
        ESP_LOGE(TAG, "routing queues could not be allocated");
        abort();
    }

    uart_config_t uart_config = {
        .baud_rate = SG_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(SSG_UART_PORT, SSG_RX_BUFFER_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(SSG_UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(SSG_UART_PORT, SSG_UART_TX_GPIO, SSG_UART_RX_GPIO,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    init_network();
    if (xTaskCreate(uart_task, "uart_rx", 4096, NULL, 8, NULL) != pdPASS ||
        xTaskCreate(hub_tx_task, "uart_tx", 3072, NULL, 7, NULL) != pdPASS ||
        xTaskCreate(radio_tx_task, "espnow_tx", 3072, NULL, 6, NULL) != pdPASS ||
        xTaskCreate(cloud_tx_task, "mqtt_tx", 3072, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "routing task creation failed");
        abort();
    }
    ESP_LOGI(TAG, "Bridge ready; network state=%d", (int)network_state);
}
