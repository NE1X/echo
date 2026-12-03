import os
from flask import Flask, jsonify


def create_app(overrides=None):
    app = Flask(__name__)
    app.config.update(
        DATABASE_PATH=os.getenv('DATABASE_PATH', '/data/echo.sqlite'),
        SECRET_KEY=os.getenv('FLASK_SECRET_KEY', ''),
        APP_PASSWORD=os.getenv('APP_PASSWORD', ''),
        APP_ENV=os.getenv('APP_ENV', 'development'),
        SESSION_COOKIE_HTTPONLY=True, SESSION_COOKIE_SAMESITE='Strict',
        SESSION_COOKIE_SECURE=os.getenv('APP_ENV') == 'production',
        MAX_CONTENT_LENGTH=16384,
        DEVICE_TRUSTED_PROXY_IPS=os.getenv('DEVICE_TRUSTED_PROXY_IPS',''),
        ARK_API_KEY=os.getenv('ARK_API_KEY', ''),
        ARK_BASE_URL=os.getenv('ARK_BASE_URL', 'https://ark.cn-beijing.volces.com/api/v3'),
        ARK_MODEL=os.getenv('ARK_MODEL', 'doubao-seed-2-0-mini-260428'),
        ARK_TIMEOUT_SECONDS=float(os.getenv('ARK_TIMEOUT_SECONDS', '30')),
        ARK_MAX_TOKENS=int(os.getenv('ARK_MAX_TOKENS', '300')),
    )
    if overrides:
        app.config.update(overrides)
    app.config['SESSION_COOKIE_SECURE'] = app.config['APP_ENV'] == 'production'
    if app.config['APP_ENV'] == 'production' and (len(app.config['SECRET_KEY']) < 32 or len(app.config['APP_PASSWORD']) < 12):
        raise RuntimeError('Production requires FLASK_SECRET_KEY (32+ chars) and APP_PASSWORD (12+ chars).')
    from .db import init_db
    init_db(app)
    from .auth import install_auth
    from .routes import api
    install_auth(app)
    app.register_blueprint(api)
    from .devices import devices
    app.register_blueprint(devices)

    @app.errorhandler(ValueError)
    def bad_input(error):
        return jsonify(error=str(error)), 400

    @app.errorhandler(413)
    def too_large(error):
        return jsonify(error='请求内容过长'), 413

    @app.get('/api/health')
    def health():
        from .db import connect
        with connect() as db:
            db.execute('SELECT 1').fetchone()
        return jsonify(status='ok', version='0.4.0')

    return app
