# Guardian cloud API (partial implementation)

The API currently provides Argon2id user login with secure-cookie/CSRF handling, hashed per-device token authentication, SQLite telemetry/state/event storage, duplicate telemetry handling, private bounded JPEG storage, stale-state checks, command request validation, audit rows, and a read-only rule-draft endpoint. The optional MQTT adapter uses TLS certificate validation, non-retained QoS 1 command requests, and command-result updates. Broker delivery and device execution remain separate states.

## Local host tests

Install the pinned test dependencies with `python -m pip install -r backend/requirements-dev.txt`, then run:

```powershell
python -m pytest backend/tests -q
python -m compileall -q backend/app backend/tests
```

Tests use an in-memory SQLite database and explicit dummy tokens. They do not contact a broker, cloud provider, external LLM, or device.

## Local mock server

Create a local-only environment file from `.env.mock.example`, replace the sample password with a local password, and run from the repository root:

```powershell
$env:SSG_DATABASE_URL = "sqlite:///./backend/data/mock-guardian.db"
$env:SSG_EVIDENCE_DIR = "./backend/data/mock-private-evidence"
$env:SSG_COOKIE_SECURE = "false"
$env:SSG_WEB_ORIGIN = "http://127.0.0.1:8000"
$env:SSG_BOOTSTRAP_USERNAME = "mock-operator"
$env:SSG_BOOTSTRAP_PASSWORD = "<local-only password>"
python -m uvicorn backend.app.main:app --host 127.0.0.1 --port 8000
```

This mock server has no command transport unless a test publisher is injected; command submissions return 503. Create a device credential with `python backend/tools/provision_device.py ...`; the generated token is printed once and must be stored locally.

## Device credential provisioning

Each device credential is random and only its SHA-256 digest is stored. Provision locally after setting `SSG_DATABASE_URL`:

```powershell
python backend/tools/provision_device.py --site-id studio-a --hub-id hub-main --source-id hub
```

Keep the printed token in the device's untracked local provisioning file. Do not paste it into reports or commit it. Device tokens are independent of ESP-NOW MAC/LMK records.

## Current boundaries

- Database tables are created on startup; schema migrations and backup/restore jobs are not implemented.
- MQTT connects only when host, username, password, and CA file are configured. It requires the pinned `paho-mqtt` dependency and a broker account/ACL provisioned outside Git.
- MQTT command publish returning success means the broker client accepted the publish request; the API reports `pending`. Only a later validated result message changes it to a final state.
- State boot changes and command expiry trust still require an authenticated device-session design. See `docs/adr/0002-hub-session-id-and-command-freshness.md`.
- User-to-site access control, password reset, account administration, image retention, AI provider integration, React UI, and deployment verification remain open.
- No production user, device token, TLS certificate, broker password file, or cloud credential is included.
