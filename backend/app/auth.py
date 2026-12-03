import hashlib
import hmac
import secrets
import threading
import time
from collections import defaultdict, deque
from datetime import timedelta
from urllib.parse import urlsplit
from flask import current_app, jsonify, request, session

_attempts = defaultdict(deque)
_lock = threading.Lock()


def limited(key, limit, window=60):
    now = time.monotonic()
    with _lock:
        bucket = _attempts[key]
        while bucket and now - bucket[0] > window:
            bucket.popleft()
        if len(bucket) >= limit:
            return True
        bucket.append(now)
        return False


def install_auth(app):
    app.config['PERMANENT_SESSION_LIFETIME'] = timedelta(days=7)

    @app.before_request
    def protect():
        if not request.path.startswith('/api/') or request.path == '/api/health':
            return
        if request.method not in ('GET', 'HEAD', 'OPTIONS'):
            origin = request.headers.get('Origin')
            if origin and urlsplit(origin).netloc != request.host:
                return jsonify(error='不允许跨站请求'), 403
        if request.path.startswith('/api/device/'):
            from .devices import protect_device
            return protect_device()
        if request.path in ('/api/auth', '/api/login'):
            return
        if not session.get('authenticated'):
            return jsonify(error='请先登录'), 401
        if request.method not in ('GET', 'HEAD', 'OPTIONS'):
            if not hmac.compare_digest(request.headers.get('X-CSRF-Token', ''), session.get('csrf', 'missing')):
                return jsonify(error='会话校验失败，请重新登录'), 403
        if request.path in ('/api/chat', '/api/events') and request.method == 'POST':
            if limited(('api', request.path), 40):
                return jsonify(error='稍等一会儿再试'), 429

    @app.get('/api/auth')
    def auth_state():
        return jsonify(authenticated=bool(session.get('authenticated')),
                       csrf=session.get('csrf') if session.get('authenticated') else None,
                       needs_setup=len(app.config['APP_PASSWORD']) < 12 or len(app.config['SECRET_KEY']) < 32)

    @app.post('/api/login')
    def login():
        if len(app.config['SECRET_KEY']) < 32 or len(app.config['APP_PASSWORD']) < 12:
            return jsonify(error='请在服务器 .env 配置 APP_PASSWORD 和 FLASK_SECRET_KEY'), 503
        if limited(('login', request.remote_addr), 8, 300):
            return jsonify(error='登录尝试过多，请五分钟后再试'), 429
        data = request.get_json(silent=True)
        if not isinstance(data, dict):
            return jsonify(error='请求必须是 JSON 对象'), 400
        password = data.get('password', '')
        if not isinstance(password, str) or not hmac.compare_digest(
                hashlib.sha256(password.encode()).digest(), hashlib.sha256(app.config['APP_PASSWORD'].encode()).digest()):
            return jsonify(error='密码不正确'), 401
        session.clear()
        session['authenticated'] = True
        session['csrf'] = secrets.token_urlsafe(32)
        session.permanent = True
        return jsonify(success=True, csrf=session['csrf'])

    @app.post('/api/logout')
    def logout():
        session.clear()
        return jsonify(success=True)
