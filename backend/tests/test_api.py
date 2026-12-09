from __future__ import annotations

import json
import time
from types import SimpleNamespace
from pathlib import Path
from uuid import uuid4

from fastapi.testclient import TestClient

from backend.app.config import Settings
from backend.app.main import create_app
from backend.app.models import Command, DeviceCredential, Event, LatestState, User
from backend.app.mqtt import MqttBridge
from backend.app.security import hash_password, hash_secret


def build_client(tmp_path: Path, publisher=None):
    settings = Settings(
        database_url="sqlite://",
        evidence_dir=tmp_path / "private-evidence",
        session_ttl_seconds=3600,
        evidence_max_bytes=64,
        max_state_age_seconds=5,
        cookie_secure=False,
        web_origin="http://testserver",
    )
    app = create_app(settings, command_publisher=publisher)
    client = TestClient(app)
    client.__enter__()
    db = app.state.session_factory()
    db.add(User(username="operator", password_hash=hash_password("test-password"), role="operator"))
    db.add(
        DeviceCredential(
            site_id="site-a",
            hub_id="hub-a",
            source_id="hub",
            token_hash=hash_secret("local-test-device-token"),
            active=True,
        )
    )
    db.commit()
    db.close()
    return client, settings


def login(client: TestClient) -> str:
    response = client.post(
        "/api/v1/auth/login",
        json={"username": "operator", "password": "test-password"},
    )
    assert response.status_code == 200
    return response.json()["csrf_token"]


def test_device_telemetry_auth_and_idempotency(tmp_path):
    client, _ = build_client(tmp_path)
    try:
        body = {
            "boot_id": 71,
            "seq": 4,
            "uptime_ms": 1200,
            "time_quality": "unknown",
            "quality": "valid",
            "payload": {"temperature_centi_c": 2410},
        }
        denied = client.post("/api/v1/device/telemetry", json=body)
        assert denied.status_code == 401
        headers = {"X-Device-Token": "local-test-device-token"}
        first = client.post("/api/v1/device/telemetry", json=body, headers=headers)
        second = client.post("/api/v1/device/telemetry", json=body, headers=headers)
        assert first.status_code == second.status_code == 200
        assert first.json()["duplicate"] is False
        assert second.json()["duplicate"] is True
    finally:
        client.__exit__(None, None, None)


def test_state_staleness_and_operator_command_publish(tmp_path):
    published = []

    def publisher(hub_id, payload):
        published.append((hub_id, payload))
        return True

    client, _ = build_client(tmp_path, publisher)
    try:
        headers = {"X-Device-Token": "local-test-device-token"}
        state = client.post(
            "/api/v1/device/state",
            json={"boot_id": 7, "seq": 4, "state_rev": 2,
                  "payload": {"ch1": {"phase": "OFF"}}},
            headers=headers,
        )
        assert state.status_code == 200
        csrf = login(client)
        view = client.get("/api/v1/hubs/hub-a/state")
        assert view.status_code == 200
        assert view.json()["fresh"] is True
        command = client.post(
            "/api/v1/hubs/hub-a/commands",
            headers={"X-CSRF-Token": csrf, "Origin": "http://testserver"},
            json={"cmd_id": str(uuid4()), "op": "SET_CHANNEL", "target": 1,
                  "value": 0, "expected_state_rev": 2},
        )
        assert command.status_code == 202
        assert command.json()["result"] == "pending"
        assert len(published) == 1
        assert published[0][0] == "hub-a"

        invalid = client.post(
            "/api/v1/hubs/hub-a/commands",
            headers={"X-CSRF-Token": csrf, "Origin": "http://testserver"},
            json={"cmd_id": str(uuid4()), "op": "SET_CHANNEL", "target": 1,
                  "value": 3, "expected_state_rev": 2},
        )
        assert invalid.status_code == 422
    finally:
        client.__exit__(None, None, None)


