# Bridge provisioning

Copy `provision.example.h` to the ignored `provision.local.h` and fill only
locally authorized credentials and paired device MAC/LMK values. ESP-NOW data
is ignored until both peer identity and a nonzero LMK are configured. The
network and all paired ESP-NOW nodes use channel 6; the Wi-Fi access point must
be configured to channel 6 for simultaneous operation.
