import json
import time
from datetime import datetime, timezone, timedelta
from ..db import connect
from .affection_service import award
from .memory_service import record_memory
from .ai_service import generate


def reward_day():
    return datetime.now(timezone(timedelta(hours=8))).date().isoformat()


def fallback_for(event):
    if event['event_type'] == 'companion_interaction':
        return '你来陪我了。今天也想和你待一会儿。'
    moves = event['actions']['movement_count']
    if event['result'] == 'WIN':
        return f"我们用了 {event['duration_ms']/1000:.1f} 秒，走了 {moves} 步找到出口。你帮我穿过了暗门！"
    return f'刚才一起走了 {moves} 步，还没有找到出口。下次继续探索吧。' if moves else '刚才还没有出发。我会在这里等你。'


def receive(event):
    canonical = json.dumps(event, sort_keys=True, ensure_ascii=False)
    event_id = event['event_id']
    duplicate = False
    with connect() as db:
        db.execute('BEGIN IMMEDIATE')
        existing = db.execute('SELECT payload_json FROM events WHERE event_id=?', (event_id,)).fetchone()
        if existing:
            if existing['payload_json'] != canonical:
                return dict(error='事件 ID 已用于其他内容'), 409
            duplicate = True
        else:
            day = reward_day()
            db.execute("INSERT INTO events(event_id,event_type,payload_json,received_at,reward_day) VALUES(?,?,?,datetime('now'),?)", (event_id, event['event_type'], canonical, day))
            if event['event_type'] == 'game_completed':
                db.execute("INSERT INTO game_sessions VALUES(?,?,?,?,?,datetime('now'),0)", (event_id, event['game_id'], event['result'], event['duration_ms'], json.dumps(event['actions'])))
            outcome = award(db, event, day)
            if event['event_type'] == 'game_completed':
                db.execute('UPDATE game_sessions SET affection_earned=? WHERE session_id=?', (outcome['affection_earned'], event_id))
            record_memory(db, event_id, 'game' if event['event_type'] == 'game_completed' else 'interaction', fallback_for(event), 6 if event['event_type'] == 'game_completed' else 2, event)
            db.execute("UPDATE profiles SET last_seen=datetime('now') WHERE id=1")
            needs_ai = bool(outcome['level_changes']) or (event['event_type'] == 'game_completed' and event['result'] == 'WIN')
            response = dict(success=True, event_id=event_id, reply=fallback_for(event), emotion='HAPPY' if event.get('result') == 'WIN' or outcome['level_changes'] else 'CALM',
                            source='fallback' if needs_ai else 'preset', retryable=needs_ai, **outcome)
            db.execute('UPDATE events SET response_json=?,ai_status=? WHERE event_id=?', (json.dumps(response, ensure_ascii=False), 'pending' if needs_ai else 'ready', event_id))
    if not duplicate:
        supplement(event_id)
    result = event_response(event_id)
    return {**result, 'duplicate': duplicate}, 200


def event_response(event_id):
    with connect() as db:
        row = db.execute('SELECT * FROM events WHERE event_id=?', (event_id,)).fetchone()
    if not row:
        return None
    result = json.loads(row['response_json'])
    result['ai_status'] = row['ai_status']
    result['retryable'] = row['ai_status'] != 'ready' and row['ai_attempts'] < 3
    return result


def supplement(event_id):
    with connect() as db:
        db.execute('BEGIN IMMEDIATE')
        row = db.execute('SELECT * FROM events WHERE event_id=?', (event_id,)).fetchone()
        if not row or row['ai_status'] == 'ready' or row['ai_attempts'] >= 3:
            return
        if row['ai_status'] == 'generating' and row['ai_claimed_at'] > time.time() - 90:
            return
        db.execute("UPDATE events SET ai_status='generating',ai_attempts=ai_attempts+1,ai_claimed_at=? WHERE event_id=?", (time.time(), event_id))
        event = json.loads(row['payload_json'])
        stored = json.loads(row['response_json'])
    message = '请针对刚刚保存的真实经历，给我一句简短自然的回应。'
    if stored['level_changes']:
        message += '我们刚刚进入新的关系等级，也表达一下你的感受。'
    result = generate(message, 'event:' + event_id, fallback_for(event), extra=dict(event=event, outcome=stored))
    if result['source'] != 'ark':
        result['emotion'] = stored['emotion']
    with connect() as db:
        refund = int(result.get('reason') in ('not_configured', 'invalid_configuration'))
        db.execute('UPDATE events SET response_json=?,ai_status=?,ai_attempts=max(0,ai_attempts-?) WHERE event_id=?',
                   (json.dumps({**stored, **result}, ensure_ascii=False), 'ready' if result['source'] == 'ark' else 'fallback', refund, event_id))
