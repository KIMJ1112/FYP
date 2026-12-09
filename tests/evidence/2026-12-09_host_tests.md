# Host test evidence — 2026-12-09

Environment: Windows PowerShell, Python 3.13.5, MinGW GCC (C11).

| Command | Result |
|---|---|
| `python protocol/tools/generate_wire_contract.py --check` | PASS, exit 0 |
| `python -m unittest discover -s tests/protocol -p 'test_*.py' -v` | PASS, 7 tests |
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/common/protocol/include -Iprotocol/generated tests/protocol/test_sg_wire.c firmware/common/protocol/src/sg_wire.c -o .tools/test_sg_wire.exe; .tools/test_sg_wire.exe` | PASS |
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/common/protocol/include -Ifirmware/common/control/include tests/protocol/test_sg_control.c firmware/common/control/src/sg_control.c -o .tools/test_sg_control.exe; .tools/test_sg_control.exe` | PASS |
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/guardian_hub/include tests/sensors/test_sg_sensor_decode.c firmware/guardian_hub/src/sg_sensor_decode.c -o .tools/test_sg_sensor_decode.exe; .tools/test_sg_sensor_decode.exe` | PASS |
| `gcc -std=c11 -Wall -Wextra -Werror -Ifirmware/common/protocol/include -Iprotocol/generated tests/protocol/test_sg_uart_stream.c firmware/common/protocol/src/sg_uart_stream.c firmware/common/protocol/src/sg_wire.c -o .tools/test_sg_uart_stream.exe; .tools/test_sg_uart_stream.exe` | PASS |
| `python -m pytest backend/tests -q` | PASS, 5 tests |
| `python -m compileall -q backend/app backend/tests` | PASS |

The control test covers uncalibrated ON rejection, invalid calibration limits, stale revisions, zero TTL, pending feedback timing, successful current feedback, fault lock, minimum healthy unlock time, and channel isolation. The protocol tests cover COBS boundaries, CRC check value, golden packet round trips, invalid fields/length/CRC, and unknown message handling. The sensor decoder test covers known SHT31/DS18B20 CRC vectors, corrupt CRC rejection, temperature/humidity conversion and range checks, INA219 signed current/shunt conversion and conversion-ready/overflow flags, and MQ-2 ADC/divider scaling input bounds.
The UART stream test covers frames split across input calls, concatenated packets, malformed COBS/CRC, oversized frame discard, and resynchronization at the next delimiter.

TypeScript tests are `NOT_RUN`: Node.js was not installed or available on PATH. No physical firmware or peripheral test is represented here.
