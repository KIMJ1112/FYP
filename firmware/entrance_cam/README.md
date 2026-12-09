# Entrance CAM firmware

This ESP-IDF target follows the documented OV3660 GPIO map, samples both door contacts and PIR, debounces door transitions for 50 ms, and waits 500 ms before marking persistent equal-contact readings as a wiring fault. PIR remains `WARMUP` for the configured 60-second software interval; verify the installed sensor's actual warm-up before relying on its status.

Capture requests use a two-entry queue. JPEG upload is HTTPS POST with a TLS certificate bundle, bearer token, and event ID; each upload has an 8-second timeout and no more than three attempts. The ESP-IDF Camera component is locked to 2.0.10 in `dependencies.lock`.

Camera initialization stays disabled until the CAM board PSRAM mode and PWDN/RESET GPIOs are verified. The shared ESP-NOW channel is 6; a configured Wi-Fi AP on another channel is disconnected. The 2 MB build/partition ceiling is not a Flash measurement. No hardware operation or camera upload was run.
