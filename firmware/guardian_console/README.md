# Guardian Console firmware

The ESP-IDF target drives the candidate ST7789 panel over SPI2 at 1 MHz, uses GPIO 4/5 for encoder direction and GPIO 15/16/17 for active-low channel/ACK keys, and transmits a 24-pixel RMT strip as four six-pixel zones. The display shows environment, door/PIR, channel, and Bridge state from validated shared-protocol snapshots. Channel keys send expiring `SET_CHANNEL` requests and show pending state until feedback arrives.

An encrypted ESP-NOW Bridge peer is required for radio input/output. The current LCD color, orientation, actual TFT controller, backlight current, key direction, and LED supply behavior require hardware tests. The image uses a 2 MB build ceiling only. No module was connected.
