idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "." "../include"
    REQUIRES protocol nvs_flash esp_wifi esp_event esp_netif driver esp_http_client mbedtls esp_psram
)
