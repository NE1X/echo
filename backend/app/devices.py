"""Device-only bearer protocol. Owner endpoints retain session and CSRF checks."""

import hashlib
import hmac
import json
import re
import secrets
import time
from datetime import datetime, timezone
from flask import Blueprint, current_app, g, jsonify, request
from .auth import limited
from .db import connect
from .services.affection_service import award
from .services.event_service import reward_day
from .services.memory_service import record_memory

devices = Blueprint("devices", __name__, url_prefix="/api")
LEVELS = [
    dict(id=i + 1, name=n, cores=c, par=p)
    for i, (n, c, p) in enumerate(
        [
            ("FIRST DRIFT", 1, 6),
            ("CORNER CURRENT", 2, 7),
            ("ANCHOR POINT", 2, 9),
            ("ENERGY CIRCUIT", 2, 11),
            ("CORE RESTORATION", 3, 12),
        ]
    )
]
CATALOG = [
    dict(
        game_id="LIGHTBOUND",
        name="LIGHTBOUND",
        subtitle="光影迷宫",
        description="倾斜移动，遮光开启暗门。",
        cover="/games/lightbound.svg",
        level_count=1,
        platform="WEB / WIO",
    ),
    dict(
        game_id="GRAVITY_SHIFT",
        name="GRAVITY SHIFT",
        subtitle="重力偏移",
        description="探索五座重力实验室。倾斜、滑动，收集核心并恢复中央系统。",
        cover="/games/gravity-shift.svg",
        level_count=5,
        platform="WIO TERMINAL",
    ),
]


def migrate(db):
    if db.execute("PRAGMA user_version").fetchone()[0] >= 3:
        return
    db.executescript(
        """
    CREATE TABLE device_pair_codes(code_hash TEXT PRIMARY KEY, expires REAL NOT NULL, used INTEGER NOT NULL DEFAULT 0);
    CREATE TABLE devices(device_id TEXT PRIMARY KEY, name TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE,
      firmware_version TEXT NOT NULL, paired_at REAL NOT NULL, revoked_at REAL, last_seen REAL,
      last_sync REAL, pending_events INTEGER NOT NULL DEFAULT 0);
    CREATE TABLE device_scores(event_id TEXT PRIMARY KEY REFERENCES events(event_id), device_id TEXT NOT NULL REFERENCES devices(device_id),
      campaign_id TEXT NOT NULL, game_id TEXT NOT NULL, level_id INTEGER NOT NULL, status TEXT NOT NULL,
      instructions INTEGER NOT NULL, moved_cells INTEGER NOT NULL, cores INTEGER NOT NULL,
      hazards INTEGER NOT NULL, duration_ms INTEGER NOT NULL, rating INTEGER NOT NULL,
      completed_at TEXT NOT NULL, firmware_version TEXT NOT NULL, received_at REAL NOT NULL, time_source TEXT NOT NULL);
    CREATE TABLE device_campaigns(device_id TEXT NOT NULL REFERENCES devices(device_id),campaign_id TEXT NOT NULL,
      event_id TEXT NOT NULL UNIQUE REFERENCES events(event_id), PRIMARY KEY(device_id,campaign_id));
    CREATE INDEX device_scores_recent ON device_scores(received_at DESC);
    PRAGMA user_version=3;
    """
    )


def digest(value):
    return hashlib.sha256(value.encode()).hexdigest()


def data():
    value = request.get_json(silent=True)
    if not isinstance(value, dict):
        raise ValueError("需要 JSON 对象")
    return value


def text(value, maximum=100):
    if (
        not isinstance(value, str)
        or not 1 <= len(value) <= maximum
        or any(ord(c) < 32 for c in value)
    ):
        raise ValueError("无效文本字段")
    return value


def ident(value):
    if not isinstance(value, str) or not re.fullmatch(r"[A-Za-z0-9_-]{8,100}", value):
        raise ValueError("无效 ID")
    return value


def integer(value, lo, hi):
    if type(value) is not int or not lo <= value <= hi:
        raise ValueError("无效数值字段")
    return value


