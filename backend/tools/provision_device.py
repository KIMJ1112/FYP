from __future__ import annotations

import argparse
import os
import secrets
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from sqlalchemy import create_engine, select
from sqlalchemy.orm import Session

from app.models import Base, DeviceCredential
from app.security import hash_secret


def main() -> int:
    parser = argparse.ArgumentParser(description="Create one local Guardian device credential")
    parser.add_argument("--site-id", required=True)
    parser.add_argument("--hub-id", required=True)
    parser.add_argument("--source-id", required=True)
    parser.add_argument(
        "--database-url",
        default=os.getenv("SSG_DATABASE_URL", "sqlite:///./data/guardian.db"),
    )
    args = parser.parse_args()
    if args.database_url.startswith("sqlite:///"):
        Path(args.database_url.removeprefix("sqlite:///" )).parent.mkdir(
            parents=True, exist_ok=True
        )
    engine = create_engine(args.database_url, future=True)
    Base.metadata.create_all(engine)
    token = secrets.token_urlsafe(32)
    with Session(engine) as db:
        duplicate = db.scalar(
            select(DeviceCredential).where(
                DeviceCredential.site_id == args.site_id,
                DeviceCredential.hub_id == args.hub_id,
                DeviceCredential.source_id == args.source_id,
            )
        )
        if duplicate is not None:
            parser.error("a credential already exists for this site/hub/source")
        db.add(DeviceCredential(
            site_id=args.site_id,
            hub_id=args.hub_id,
            source_id=args.source_id,
            token_hash=hash_secret(token),
            active=True,
        ))
        db.commit()
    print("Device token (shown once; store locally):")
    print(token)
    engine.dispose()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
