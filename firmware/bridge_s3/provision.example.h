#ifndef SSG_PROVISION_EXAMPLE_H
#define SSG_PROVISION_EXAMPLE_H

/* Copy to include/provision.local.h and fill from a local, private provision record. */
#define SSG_WIFI_SSID ""
#define SSG_WIFI_PASSWORD ""
#define SSG_MQTT_URI "mqtts://broker.example.invalid:8883"
#define SSG_MQTT_USERNAME ""
#define SSG_MQTT_PASSWORD ""

/* Replace these zero placeholders with authorized peer values locally. */
#define SSG_ENTRANCE_MAC {0, 0, 0, 0, 0, 0}
#define SSG_ENTRANCE_LMK {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
#define SSG_CONSOLE_MAC {0, 0, 0, 0, 0, 0}
#define SSG_CONSOLE_LMK {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}

#endif