def protect_device():
    trusted = {
        ip.strip()
        for ip in current_app.config.get("DEVICE_TRUSTED_PROXY_IPS", "").split(",")
        if ip.strip()
    }
    secure = request.is_secure or (
        request.remote_addr in trusted
        and request.headers.get("X-Forwarded-Proto") == "https"
    )
    if not secure and not current_app.config.get("TESTING"):
        return jsonify(error="设备接口必须使用 HTTPS；反向代理需正确配置可信来源"), 426
    if limited(("device-ip", request.remote_addr), 120):
        return jsonify(error="设备请求过多"), 429
    if request.path == "/api/device/pair":
        return
    token = request.headers.get("Authorization", "").removeprefix("Bearer ")
    if not 32 <= len(token) <= 128:
        return jsonify(error="设备认证失败"), 401
    with connect() as db:
        row = db.execute(
            "SELECT * FROM devices WHERE token_hash=? AND revoked_at IS NULL",
            (digest(token),),
        ).fetchone()
    if not row:
        return jsonify(error="设备认证失败或授权已撤销"), 401
    g.device = dict(row)
    if limited(("device", row["device_id"]), 60):
        return jsonify(error="设备请求过多"), 429


@devices.post("/devices/pairing-code")
def pairing_code():
    code = secrets.token_hex(6).upper()
    with connect() as db:
        db.execute(
            "DELETE FROM device_pair_codes WHERE expires<? OR used=1", (time.time(),)
        )
        db.execute(
            "INSERT INTO device_pair_codes(code_hash,expires) VALUES(?,?)",
            (digest(code), time.time() + 300),
        )
    return jsonify(code=code, expires_in=300)


@devices.post("/device/pair")
def pair():
    if limited(("pair", request.remote_addr), 8, 300):
        return jsonify(error="配对尝试过多"), 429
    d = data()
    code = text(d.get("code"), 12).upper()
    device_id = ident(d.get("device_id"))
    name = text(d.get("name", "Wio Terminal"), 60)
    fw = text(d.get("firmware_version"), 32)
    token = secrets.token_urlsafe(32)
    with connect() as db:
        db.execute("BEGIN IMMEDIATE")
        # One-use code consumption and token creation are a single transaction.
        row = db.execute(
            "SELECT * FROM device_pair_codes WHERE code_hash=?", (digest(code),)
        ).fetchone()
        if not row or row["used"] or row["expires"] < time.time():
            return jsonify(error="配对码无效或已过期"), 400
        db.execute(
            "UPDATE device_pair_codes SET used=1 WHERE code_hash=?", (digest(code),)
        )
        db.execute(
            """INSERT INTO devices(device_id,name,token_hash,firmware_version,paired_at) VALUES(?,?,?,?,?)
          ON CONFLICT(device_id) DO UPDATE SET name=excluded.name,token_hash=excluded.token_hash,
          firmware_version=excluded.firmware_version,paired_at=excluded.paired_at,revoked_at=NULL,last_seen=NULL""",
            (device_id, name, digest(token), fw, time.time()),
        )
    return jsonify(device_id=device_id, token=token)


@devices.get("/devices")
def device_list():
    with connect() as db:
        rows = [
            dict(r)
            for r in db.execute(
                "SELECT device_id,name,firmware_version,paired_at,revoked_at,last_seen,last_sync,pending_events FROM devices ORDER BY paired_at DESC"
            )
        ]
    for r in rows:
        r["online"] = bool(
            not r["revoked_at"] and r["last_seen"] and time.time() - r["last_seen"] < 90
        )
    return jsonify(devices=rows, heartbeat_window_seconds=90)


@devices.post("/devices/<device_id>/revoke")
def revoke(device_id):
    with connect() as db:
        db.execute(
            "UPDATE devices SET revoked_at=? WHERE device_id=?",
            (time.time(), device_id),
        )
    return jsonify(success=True)


@devices.post("/device/heartbeat")
def heartbeat():
    d = data()
    pending = integer(d.get("pending_events"), 0, 100000)
    fw = text(d.get("firmware_version"), 32)
    with connect() as db:
        db.execute(
            "UPDATE devices SET last_seen=?,pending_events=?,firmware_version=? WHERE device_id=?",
            (time.time(), pending, fw, g.device["device_id"]),
        )
        affection = db.execute(
            "SELECT affection_points,relationship_level FROM relationships WHERE id=1"
        ).fetchone()
    return jsonify(
        success=True, server_time=int(time.time()), affection=dict(affection)
    )


