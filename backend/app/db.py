import os
import sqlite3
from contextlib import contextmanager
from flask import current_app


@contextmanager
def connect():
    db = sqlite3.connect(current_app.config['DATABASE_PATH'], timeout=15)
    db.row_factory = sqlite3.Row
    db.execute('PRAGMA foreign_keys=ON')
    try:
        yield db
        db.commit()
    except Exception:
        db.rollback()
        raise
    finally:
        db.close()


def init_db(app):
    path = app.config['DATABASE_PATH']
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with app.app_context(), connect() as db:
        db.execute('PRAGMA journal_mode=WAL')
        version = db.execute('PRAGMA user_version').fetchone()[0]
        if version < 1:
            db.executescript('''
            CREATE TABLE profiles(id INTEGER PRIMARY KEY CHECK(id=1), pet_name TEXT NOT NULL,
              created_at TEXT NOT NULL, last_seen TEXT NOT NULL, personality_config TEXT NOT NULL);
            CREATE TABLE relationships(id INTEGER PRIMARY KEY CHECK(id=1), affection_points INTEGER NOT NULL DEFAULT 0,
              relationship_level TEXT NOT NULL DEFAULT '初识', updated_at TEXT NOT NULL);
            CREATE TABLE memories(id INTEGER PRIMARY KEY, event_id TEXT UNIQUE NOT NULL, memory_type TEXT NOT NULL,
              content TEXT NOT NULL, importance INTEGER NOT NULL, metadata_json TEXT NOT NULL DEFAULT '{}', created_at TEXT NOT NULL);
            CREATE TABLE conversations(id INTEGER PRIMARY KEY, request_id TEXT NOT NULL, role TEXT NOT NULL,
              content TEXT NOT NULL, emotion TEXT, source TEXT, created_at TEXT NOT NULL, UNIQUE(request_id,role));
            CREATE TABLE events(event_id TEXT PRIMARY KEY, event_type TEXT NOT NULL, payload_json TEXT NOT NULL,
              received_at TEXT NOT NULL, reward_day TEXT NOT NULL, response_json TEXT,
              ai_status TEXT NOT NULL DEFAULT 'pending', ai_attempts INTEGER NOT NULL DEFAULT 0);
            CREATE TABLE game_sessions(session_id TEXT PRIMARY KEY REFERENCES events(event_id), game_id TEXT NOT NULL,
              result TEXT NOT NULL, duration_ms INTEGER NOT NULL, actions_json TEXT NOT NULL,
              completed_at TEXT NOT NULL, affection_earned INTEGER NOT NULL DEFAULT 0);
            CREATE TABLE game_unlocks(game_id TEXT PRIMARY KEY, unlocked INTEGER NOT NULL, unlocked_at TEXT);
            CREATE TABLE affection_ledger(event_id TEXT PRIMARY KEY REFERENCES events(event_id),
              kind TEXT NOT NULL, points INTEGER NOT NULL, reward_day TEXT NOT NULL);
            CREATE TABLE ai_usage(id INTEGER PRIMARY KEY, purpose TEXT NOT NULL, prompt_tokens INTEGER NOT NULL,
              completion_tokens INTEGER NOT NULL, total_tokens INTEGER NOT NULL, success INTEGER NOT NULL, created_at TEXT NOT NULL);
            CREATE INDEX memory_recent ON memories(created_at DESC);
            CREATE INDEX conversation_recent ON conversations(id DESC);
            PRAGMA user_version=1;
            ''')
            db.execute("INSERT INTO profiles VALUES(1,'ECHO',datetime('now'),datetime('now'),?)",
                       ('好奇、温和、有一点调皮，表达自然，偶尔撒娇，不使用客服腔，不每句卖萌。',))
            db.execute("INSERT INTO relationships VALUES(1,0,'初识',datetime('now'))")
            db.executemany('INSERT INTO game_unlocks VALUES(?,?,?)', [('LIGHTBOUND', 1, 'initial'), ('GRAVITY_SHIFT', 0, None)])
        if version < 2:
            db.execute('ALTER TABLE events ADD COLUMN ai_claimed_at REAL NOT NULL DEFAULT 0')
            db.execute('PRAGMA user_version=2')

        from .devices import migrate
        migrate(db)
