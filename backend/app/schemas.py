from __future__ import annotations

from datetime import datetime
from typing import Any, Literal
from uuid import UUID

from pydantic import BaseModel, ConfigDict, Field, model_validator


class StrictModel(BaseModel):
    model_config = ConfigDict(extra="forbid")


class LoginRequest(StrictModel):
    username: str = Field(min_length=1, max_length=80)
    password: str = Field(min_length=1, max_length=256)


class TelemetryRequest(StrictModel):
    boot_id: int = Field(gt=0, le=0xFFFFFFFF)
    seq: int = Field(gt=0, le=0xFFFFFFFF)
    event_time_utc: datetime | None = None
    uptime_ms: int = Field(ge=0, le=0xFFFFFFFF)
    time_quality: Literal["synced", "estimated", "unknown"]
    quality: Literal["valid", "warmup", "stale", "error"]
    payload: dict[str, Any]


class StateRequest(StrictModel):
    boot_id: int = Field(gt=0, le=0xFFFFFFFF)
    seq: int = Field(gt=0, le=0xFFFFFFFF)
    state_rev: int = Field(ge=0, le=0xFFFFFFFF)
    payload: dict[str, Any]


class EventRequest(StrictModel):
    event_id: UUID
    boot_id: int = Field(gt=0, le=0xFFFFFFFF)
    seq: int = Field(gt=0, le=0xFFFFFFFF)
    event_type: str = Field(min_length=1, max_length=40)
    severity: Literal["normal", "warning", "alarm", "fault"]
    payload: dict[str, Any]


class CommandRequest(StrictModel):
    cmd_id: UUID
    op: Literal["SET_CHANNEL", "SET_MODE", "ACK_ALARM", "REQUEST_UNLOCK", "ALL_OFF"]
    target: int = Field(ge=0, le=2)
    value: int = Field(ge=0, le=255)
    expected_state_rev: int = Field(ge=0, le=0xFFFFFFFF)

    @model_validator(mode="after")
    def validate_operation_fields(self):
        if self.op == "SET_CHANNEL" and (self.target not in (1, 2) or self.value not in (0, 1)):
            raise ValueError("SET_CHANNEL requires target 1 or 2 and value 0 or 1")
        if self.op == "SET_MODE" and (self.target != 0 or self.value > 3):
            raise ValueError("SET_MODE requires global target and mode 0..3")
        if self.op == "ACK_ALARM" and (self.target != 0 or self.value != 0):
            raise ValueError("ACK_ALARM requires global target and zero value")
        if self.op == "REQUEST_UNLOCK" and (self.target not in (1, 2) or self.value != 1):
            raise ValueError("REQUEST_UNLOCK requires channel target and value 1")
        if self.op == "ALL_OFF" and (self.target != 0 or self.value != 0):
            raise ValueError("ALL_OFF requires global target and zero value")
        return self


class RuleDraftRequest(StrictModel):
    metric: Literal["temperature_centi_c", "humidity_centi_pct", "mq2_mv"]
    comparator: Literal["above", "below"]
    threshold: int = Field(ge=-5000, le=100000)
    duration_ms: int = Field(ge=100, le=86400000)
    action: Literal["notify", "request_fan_on"]
    evidence_event_ids: list[UUID] = Field(max_length=20)
