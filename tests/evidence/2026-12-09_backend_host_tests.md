# Cloud API host evidence — 2026-12-09

Environment: Python 3.13.5, FastAPI 0.128.0, SQLAlchemy 2.0.39, Pydantic 2.10.3, argon2-cffi 21.3.0, pytest 8.3.4, httpx 0.28.1. Versions are pinned in `backend/requirements.txt` and `backend/requirements-dev.txt`. The API tests use in-memory SQLite and dummy test tokens.

| Command | Result |
|---|---|
| `python -m pytest backend/tests -q` | PASS, 5 tests |
| `python -m compileall -q backend/app backend/tests` | PASS |
| `python backend/tools/provision_device.py --help` | PASS; CLI usage only, no token generated |

Coverage includes device token rejection, telemetry duplicate idempotency, state freshness response, operator CSRF and revision checks, refusal without a command publisher, bounded/private JPEG evidence handling, authenticated image retrieval, MQTT command envelope QoS/retain settings through a fake client, and applying a validated final result to the command record.

## Not run

- `paho-mqtt` is pinned but is not installed in the host Python environment; no live MQTT broker/TLS/ACL test was run.
- Docker and Docker Compose are unavailable; container build, Mosquitto, Caddy, firewall, certificate, backup and restore checks are `NOT_RUN`.
- No React bundle exists yet; Node/npm are unavailable.
- No production user/device credentials, domain, TLS files, MQTT password file, or device were used.
- SQLite migrations, multi-site authorization, retention cleanup, and external AI integration remain incomplete.