def validate_score(d):
    allowed = {
        "event_id",
        "campaign_id",
        "game_id",
        "level_id",
        "status",
        "instructions",
        "moved_cells",
        "cores",
        "hazards",
        "duration_ms",
        "rating",
        "completed_at",
        "firmware_version",
    }
    if set(d) != allowed:
        raise ValueError("成绩字段缺失或存在未知字段")
    ident(d["event_id"])
    ident(d["campaign_id"])
    if d["game_id"] != "GRAVITY_SHIFT" or d["status"] != "COMPLETE":
        raise ValueError("不支持的游戏或成绩状态")
    n = integer(d["level_id"], 1, 5)
    l = LEVELS[n - 1]
    integer(d["instructions"], l["par"], 1000000)
    integer(d["moved_cells"], 1, 10000000)
    integer(d["cores"], 0, 3)
    if d["cores"] != l["cores"]:
        raise ValueError("核心数不符合关卡")
    integer(d["hazards"], 0, 1000000)
    integer(d["duration_ms"], 1, 604800000)
    if d["hazards"] > d["moved_cells"]:
        raise ValueError("成绩计数不一致")
    rating = (
        3
        if d["instructions"] <= l["par"]
        else 2 if d["instructions"] <= 2 * l["par"] else 1
    )
    if type(d["rating"]) is not int or d["rating"] != rating:
        raise ValueError("评级与指令数不符")
    text(d["firmware_version"], 32)
    # Devices may have no RTC: null honestly means no device timestamp.
    if d["completed_at"] is not None:
        try:
            when = datetime.fromisoformat(
                text(d["completed_at"], 40).replace("Z", "+00:00")
            )
            if when.tzinfo is None or when.timestamp() > time.time() + 300:
                raise ValueError()
            d["completed_at"] = when.astimezone(timezone.utc).isoformat()
        except (ValueError, TypeError):
            raise ValueError("无效完成时间")
    return d


@devices.post("/device/events")
def score_event():
    d = validate_score(data())
    device_id = g.device["device_id"]
    now = time.time()
    canonical = json.dumps(dict(device_id=device_id, **d), sort_keys=True)
    with connect() as db:
        db.execute("BEGIN IMMEDIATE")
        event_id = d["event_id"]
        row = db.execute(
            "SELECT payload_json,response_json FROM events WHERE event_id=?",
            (event_id,),
        ).fetchone()
        if row:
            if not hmac.compare_digest(row["payload_json"], canonical):
                return jsonify(error="事件 ID 内容冲突"), 409
            return jsonify(**json.loads(row["response_json"]), duplicate=True)
        day = reward_day()
        db.execute(
            "INSERT INTO events(event_id,event_type,payload_json,received_at,reward_day,ai_status) VALUES(?,?,?,datetime('now'),?,'ready')",
            (event_id, "gravity_level_completed", canonical, day),
        )
        completed = d["completed_at"] or datetime.now(timezone.utc).isoformat()
        db.execute(
            "INSERT INTO device_scores VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
            (
                event_id,
                device_id,
                d["campaign_id"],
                d["game_id"],
                d["level_id"],
                d["status"],
                d["instructions"],
                d["moved_cells"],
                d["cores"],
                d["hazards"],
                d["duration_ms"],
                d["rating"],
                completed,
                d["firmware_version"],
                now,
                "device" if d["completed_at"] else "received",
            ),
        )
        response = dict(
            success=True, event_id=event_id, affection_earned=0, campaign_complete=False
        )
        complete = (
            db.execute(
                "SELECT count(DISTINCT level_id) FROM device_scores WHERE device_id=? AND campaign_id=?",
                (device_id, d["campaign_id"]),
            ).fetchone()[0]
            == 5
        )
        settled = db.execute(
            "SELECT 1 FROM device_campaigns WHERE device_id=? AND campaign_id=?",
            (device_id, d["campaign_id"]),
        ).fetchone()
        if complete and not settled:
            scores = [
                dict(r)
                for r in db.execute(
                    "SELECT * FROM device_scores WHERE rowid IN (SELECT min(rowid) FROM device_scores WHERE device_id=? AND campaign_id=? GROUP BY level_id) ORDER BY level_id",
                    (device_id, d["campaign_id"]),
                )
            ]
            actions = {
                k: sum(s[k] for s in scores)
                for k in ("instructions", "moved_cells", "cores", "hazards")
            }
            actions["rating"] = min(s["rating"] for s in scores)
            duration = sum(s["duration_ms"] for s in scores)
            db.execute(
                "INSERT INTO game_sessions VALUES(?,?,'WIN',?,?,?,0)",
                (event_id, "GRAVITY_SHIFT", duration, json.dumps(actions), completed),
            )
            event = dict(
                event_id=event_id,
                event_type="game_completed",
                game_id="GRAVITY_SHIFT",
                result="WIN",
            )
            outcome = award(db, event, day)
            db.execute(
                "UPDATE game_sessions SET affection_earned=? WHERE session_id=?",
                (outcome["affection_earned"], event_id),
            )
            db.execute(
                "INSERT INTO device_campaigns VALUES(?,?,?)",
                (device_id, d["campaign_id"], event_id),
            )
            reply = f"我们完成了 GRAVITY SHIFT 的五个区域，收集 {actions['cores']} 个核心，用了 {actions['instructions']} 次重力指令和 {duration/1000:.1f} 秒，最终 {actions['rating']} 星。"
            record_memory(
                db,
                event_id,
                "game",
                reply,
                7,
                dict(
                    **actions,
                    duration_ms=duration,
                    completed_at=completed,
                    game_id="GRAVITY_SHIFT",
                ),
            )
            response.update(
                campaign_complete=True,
                reply=reply,
                emotion="HAPPY",
                source="preset",
                **outcome,
            )
        db.execute(
            "UPDATE events SET response_json=? WHERE event_id=?",
            (json.dumps(response, ensure_ascii=False), event_id),
        )
        db.execute("UPDATE devices SET last_sync=? WHERE device_id=?", (now, device_id))
    return jsonify(**response, duplicate=False)


