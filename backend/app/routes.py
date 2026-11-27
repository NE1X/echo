import json
import re
import threading
import uuid
from flask import Blueprint, current_app, jsonify, request
from .db import connect
from .services.ai_service import generate
from .services.memory_service import record_memory
from .services.event_service import receive, supplement, event_response

api = Blueprint('api', __name__, url_prefix='/api')
chat_lock = threading.Lock()


def body():
    value = request.get_json(silent=True)
    if not isinstance(value, dict):
        raise ValueError('请求必须是 JSON 对象')
    return value


def identifier(value):
    if not isinstance(value, str) or not re.fullmatch(r'[A-Za-z0-9_-]{8,100}', value):
        raise ValueError('事件或请求 ID 不合法')
    return value


def string(value, maximum):
    if not isinstance(value, str) or not value.strip() or len(value) > maximum:
        raise ValueError(f'请输入 1–{maximum} 个字符')
    return value.strip()


@api.post('/chat')
def chat():
    data = body()
    message = string(data.get('message'), 1000)
    request_id = identifier(data.get('request_id') or str(uuid.uuid4()))
    with chat_lock:
        with connect() as db:
            previous = db.execute("SELECT * FROM conversations WHERE request_id=? AND role='assistant'", (request_id,)).fetchone()
            user = db.execute("SELECT content FROM conversations WHERE request_id=? AND role='user'", (request_id,)).fetchone()
            if user and user['content'] != message:
                return jsonify(error='请求 ID 已用于其他消息'), 409
            if previous and previous['source'] == 'ark':
                return jsonify(success=True, request_id=request_id, reply=previous['content'], emotion=previous['emotion'], source='ark', retryable=False)
        result = generate(message, 'chat:' + request_id)
        with connect() as db:
            db.execute("INSERT OR IGNORE INTO conversations(request_id,role,content,created_at) VALUES(?,'user',?,datetime('now'))", (request_id, message))
            db.execute("INSERT INTO conversations(request_id,role,content,emotion,source,created_at) VALUES(?,'assistant',?,?,?,datetime('now')) ON CONFLICT(request_id,role) DO UPDATE SET content=excluded.content,emotion=excluded.emotion,source=excluded.source",
                       (request_id, result['reply'], result['emotion'], result['source']))
            db.execute("UPDATE profiles SET last_seen=datetime('now') WHERE id=1")
        return jsonify(success=True, request_id=request_id, **result)


@api.get('/conversations')
def conversations():
    with connect() as db:
        rows = [dict(row) for row in db.execute('SELECT * FROM conversations ORDER BY id DESC LIMIT 40')][::-1]
    return jsonify(items=rows)


@api.get('/state')
def state():
    return jsonify(current_state())


def current_state():
    with connect() as db:
        profile = dict(db.execute('SELECT pet_name,created_at,last_seen FROM profiles WHERE id=1').fetchone())
        relationship = dict(db.execute('SELECT affection_points,relationship_level,updated_at FROM relationships WHERE id=1').fetchone())
        games = [dict(row) for row in db.execute('SELECT * FROM game_sessions ORDER BY rowid DESC LIMIT 20')]
        unlocks = [dict(row) for row in db.execute('SELECT * FROM game_unlocks ORDER BY game_id DESC')]
        usage = dict(db.execute('SELECT count(*) AS requests,coalesce(sum(prompt_tokens),0) AS prompt_tokens,coalesce(sum(completion_tokens),0) AS completion_tokens,coalesce(sum(total_tokens),0) AS total_tokens,coalesce(sum(success),0) AS successful_requests FROM ai_usage').fetchone())
        latest = db.execute('SELECT event_type,received_at FROM events ORDER BY rowid DESC LIMIT 1').fetchone()
        last_chat = db.execute("SELECT 'chat' AS event_type,created_at AS received_at FROM conversations WHERE role='user' ORDER BY id DESC LIMIT 1").fetchone()
        if last_chat and (not latest or last_chat['received_at'] > latest['received_at']):
            latest = last_chat
        pending_replies = [dict(row) for row in db.execute("SELECT event_id,ai_status,ai_attempts FROM events WHERE ai_status!='ready' ORDER BY rowid DESC LIMIT 10")]
    points = relationship['affection_points']
    next_at = next((n for n in (20, 50, 100) if n > points), None)
    return dict(profile=profile, **relationship, pending_replies=pending_replies, next_level_at=next_at,
                points_to_next=max(0, next_at - points) if next_at else 0,
                games=games, unlocks=unlocks, usage=usage, latest_interaction=dict(latest) if latest else None,
                ai_configured=bool(current_app.config['ARK_API_KEY']), model=current_app.config['ARK_MODEL'], version='0.4.0')


@api.patch('/profile')
def profile():
    name = string(body().get('pet_name'), 24)
    with connect() as db:
        db.execute("UPDATE profiles SET pet_name=?,last_seen=datetime('now') WHERE id=1", (name,))
    return jsonify(success=True, pet_name=name)


@api.get('/memories')
def memories():
    with connect() as db:
        items = [dict(row) for row in db.execute('SELECT * FROM memories ORDER BY id DESC LIMIT 100')]
    return jsonify(items=items)


@api.post('/memories')
def save_memory():
    content = string(body().get('content'), 500)
    event_id = 'manual-' + str(uuid.uuid4())
    with connect() as db:
        record_memory(db, event_id, 'user', content, 4)
    return jsonify(success=True, event_id=event_id), 201


@api.delete('/memories/<int:memory_id>')
def delete_memory(memory_id):
    with connect() as db:
        row = db.execute('SELECT memory_type FROM memories WHERE id=?', (memory_id,)).fetchone()
        if not row:
            return jsonify(error='记忆不存在'), 404
        if row['memory_type'] != 'user':
            return jsonify(error='自动记录的经历不能修改或删除'), 403
        db.execute('DELETE FROM memories WHERE id=?', (memory_id,))
    return jsonify(success=True)


@api.post('/events')
def events():
    data = validate_event(body())
    result, code = receive(data)
    return jsonify(result), code


def validate_event(data):
    event_id = identifier(data.get('event_id'))
    kind = data.get('event_type')
    allowed = {'event_id', 'event_type'}
    if kind == 'game_completed':
        allowed |= {'game_id', 'result', 'duration_ms', 'actions'}
        if data.get('game_id') != 'LIGHTBOUND' or data.get('result') not in ('WIN', 'ABANDON'):
            raise ValueError('游戏或结果不合法')
        duration, actions = data.get('duration_ms'), data.get('actions')
        if type(duration) is not int or not 0 <= duration <= 86400000 or not isinstance(actions, dict):
            raise ValueError('游戏数据不合法')
        if set(actions) != {'shadow_gate_used', 'movement_count'} or type(actions.get('shadow_gate_used')) is not bool or type(actions.get('movement_count')) is not int or not 0 <= actions['movement_count'] <= 100000:
            raise ValueError('动作数据不合法')
        if data['result'] == 'WIN' and (duration < 20000 or actions['movement_count'] < 62 or not actions['shadow_gate_used']):
            raise ValueError('本关通关数据不完整')
    elif kind != 'companion_interaction':
        raise ValueError('事件类型不合法')
    if set(data) != allowed:
        raise ValueError('事件字段不合法；分数由服务器计算')
    return data


@api.post('/events/<event_id>/response')
def retry_response(event_id):
    identifier(event_id)
    if not event_response(event_id):
        return jsonify(error='事件不存在'), 404
    supplement(event_id)
    return jsonify(event_response(event_id))
