# Bridge S3 firmware

This ESP-IDF target uses UART1 on GPIO4/5 at 115200 8N1, validates COBS/CRC packets, and routes bounded wire packets among the STM32, authorized ESP-NOW peers, and MQTT over TLS. The locally configured entrance and console peers use encrypted unicast and are denied unless both MAC and LMK are nonzero. MQTT traffic uses `ssg/v1/up` and `ssg/v1/down` with the shared binary packet contract and ESP-IDF root-certificate bundle.

The Bridge and local ESP-NOW nodes use channel 6. Its Wi-Fi connection is dropped when the AP uses another channel; configure the AP to channel 6 before network operation. The image uses a 2 MB partition/build ceiling, which does not establish the installed module's Flash capacity. Build with `pio run -d firmware/bridge_s3`.

Radio and MQTT sends use bounded queues and at most three link retries. ESP-NOW send completion means link-layer delivery only; the Bridge does not convert it into business execution success. Pair authorization is provisioned locally and is not yet stored as a dynamic pairing database. Hardware behavior remains untested.
