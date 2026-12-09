# 2026-12-09_005 Cloud API foundation

## Goal and starting state

The repository had cloud requirements but no API package. This round builds a host-testable FastAPI/SQLite foundation and a Docker deployment scaffold without adding real credentials or claiming a live server deployment.

## Implemented paths

- `backend/app/main.py` creates the FastAPI application, database engine, SQLite tables, and optional MQTT lifecycle. Login uses Argon2id hashes, stores only a hash of an opaque session token, sets an HttpOnly/Secure/SameSite session cookie, and requires a double-submit CSRF token plus matching configured Origin for state-changing user routes. Login attempts are rate limited per remote address in the process.
- Device endpoints authenticate an independent random token through its SHA-256 hash in `device_credentials`. Telemetry identity is `(hub, source, boot_id, seq)` and duplicates are accepted idempotently. State records have receive time and a freshness response; event payloads remain JSON with server receipt time.
- JPEG upload checks content type, streams at most the configured size, checks the JPEG envelope, stores under a private evidence directory using a sanitized site directory and UUID filename, and records SHA-256. Image retrieval requires an authenticated session.
- Command requests validate the operation-specific target/value, user role, CSRF token, fresh state, state revision, command ID and fixed five-second expiry. They require an injected or configured publisher and respond `pending`; publisher absence/failure does not look like successful execution. Command results can later be updated by the MQTT adapter.
- The rule-draft endpoint produces a bounded disabled draft, checks referenced event IDs, and cannot directly execute a rule. It is a deterministic validation fallback; no LLM is connected.
- `backend/app/mqtt.py` configures Paho TLS with certificate verification, non-retained QoS 1 publish, result-topic subscription, and final-result persistence. The live client only starts when MQTT host/user/password/CA settings are present.
- The Compose/Caddy/Mosquitto files are a deployment scaffold. Mosquitto is internal-only in Compose and requires local certificate/password files. Caddy serves API routes; the web route returns 503 until a tested frontend bundle is added.

## Data and security limits

The current SQLite schema has tables for users, sessions, device credentials, telemetry, latest state, events, commands, evidence, and audit rows. Startup uses `create_all`; migrations, scheduled backup/restore, image retention, user/site authorization, account administration, and access revocation workflows are not implemented. Device boot/session freshness still depends on ADR 0002. A broker TLS adapter is present but `paho-mqtt` is not installed in the host environment, so its live lifecycle and ACL have not been verified. The mock and deployment settings must remain isolated; no database, test tokens, password, certificate, or domain credential is committed.

## Verification

| Command | Result |
|---|---|
| `python -m pytest backend/tests -q` | PASS, 5 host tests |
| `python -m compileall -q backend/app backend/tests` | PASS |
| `python backend/tools/provision_device.py --help` | PASS |
| API service startup with production settings | NOT_RUN |
| Paho broker/TLS/ACL integration | NOT_RUN, package/broker not installed |
| Docker Compose/container build | NOT_RUN, Docker unavailable |
| React/web build | NOT_RUN, no frontend package and Node/npm unavailable |

Test results and limitations are also recorded in `tests/evidence/2026-12-09_backend_host_tests.md`. These are host tests only; they do not establish cloud security deployment or device integration.

## Next steps

Resolve Hub session IDs and command expiry, connect Hub results and Bridge MQTT envelopes end to end, install/pin/test Paho and a local TLS broker, add migrations and per-site authorization, then implement the React console. The `.env` samples are templates; create real local credentials only outside Git. No billing, cloud deployment, or external messaging was performed.
