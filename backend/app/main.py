from __future__ import annotations

import asyncio
import hashlib
import json
import secrets
import time
from contextlib import asynccontextmanager
from datetime import UTC, datetime
from pathlib import Path
from typing import Any, Awaitable, Callable
from uuid import UUID

from fastapi import Depends, FastAPI, Header, HTTPException, Request, Response, WebSocket
from fastapi.responses import FileResponse
from sqlalchemy import create_engine, event as sqlalchemy_event, select
from sqlalchemy.exc import IntegrityError
from sqlalchemy.orm import Session, sessionmaker
from sqlalchemy.pool import StaticPool

from .config import Settings, load_settings
from .models import (
    Audit,
    Base,
    Command,
    DeviceCredential,
    Event,
    Evidence,
    LatestState,
    Telemetry,
    User,
    UserSession,
)
from .mqtt import MqttBridge
from .schemas import (
    CommandRequest,
    EventRequest,
    LoginRequest,
    RuleDraftRequest,
    StateRequest,
    TelemetryRequest,
)
from .security import constant_time_equal, hash_password, hash_secret, verify_password

CommandPublisher = Callable[[str, dict[str, Any]], bool | Awaitable[bool]]


def create_app(
    settings: Settings | None = None,
    command_publisher: CommandPublisher | None = None,
) -> FastAPI:
    config = settings or load_settings()
    if config.database_url.startswith("sqlite:///"):
        Path(config.database_url.removeprefix("sqlite:///" )).parent.mkdir(
            parents=True, exist_ok=True
        )
    engine_options: dict[str, Any] = {"future": True, "pool_pre_ping": True}
    if config.database_url in ("sqlite://", "sqlite:///:memory:"):
        engine_options.update(
            connect_args={"check_same_thread": False}, poolclass=StaticPool
        )
    elif config.database_url.startswith("sqlite:"):
        engine_options["connect_args"] = {"check_same_thread": False}
    engine = create_engine(config.database_url, **engine_options)
    if config.database_url.startswith("sqlite:"):
        @sqlalchemy_event.listens_for(engine, "connect")
        def configure_sqlite(dbapi_connection, _connection_record):
            cursor = dbapi_connection.cursor()
            cursor.execute("PRAGMA foreign_keys=ON")
            cursor.execute("PRAGMA busy_timeout=5000")
            cursor.execute("PRAGMA journal_mode=WAL")
            cursor.close()

    session_factory = sessionmaker(engine, expire_on_commit=False, class_=Session)
    failed_logins: dict[str, list[float]] = {}

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        Base.metadata.create_all(engine)
        mqtt_bridge = None
        app.state.mqtt_bridge = None
        app.state.command_publisher = command_publisher
        if config.bootstrap_username and config.bootstrap_password:
            with session_factory() as db:
                user = db.scalar(
                    select(User).where(User.username == config.bootstrap_username)
                )
                if user is None:
                    db.add(
                        User(
                            username=config.bootstrap_username,
                            password_hash=hash_password(config.bootstrap_password),
                            role="admin",
                            active=True,
                        )
                    )
                    db.commit()
        if command_publisher is None and config.mqtt_host:
            mqtt_bridge = MqttBridge(config, session_factory)
            mqtt_bridge.start()
            app.state.mqtt_bridge = mqtt_bridge
            app.state.command_publisher = mqtt_bridge.publish_command
        try:
            yield
        finally:
            if mqtt_bridge is not None:
                mqtt_bridge.stop()
            engine.dispose()

    app = FastAPI(title="Smart Studio Guardian API", version="1.0.0", lifespan=lifespan)
    app.state.session_factory = session_factory
    app.state.command_publisher = command_publisher

    def get_db():
        with session_factory() as db:
            yield db

    def append_audit(
        db: Session, actor: str, action: str, resource: str, result: str
    ) -> None:
        db.add(
            Audit(
                actor=actor,
                action=action,
                resource=resource[:120],
                created_at=time.time(),
                result=result,
            )
        )

    def authenticated_user(
        request: Request, db: Session = Depends(get_db)
    ) -> tuple[User, UserSession]:
        raw_token = request.cookies.get("ssg_session", "")
        if not raw_token:
            raise HTTPException(status_code=401, detail="authentication required")
        auth_session = db.get(UserSession, hash_secret(raw_token))
        if auth_session is None or auth_session.expires_at <= time.time():
            raise HTTPException(status_code=401, detail="session expired")
        user = db.get(User, auth_session.user_id)
        if user is None or not user.active:
            raise HTTPException(status_code=401, detail="user inactive")
        return user, auth_session

    def require_csrf(request: Request, user_and_session=Depends(authenticated_user)):
        user, auth_session = user_and_session
        cookie_token = request.cookies.get("ssg_csrf", "")
        header_token = request.headers.get("x-csrf-token", "")
        if (
            not cookie_token
            or not header_token
            or not constant_time_equal(cookie_token, header_token)
            or not constant_time_equal(header_token, auth_session.csrf_token)
        ):
            raise HTTPException(status_code=403, detail="CSRF validation failed")
        origin = request.headers.get("origin")
        if origin is not None and origin != config.web_origin:
            raise HTTPException(status_code=403, detail="origin denied")
        return user, auth_session

    def device_credential(
        x_device_token: str = Header(default="", alias="X-Device-Token"),
        db: Session = Depends(get_db),
    ) -> DeviceCredential:
        if not x_device_token or len(x_device_token) > 256:
            raise HTTPException(status_code=401, detail="device authentication required")
        credential = db.scalar(
            select(DeviceCredential).where(
                DeviceCredential.token_hash == hash_secret(x_device_token),
                DeviceCredential.active.is_(True),
            )
        )
        if credential is None:
            raise HTTPException(status_code=401, detail="device authentication failed")
        return credential

    @app.get("/healthz")
    def healthz():
        return {"status": "ok"}

    @app.post("/api/v1/auth/login")
    def login(body: LoginRequest, request: Request, response: Response,
              db: Session = Depends(get_db)):
        now = time.time()
        client_key = request.client.host if request.client else "unknown"
        attempts = [stamp for stamp in failed_logins.get(client_key, []) if now - stamp < 60]
        failed_logins[client_key] = attempts
        if len(attempts) >= 10:
            raise HTTPException(status_code=429, detail="login rate limit exceeded")
        user = db.scalar(select(User).where(User.username == body.username))
        if user is None or not user.active or not verify_password(user.password_hash, body.password):
            attempts.append(now)
            failed_logins[client_key] = attempts
            raise HTTPException(status_code=401, detail="invalid credentials")

        raw_session = secrets.token_urlsafe(32)
        csrf_token = secrets.token_urlsafe(32)
        expires_at = now + config.session_ttl_seconds
        db.add(
            UserSession(
                token_hash=hash_secret(raw_session),
                user_id=user.id,
                csrf_token=csrf_token,
                expires_at=expires_at,
            )
        )
        append_audit(db, user.username, "login", "session", "success")
        db.commit()
        response.set_cookie(
            "ssg_session", raw_session, max_age=config.session_ttl_seconds,
            httponly=True, secure=config.cookie_secure, samesite="strict", path="/",
        )
        response.set_cookie(
            "ssg_csrf", csrf_token, max_age=config.session_ttl_seconds,
            httponly=False, secure=config.cookie_secure, samesite="strict", path="/",
        )
        return {"username": user.username, "role": user.role, "csrf_token": csrf_token}

    @app.post("/api/v1/auth/logout")
    def logout(user_and_session=Depends(require_csrf), db: Session = Depends(get_db)):
        user, auth_session = user_and_session
        db.delete(auth_session)
        append_audit(db, user.username, "logout", "session", "success")
        db.commit()
        response = Response(status_code=204)
        response.delete_cookie("ssg_session", path="/")
        response.delete_cookie("ssg_csrf", path="/")
        return response

    @app.get("/api/v1/me")
    def me(user_and_session=Depends(authenticated_user)):
        user, _ = user_and_session
        return {"username": user.username, "role": user.role}

    @app.post("/api/v1/device/telemetry")
    def ingest_telemetry(
        body: TelemetryRequest,
        credential: DeviceCredential = Depends(device_credential),
        db: Session = Depends(get_db),
    ):
        existing = db.scalar(
            select(Telemetry.id).where(
                Telemetry.hub_id == credential.hub_id,
                Telemetry.source_id == credential.source_id,
                Telemetry.boot_id == body.boot_id,
                Telemetry.seq == body.seq,
            )
        )
        if existing is not None:
            return {"accepted": True, "duplicate": True}
        event_time = body.event_time_utc
        if event_time is not None and event_time.tzinfo is None:
            event_time = event_time.replace(tzinfo=UTC)
        record = Telemetry(
            site_id=credential.site_id,
            hub_id=credential.hub_id,
            source_id=credential.source_id,
            boot_id=body.boot_id,
            seq=body.seq,
            received_at=time.time(),
            event_time_utc=event_time.isoformat() if event_time else None,
            time_quality=body.time_quality,
            quality=body.quality,
            payload_json=json.dumps(body.payload, separators=(",", ":"), allow_nan=False),
        )
        db.add(record)
        try:
            db.commit()
        except IntegrityError:
            db.rollback()
            return {"accepted": True, "duplicate": True}
        return {"accepted": True, "duplicate": False}

    @app.post("/api/v1/device/state")
    def ingest_state(
        body: StateRequest,
        credential: DeviceCredential = Depends(device_credential),
        db: Session = Depends(get_db),
    ):
        current = db.get(LatestState, credential.hub_id)
        if current is not None and current.boot_id == body.boot_id:
            if body.seq <= current.seq:
                raise HTTPException(status_code=409, detail="stale state sequence")
            if body.state_rev < current.state_rev:
                raise HTTPException(status_code=409, detail="state revision moved backwards")
        received_at = time.time()
        serialized = json.dumps(body.payload, separators=(",", ":"), allow_nan=False)
        if current is None:
            current = LatestState(
                hub_id=credential.hub_id,
                site_id=credential.site_id,
                boot_id=body.boot_id,
                seq=body.seq,
                state_rev=body.state_rev,
                received_at=received_at,
                payload_json=serialized,
            )
            db.add(current)
        else:
            current.site_id = credential.site_id
            current.boot_id = body.boot_id
            current.seq = body.seq
            current.state_rev = body.state_rev
            current.received_at = received_at
            current.payload_json = serialized
        db.commit()
        mqtt_bridge = app.state.mqtt_bridge
        if mqtt_bridge is not None:
            mqtt_bridge.subscribe_hub(credential.site_id, credential.hub_id)
        return {"accepted": True, "received_at": received_at}

    @app.post("/api/v1/device/events")
    def ingest_event(
        body: EventRequest,
        credential: DeviceCredential = Depends(device_credential),
        db: Session = Depends(get_db),
    ):
        event_id = str(body.event_id)
        existing = db.get(Event, event_id)
        if existing is not None:
            if existing.hub_id != credential.hub_id:
                raise HTTPException(status_code=409, detail="event ID already belongs to another hub")
            return {"accepted": True, "duplicate": True}
        db.add(
            Event(
                event_id=event_id,
                site_id=credential.site_id,
                hub_id=credential.hub_id,
                source_id=credential.source_id,
                event_type=body.event_type,
                severity=body.severity,
                received_at=time.time(),
                payload_json=json.dumps(body.payload, separators=(",", ":"), allow_nan=False),
            )
        )
        try:
            db.commit()
        except IntegrityError:
            db.rollback()
            return {"accepted": True, "duplicate": True}
        return {"accepted": True, "duplicate": False}

    @app.post("/api/v1/device/evidence/{event_id}")
    async def upload_evidence(
        event_id: UUID,
        request: Request,
        credential: DeviceCredential = Depends(device_credential),
        db: Session = Depends(get_db),
    ):
        if request.headers.get("content-type", "").split(";", 1)[0].strip().lower() != "image/jpeg":
            raise HTTPException(status_code=415, detail="image/jpeg required")
        chunks: list[bytes] = []
        total = 0
        async for chunk in request.stream():
            total += len(chunk)
            if total > config.evidence_max_bytes:
                raise HTTPException(status_code=413, detail="evidence exceeds size limit")
            chunks.append(chunk)
        image_bytes = b"".join(chunks)
        if len(image_bytes) < 4 or not image_bytes.startswith(b"\xff\xd8") or not image_bytes.endswith(b"\xff\xd9"):
            raise HTTPException(status_code=400, detail="invalid JPEG envelope")
        event = db.get(Event, str(event_id))
        if event is None or event.hub_id != credential.hub_id:
            raise HTTPException(status_code=404, detail="event not found")
        digest = hashlib.sha256(image_bytes).hexdigest()
        existing = db.scalar(
            select(Evidence).where(
                Evidence.event_id == str(event_id),
                Evidence.source_id == credential.source_id,
            )
        )
        if existing is not None:
            if existing.sha256 != digest:
                raise HTTPException(status_code=409, detail="event evidence hash conflict")
            return {"accepted": True, "duplicate": True, "sha256": digest}

        site_dir = hashlib.sha256(credential.site_id.encode()).hexdigest()[:24]
        target_dir = config.evidence_dir / site_dir
        target_dir.mkdir(parents=True, exist_ok=True)
        path = target_dir / f"{event_id}-{hashlib.sha256(credential.source_id.encode()).hexdigest()[:12]}.jpg"
        temporary = path.with_suffix(".tmp")
        temporary.write_bytes(image_bytes)
        temporary.replace(path)
        db.add(
            Evidence(
                event_id=str(event_id),
                source_id=credential.source_id,
                path=str(path),
                sha256=digest,
                size_bytes=len(image_bytes),
                received_at=time.time(),
            )
        )
        db.commit()
        return {"accepted": True, "duplicate": False, "sha256": digest}

    @app.get("/api/v1/hubs/{hub_id}/state")
    def get_state(hub_id: str, user_and_session=Depends(authenticated_user),
                  db: Session = Depends(get_db)):
        state = db.get(LatestState, hub_id)
        if state is None:
            raise HTTPException(status_code=404, detail="state not found")
        age = max(0.0, time.time() - state.received_at)
        return {
            "hub_id": state.hub_id,
            "boot_id": state.boot_id,
            "seq": state.seq,
            "state_rev": state.state_rev,
            "received_at": state.received_at,
            "age_seconds": age,
            "fresh": age <= config.max_state_age_seconds,
            "payload": json.loads(state.payload_json),
        }

    @app.get("/api/v1/hubs/{hub_id}/events")
    def get_events(hub_id: str, limit: int = 50,
                   user_and_session=Depends(authenticated_user), db: Session = Depends(get_db)):
        if limit < 1 or limit > 200:
            raise HTTPException(status_code=400, detail="limit must be between 1 and 200")
        rows = db.scalars(
            select(Event).where(Event.hub_id == hub_id)
            .order_by(Event.received_at.desc()).limit(limit)
        ).all()
        return [
            {
                "event_id": row.event_id,
                "event_type": row.event_type,
                "severity": row.severity,
                "received_at": row.received_at,
                "payload": json.loads(row.payload_json),
            }
            for row in rows
        ]

    @app.get("/api/v1/events/{event_id}/image")
    def get_event_image(event_id: UUID, user_and_session=Depends(authenticated_user),
                        db: Session = Depends(get_db)):
        row = db.scalar(select(Evidence).where(Evidence.event_id == str(event_id)))
        if row is None or not Path(row.path).is_file():
            raise HTTPException(status_code=404, detail="evidence not found")
        return FileResponse(row.path, media_type="image/jpeg", filename=f"{event_id}.jpg")

    @app.post("/api/v1/hubs/{hub_id}/commands", status_code=202)
    async def submit_command(
        hub_id: str,
        body: CommandRequest,
        user_and_session=Depends(require_csrf),
        db: Session = Depends(get_db),
    ):
        user, _ = user_and_session
        if user.role not in {"operator", "admin"}:
            raise HTTPException(status_code=403, detail="operator role required")
        state = db.get(LatestState, hub_id)
        now = time.time()
        if state is None or now - state.received_at > config.max_state_age_seconds:
            raise HTTPException(status_code=409, detail="hub state is offline or stale")
        if state.state_rev != body.expected_state_rev:
            raise HTTPException(status_code=409, detail="state revision changed")
        existing = db.get(Command, str(body.cmd_id))
        if existing is not None:
            return {"cmd_id": str(body.cmd_id), "result": existing.result, "duplicate": True}
        if app.state.command_publisher is None:
            raise HTTPException(status_code=503, detail="command transport unavailable")
        command = Command(
            cmd_id=str(body.cmd_id),
            site_id=state.site_id,
            hub_id=hub_id,
            user_id=user.id,
            op=body.op,
            target=body.target,
            value=body.value,
            expected_state_rev=body.expected_state_rev,
            expires_at=now + 5.0,
            result="pending",
            created_at=now,
        )
        db.add(command)
        try:
            db.flush()
        except IntegrityError:
            db.rollback()
            duplicate = db.get(Command, str(body.cmd_id))
            if duplicate is not None:
                return {"cmd_id": str(body.cmd_id), "result": duplicate.result, "duplicate": True}
            raise HTTPException(status_code=409, detail="command conflict")
        payload = {
            "cmd_id": str(body.cmd_id), "op": body.op, "target": body.target,
            "value": body.value, "expected_state_rev": body.expected_state_rev,
            "expires_at": command.expires_at,
        }
        try:
            published = app.state.command_publisher(hub_id, payload)
            if asyncio.isfuture(published) or asyncio.iscoroutine(published):
                published = await published
        except Exception:
            published = False
        if not published:
            command.result = "failed"
            command.finished_at = time.time()
            append_audit(db, user.username, "command_submit", f"{hub_id}/{body.cmd_id}", "failed")
            db.commit()
            raise HTTPException(status_code=503, detail="command publish failed")
        append_audit(db, user.username, "command_submit", f"{hub_id}/{body.cmd_id}", "pending")
        db.commit()
        return {"cmd_id": str(body.cmd_id), "result": "pending", "duplicate": False}

    @app.get("/api/v1/commands/{cmd_id}")
    def get_command(cmd_id: UUID, user_and_session=Depends(authenticated_user),
                    db: Session = Depends(get_db)):
        command = db.get(Command, str(cmd_id))
        if command is None:
            raise HTTPException(status_code=404, detail="command not found")
        return {
            "cmd_id": command.cmd_id,
            "hub_id": command.hub_id,
            "op": command.op,
            "result": command.result,
            "reason": command.result_reason,
            "state_rev": command.result_state_rev,
            "expires_at": command.expires_at,
            "finished_at": command.finished_at,
        }

    @app.post("/api/v1/ai/rule-draft")
    def draft_rule(body: RuleDraftRequest,
                   user_and_session=Depends(require_csrf), db: Session = Depends(get_db)):
        user, _ = user_and_session
        if user.role not in {"operator", "admin"}:
            raise HTTPException(status_code=403, detail="operator role required")
        event_ids = [str(item) for item in body.evidence_event_ids]
        if event_ids:
            found = set(db.scalars(select(Event.event_id).where(Event.event_id.in_(event_ids))).all())
            if found != set(event_ids):
                raise HTTPException(status_code=400, detail="unknown evidence event ID")
        return {
            "status": "draft_requires_approval",
            "evidence_ids": event_ids,
            "uncertainty": "Rule fields were range-checked; suitability requires human review.",
            "rule_draft": {
                "metric": body.metric,
                "comparator": body.comparator,
                "threshold": body.threshold,
                "duration_ms": body.duration_ms,
                "action": body.action,
                "enabled": False,
            },
        }

    @app.websocket("/api/v1/ws/hubs/{hub_id}")
    async def hub_updates(websocket: WebSocket, hub_id: str):
        origin = websocket.headers.get("origin", "")
        if origin != config.web_origin:
            await websocket.close(code=1008)
            return
        raw_token = websocket.cookies.get("ssg_session", "")
        if not raw_token:
            await websocket.close(code=1008)
            return
        with session_factory() as db:
            auth_session = db.get(UserSession, hash_secret(raw_token))
            user = db.get(User, auth_session.user_id) if auth_session else None
            if auth_session is None or auth_session.expires_at <= time.time() or user is None or not user.active:
                await websocket.close(code=1008)
                return
            state = db.get(LatestState, hub_id)
            initial = None if state is None else {
                "type": "state",
                "hub_id": hub_id,
                "revision": state.state_rev,
                "payload": json.loads(state.payload_json),
                "received_at": state.received_at,
            }
        await websocket.accept()
        if initial is not None:
            await websocket.send_json(initial)
        try:
            while True:
                await asyncio.wait_for(websocket.receive_text(), timeout=30.0)
                await websocket.send_json({"type": "error", "detail": "read-only stream"})
        except asyncio.TimeoutError:
            await websocket.close(code=1001)
        except Exception:
            return

    return app


app = create_app()
