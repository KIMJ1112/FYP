# Guardian Console interface

GPIO assignments follow `hardware/pinmap.csv`. The UI uses the ESP-IDF ST7789
panel driver at a conservative 1 MHz SPI clock. Panel rail/backlight current,
color order, orientation, and EC11 direction require confirmation against the
installed modules. ESP-NOW control remains disabled until an encrypted Bridge
peer and local provisioning record are supplied.
