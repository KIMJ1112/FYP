# Hub sensor driver host evidence — 2026-12-09

The pure decoding module was built with MinGW GCC C11 and `-Wall -Wextra -Werror`. This host test does not emulate HAL timing or claim that any physical sensor was connected.

| Command | Result |
|---|---|
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/guardian_hub/include tests/sensors/test_sg_sensor_decode.c firmware/guardian_hub/src/sg_sensor_decode.c -o .tools/test_sg_sensor_decode.exe` | PASS |
| `& .tools/test_sg_sensor_decode.exe` | PASS, `sensor decode tests passed` |
| `& .tools/pio-venv/Scripts/pio.exe run -d firmware/guardian_hub` | PASS; 25,516 B RAM, 18,452 B Flash |

Coverage includes known SHT31 and DS18B20 CRC vectors, corrupted CRC rejection, temperature/humidity conversion, signed INA219 shunt/current conversion, conversion-ready and overflow status, MQ-2 ADC/divider scaling, invalid ADC range, and invalid scaling inputs. The INA219 scaling uses an unverified R100/100uA design profile. The MQ-2 uses 3.3V ADC reference and a 10k/15k divider candidate; these remain uncalibrated inputs.

## Not run

- I2C address scan, SHT31/INA219 transactions, INA current reference checks, and physical ADC range checks.
- DS18B20 presence, waveform timing, CRC behavior on the wire, resolution, and GPIO voltage.
- 1-Wire interrupt blackout and SafetyTask latency under live UART traffic.
- Warm-up baseline measurement or any MQ-2 gas concentration calibration.
- Relay protection interaction or powered load tests.

No firmware was flashed and no board or load was powered.
