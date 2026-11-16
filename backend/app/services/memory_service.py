import json
from ..db import connect


def context_data():
    with connect() as db:
        profile = dict(db.execute('SELECT * FROM profiles WHERE id=1').fetchone())
        relationship = dict(db.execute('SELECT * FROM relationships WHERE id=1').fetchone())
        memories = [dict(row) for row in db.execute('SELECT memory_type,content,created_at FROM memories ORDER BY importance DESC,id DESC LIMIT 8')]
        games = [dict(row) for row in db.execute('SELECT game_id,result,duration_ms,actions_json,completed_at FROM game_sessions ORDER BY rowid DESC LIMIT 3')]
        interactions = [dict(row) for row in db.execute('SELECT event_type,received_at FROM events ORDER BY rowid DESC LIMIT 5')]
        history = [dict(row) for row in db.execute('SELECT role,content FROM conversations ORDER BY id DESC LIMIT 8')][::-1]
    return dict(profile=profile, relationship=relationship, memories=memories, recent_games=games,
                recent_interactions=interactions, history=history)


def record_memory(db, event_id, kind, content, importance=3, metadata=None):
    db.execute('INSERT OR IGNORE INTO memories(event_id,memory_type,content,importance,metadata_json,created_at) VALUES(?,?,?,?,?,datetime(\'now\'))',
               (event_id, kind, content, importance, json.dumps(metadata or {}, ensure_ascii=False)))