def test_csrf_and_missing_command_transport_fail_closed(tmp_path):
    client, _ = build_client(tmp_path)
    try:
        client.post(
            "/api/v1/device/state",
            json={"boot_id": 1, "seq": 1, "state_rev": 0, "payload": {}},
            headers={"X-Device-Token": "local-test-device-token"},
        )
        login(client)
        body = {"cmd_id": str(uuid4()), "op": "ALL_OFF", "target": 0,
                "value": 0, "expected_state_rev": 0}
        no_csrf = client.post("/api/v1/hubs/hub-a/commands", json=body)
        assert no_csrf.status_code == 403
        csrf = client.cookies.get("ssg_csrf")
        unavailable = client.post(
            "/api/v1/hubs/hub-a/commands", json=body,
            headers={"X-CSRF-Token": csrf, "Origin": "http://testserver"},
        )
        assert unavailable.status_code == 503
    finally:
        client.__exit__(None, None, None)


def test_private_jpeg_upload_and_authenticated_read(tmp_path):
    client, settings = build_client(tmp_path)
    event_id = uuid4()
    try:
        db = client.app.state.session_factory()
        db.add(Event(
            event_id=str(event_id), site_id="site-a", hub_id="hub-a", source_id="hub",
            event_type="door_open", severity="warning", received_at=time.time(),
            payload_json=json.dumps({}),
        ))
        db.commit()
        db.close()

        image = b"\xff\xd8mock-jpeg\xff\xd9"
        headers = {"X-Device-Token": "local-test-device-token", "Content-Type": "image/jpeg"}
        uploaded = client.post(f"/api/v1/device/evidence/{event_id}", content=image, headers=headers)
        duplicate = client.post(f"/api/v1/device/evidence/{event_id}", content=image, headers=headers)
        assert uploaded.status_code == duplicate.status_code == 200
        assert duplicate.json()["duplicate"] is True
        files = list(settings.evidence_dir.rglob("*.jpg"))
        assert len(files) == 1
        assert files[0].read_bytes() == image
        assert client.get(f"/api/v1/events/{event_id}/image").status_code == 401
        login(client)
        downloaded = client.get(f"/api/v1/events/{event_id}/image")
        assert downloaded.status_code == 200
        assert downloaded.content == image
    finally:
        client.__exit__(None, None, None)


def test_mqtt_adapter_uses_non_retained_qos_and_stores_final_result(tmp_path):
    client, settings = build_client(tmp_path)
    try:
        db = client.app.state.session_factory()
        db.add(LatestState(
            hub_id="hub-a", site_id="site-a", boot_id=5, seq=9, state_rev=3,
            received_at=time.time(), payload_json="{}",
        ))
        db.add(Command(
            cmd_id="00000000-0000-0000-0000-000000000123",
            site_id="site-a", hub_id="hub-a", user_id=1,
            op="SET_CHANNEL", target=1, value=1, expected_state_rev=3,
            expires_at=time.time() + 5, result="pending", created_at=time.time(),
        ))
        db.commit()
        db.close()

        bridge = MqttBridge(settings, client.app.state.session_factory)

        class FakeClient:
            def __init__(self):
                self.last = None

            def publish(self, topic, payload, qos, retain):
                self.last = (topic, json.loads(payload), qos, retain)
                return SimpleNamespace(rc=0)

            def subscribe(self, topic, qos):
                self.last_subscription = (topic, qos)

        fake = FakeClient()
        bridge.client = fake
        bridge.connected = True
        expires = time.time() + 5
        assert bridge.publish_command("hub-a", {
            "cmd_id": "00000000-0000-0000-0000-000000000123",
            "op": "SET_CHANNEL", "target": 1, "value": 1,
            "expected_state_rev": 3, "expires_at": expires,
        }) is True
        topic, envelope, qos, retain = fake.last
        assert topic == "ssg/v1/sites/site-a/hubs/hub-a/commands/request"
        assert qos == 1 and retain is False
        assert envelope["payload"]["op"] == "SET_CHANNEL"

        bridge._on_message(None, None, SimpleNamespace(
            topic="ssg/v1/sites/site-a/hubs/hub-a/commands/result",
            payload=json.dumps({
                "schema_version": 1, "site_id": "site-a", "hub_id": "hub-a",
                "payload": {"cmd_id": "00000000-0000-0000-0000-000000000123",
                            "result": "executed", "reason": "none", "state_rev": 4},
            }).encode(),
        ))
        db = client.app.state.session_factory()
        command = db.get(Command, "00000000-0000-0000-0000-000000000123")
        assert command.result == "executed"
        assert command.result_reason == "none"
        assert command.result_state_rev == 4
        db.close()
    finally:
        client.__exit__(None, None, None)