@devices.get("/games/catalog")
def catalog():
    with connect() as db:
        unlocks = {
            r["game_id"]: bool(r["unlocked"])
            for r in db.execute("SELECT * FROM game_unlocks")
        }
        games = []
        for g0 in CATALOG:
            gid = g0["game_id"]
            g1 = dict(g0, unlocked=unlocks.get(gid, False))
            if gid == "GRAVITY_SHIFT":
                rows = [
                    dict(r)
                    for r in db.execute(
                        "SELECT level_id,max(rating) best_rating,count(*) completions,sum(duration_ms) duration_ms,max(completed_at) last_played FROM device_scores GROUP BY level_id"
                    )
                ]
                g1["levels"] = [
                    dict(
                        l,
                        **next(
                            (
                                {k: v for k, v in r.items() if k != "level_id"}
                                for r in rows
                                if r["level_id"] == l["id"]
                            ),
                            dict(
                                best_rating=0,
                                completions=0,
                                duration_ms=0,
                                last_played=None,
                            ),
                        ),
                    )
                    for l in LEVELS
                ]
                g1["completed_levels"] = len(rows)
                g1["total_duration_ms"] = sum(r["duration_ms"] for r in rows)
                campaigns = [
                    json.loads(r["actions_json"])
                    for r in db.execute(
                        "SELECT actions_json FROM game_sessions WHERE game_id='GRAVITY_SHIFT' AND result='WIN'"
                    )
                ]
                g1["best_rating"] = max((c["rating"] for c in campaigns), default=0)
                g1["last_played"] = max((r["last_played"] for r in rows), default=None)
                g1["completed"] = bool(campaigns)
            else:
                g1["completed"] = bool(
                    db.execute(
                        "SELECT 1 FROM game_sessions WHERE game_id=? AND result='WIN'",
                        (gid,),
                    ).fetchone()
                )
            games.append(g1)
        history = [
            dict(r)
            for r in db.execute(
                "SELECT * FROM device_scores ORDER BY received_at DESC LIMIT 40"
            )
        ]
        sessions = [
            dict(r)
            for r in db.execute(
                "SELECT * FROM game_sessions ORDER BY rowid DESC LIMIT 20"
            )
        ]
    return jsonify(games=games, history=history, sessions=sessions)


@devices.post("/device/lightbound")
def lightbound_event():
    from .routes import validate_event
    from .services.event_service import receive

    d = validate_event(data())
    if d["event_type"] != "game_completed" or d["game_id"] != "LIGHTBOUND":
        raise ValueError("此接口仅接收 LIGHTBOUND 成绩")
    outcome, status = receive(dict(d, device_id=g.device["device_id"]))
    if status == 200:
        with connect() as db:
            db.execute(
                "UPDATE devices SET last_sync=? WHERE device_id=?",
                (time.time(), g.device["device_id"]),
            )
    if status != 200:
        return jsonify(outcome), status
    return (
        jsonify(
            **{
                k: outcome[k]
                for k in ("success", "event_id", "affection_earned", "duplicate")
            }
        ),
        status,
    )
