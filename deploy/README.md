# Cloud deployment scaffold

This deployment is a configuration scaffold. It contains an API container, an internal TLS Mosquitto listener, and a Caddy HTTPS edge. It does not contain certificates, broker password files, a web bundle, or an admin password. Docker/Caddy/Mosquitto deployment has not been run in this workspace.

Before running locally, create untracked `deploy/.env` with `SSG_DOMAIN`, copy `backend/.env.example` to `backend/.env`, provision accounts, place CA/broker certificates under `deploy/mosquitto/certs/`, and create `deploy/mosquitto/passwordfile` using `mosquitto_passwd`. Review the broker ACL for the installed Mosquitto version and create distinct least-privilege accounts. Never expose the broker's port 8883 directly from the Compose file without firewall and TLS review.

The current Caddy route intentionally returns 503 for the web application until a tested React build is added. No deployment or security acceptance is claimed.
