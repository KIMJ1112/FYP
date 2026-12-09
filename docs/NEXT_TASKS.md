# Next tasks

Updated: 2026-12-09

1. Bench-test the Hub SHT31, INA219, DS18B20 and MQ-2 paths against measured wiring and references; verify 1-Wire interrupt masking/latency. Keep calibration and protection limits disabled until measured.
2. Finish Hub/Bridge UART integration: route accepted command/snapshot/telemetry messages, add link timeout and reply/event producers, then verify in a host pair or hardware loopback. Keep remote ON disabled until the session-ID and command-freshness gate in ADR 0002 is resolved.
3. Add bounded local rule, node lifecycle, sensor-fusion, and equipment-health modules with unit tests before wiring them into FreeRTOS tasks.
4. Add application-layer ACK/deduplication and snapshot/event mapping in Hub, Bridge, Entrance, and Console; keep packet TTL enforcement in the STM32 authority.
5. Complete the command/session freshness contract, then implement Hub command ingress/deduplication/results and verify it against Bridge using the host frame parser.
6. Run backend migrations, site/user authorization, MQTT TLS/ACL integration, and command result tests; the FastAPI/SQLite core and five host tests are in place.
7. Implement the React/ECharts console against the generated TypeScript contract after Node.js is installed; test pending/final state and WebSocket reconnect behavior.
8. Complete PCB-ready review packages and parameterized OpenSCAD models; keep unmeasured dimensions as blockers and do not label models production-ready.
9. Run the pinned CI workflow after a remote is configured and the branch is pushed; retain the hosted result.
10. Keep T04-T26 and T28-T29 `NOT_RUN` until their required hardware/system evidence exists. T01-T03 are only `PARTIAL` for host decoding/scaling and T27 is only `PARTIAL` because TypeScript was not run. Use `tests/measurement_template.csv` before enabling camera, relay protection, or calibrated output.

## Hardware evidence needed

Record the outstanding acceptance values in `tests/measurement_template.csv`: board revisions and power paths; actual S3 Flash/PSRAM; CAM PWDN/RESET; NUCLEO variant; relay trigger and coil current; INA219 addresses/calibration; load current and inrush; TFT rail/backlight; PIR output and warm-up; MQ-2 divider range; DS18B20 order; router channel; and available instruments. Do not substitute nominal values for measurements.
