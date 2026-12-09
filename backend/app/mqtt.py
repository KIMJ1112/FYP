from __future__ import annotations

import json
import ssl
import time
from datetime import UTC, datetime
from typing import Any

from sqlalchemy import select
from sqlalchemy.orm import Session, sessionmaker

from .config import Settings
from .models import Audit, Command, LatestState


class MqttBridge:
    """TLS MQTT adapter; broker acceptance is only a queued command state."""

    def __init__(self, settings: Settings, session_factory: sessionmaker[Session]):
        self.settings = settings
        self.session_factory = session_factory
        self.client = None
        self.connected = False

    def start(self) -> None:
        if not all((self.settings.mqtt_host, self.settings.mqtt_username,
                    self.settings.mqtt_password, self.settings.mqtt_ca_file)):
            raise RuntimeError("MQTT TLS host, account and CA file must be configured")
        import paho.mqtt.client as mqtt

        client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id="ssg-backend",
            protocol=mqtt.MQTTv311,
        )
        client.username_pw_set(self.settings.mqtt_username, self.settings.mqtt_password)
        client.tls_set(
            ca_certs=self.settings.mqtt_ca_file,
            cert_reqs=ssl.CERT_REQUIRED,
            tls_version=ssl.PROTOCOL_TLS_CLIENT,
        )
        client.tls_insecure_set(False)
        client.on_connect = self._on_connect
        client.on_disconnect = self._on_disconnect
        client.on_message = self._on_message
        client.connect(self.settings.mqtt_host, self.settings.mqtt_port, keepalive=45)
        client.loop_start()
        self.client = client

    def stop(self) -> None:
        client, self.client = self.client, None
        if client is not None:
            client.disconnect()
            client.loop_stop()
        self.connected = False

    def _topic(self, site_id: str, hub_id: str, suffix: str) -> str:
        return f"ssg/v1/sites/{site_id}/hubs/{hub_id}/{suffix}"

    def publish_command(self, hub_id: str, command: dict[str, Any]) -> bool:
        if not self.connected or self.client is None:
            return False
        with self.session_factory() as db:
            state = db.get(LatestState, hub_id)
            if state is None:
                return False
            envelope = {
                "schema_version": 1,
                "site_id": state.site_id,
                "hub_id": hub_id,
                "source_id": "cloud",
                "cmd_id": command["cmd_id"],
                "issued_at": datetime.now(UTC).isoformat(),
                "expires_at": datetime.fromtimestamp(command["expires_at"], UTC).isoformat(),
                "payload": {
                    "op": command["op"],
                    "target": command["target"],
                    "value": command["value"],
                    "expected_state_rev": command["expected_state_rev"],
                },
            }
        result = self.client.publish(
            self._topic(state.site_id, hub_id, "commands/request"),
            json.dumps(envelope, separators=(",", ":")),
            qos=1,
            retain=False,
        )
        return result.rc == 0

    def _on_connect(self, client, _userdata, _flags, reason_code, _properties=None) -> None:
        self.connected = int(reason_code) == 0
        if not self.connected:
            return
        with self.session_factory() as db:
            hubs = db.scalars(select(LatestState)).all()
            targets = {(row.site_id, row.hub_id) for row in hubs}
        for site_id, hub_id in targets:
            self.subscribe_hub(site_id, hub_id)

    def subscribe_hub(self, site_id: str, hub_id: str) -> None:
        if self.connected and self.client is not None:
            self.client.subscribe(self._topic(site_id, hub_id, "commands/result"), qos=1)

    def _on_disconnect(self, _client, _userdata, _disconnect_flags,
                       _reason_code, _properties=None) -> None:
        self.connected = False

    def _on_message(self, _client, _userdata, message) -> None:
        try:
            envelope = json.loads(message.payload.decode("utf-8"))
            if not isinstance(envelope, dict) or envelope.get("schema_version") != 1:
                return
            site_id = envelope.get("site_id")
            hub_id = envelope.get("hub_id")
            payload = envelope.get("payload")
            if not isinstance(site_id, str) or not isinstance(hub_id, str) or not isinstance(payload, dict):
                return
            if message.topic != self._topic(site_id, hub_id, "commands/result"):
                return
            cmd_id = str(payload.get("cmd_id", envelope.get("cmd_id", "")))
            result = payload.get("result")
            if result not in {"received", "pending", "executed", "rejected", "failed", "expired"}:
                return
            with self.session_factory() as db:
                command = db.get(Command, cmd_id)
                state = db.get(LatestState, hub_id)
                if command is None or state is None or command.hub_id != hub_id or command.site_id != site_id:
                    return
                command.result = result
                reason = payload.get("reason")
                if isinstance(reason, (str, int)):
                    command.result_reason = str(reason)[:32]
                state_rev = payload.get("state_rev")
                if isinstance(state_rev, int) and 0 <= state_rev <= 0xFFFFFFFF:
                    command.result_state_rev = state_rev
                if result in {"executed", "rejected", "failed", "expired"}:
                    command.finished_at = time.time()
                db.add(Audit(
                    actor="device",
                    action="command_result",
                    resource=f"{hub_id}/{cmd_id}"[:120],
                    created_at=time.time(),
                    result=result,
                ))
                db.commit()
        except (UnicodeDecodeError, json.JSONDecodeError, TypeError, ValueError):
            return
