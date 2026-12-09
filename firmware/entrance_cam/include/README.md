# Entrance node provisioning

The OV3660 data and SCCB GPIOs follow `hardware/pinmap.csv`. The board's
camera PWDN/RESET wiring, Flash/PSRAM population, PIR electrical level, and
upload endpoint must be verified before enabling camera capture or HTTPS upload.
Copy the provision template into a local ignored header only after provisioning
the authorized Bridge peer and TLS endpoint. No real peer MAC or credential is
stored in this repository.
