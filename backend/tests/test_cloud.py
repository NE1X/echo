import json
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import tempfile
import threading
import unittest
import uuid
from unittest.mock import patch
import requests
from app import create_app
from app.auth import _attempts
from app.db import connect
from app.services.event_service import receive


class MockArk(BaseHTTPRequestHandler):
    """Protocol fixture only. This does not simulate model intelligence."""
    captured = []

    def do_POST(self):
        payload = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.captured.append(payload)
        data = json.dumps({'choices': [{'message': {'content': json.dumps({'reply': '模拟 API 响应，仅验证调用链，不代表真实模型回答。', 'emotion': 'INVALID'})}}],
                           'usage': {'prompt_tokens': 11, 'completion_tokens': 7, 'total_tokens': 18}}).encode()
        self.send_response(200); self.send_header('Content-Type', 'application/json'); self.end_headers(); self.wfile.write(data)

    def log_message(self, *_):
        pass


class CloudTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(('127.0.0.1', 0), MockArk)
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown(); cls.server.server_close()

    def setUp(self):
        _attempts.clear(); MockArk.captured.clear()
        self.temp = tempfile.TemporaryDirectory()
        self.config = {'TESTING': True, 'DATABASE_PATH': str(Path(self.temp.name) / 'test.sqlite'),
                       'SECRET_KEY': 'test-secret-' * 5, 'APP_PASSWORD': 'test-password-only', 'ARK_API_KEY': 'not-a-real-key',
                       'ARK_BASE_URL': f'http://127.0.0.1:{self.server.server_port}'}
        self.app = create_app(self.config); self.client = self.app.test_client()
        response = self.client.post('/api/login', json={'password': self.config['APP_PASSWORD']})
        self.headers = {'X-CSRF-Token': response.json['csrf']}

    def tearDown(self):
        self.temp.cleanup()

    def post(self, path, data):
        return self.client.post('/api' + path, json=data, headers=self.headers)

    def win(self):
        return {'event_id': str(uuid.uuid4()), 'event_type': 'game_completed', 'game_id': 'LIGHTBOUND', 'result': 'WIN',
                'duration_ms': 28500, 'actions': {'shadow_gate_used': True, 'movement_count': 62}}

    def test_auth_csrf_and_production_fail_closed(self):
        self.assertEqual(self.app.test_client().get('/api/state').status_code, 401)
        self.assertEqual(self.client.post('/api/chat', json={'message': '你好'}).status_code, 403)
        self.assertEqual(self.client.post('/api/login', json=[]).status_code, 400)
        self.assertEqual(self.client.post('/api/login', json={}, headers={'Origin': 'https://unrelated.invalid'}).status_code, 403)
        with self.assertRaises(RuntimeError):
            create_app({**self.config, 'APP_ENV': 'production', 'APP_PASSWORD': ''})
        app = create_app({**self.config, 'APP_ENV': 'production'})
        cookie = app.test_client().post('/api/login', json={'password': self.config['APP_PASSWORD']}, base_url='https://echo.test').headers['Set-Cookie']
        self.assertIn('HttpOnly', cookie); self.assertIn('Secure', cookie); self.assertIn('SameSite=Strict', cookie)

    def test_mock_http_transport_emotion_history_and_usage(self):
        data = {'request_id': str(uuid.uuid4()), 'message': '你好'}
        response = self.post('/chat', data)
        self.assertEqual(response.status_code, 200); self.assertEqual(response.json['emotion'], 'CALM')
        self.assertEqual(response.json['source'], 'ark')
        request = MockArk.captured[0]
        self.assertEqual(request['model'], 'doubao-seed-2-0-mini-260428')
        self.assertEqual(request['thinking'], {'type': 'disabled'})
        self.post('/chat', data)
        self.assertEqual(len(MockArk.captured), 1)
        self.assertEqual(len(self.client.get('/api/conversations').json['items']), 2)
        state = self.client.get('/api/state').json
        self.assertEqual(state['usage']['total_tokens'], 18)
        self.assertEqual(state['affection_points'], 0)

    def test_five_requested_questions_receive_real_database_context_only(self):
        self.post('/memories', {'content': '用户主动保存：我喜欢雨天。'})
        self.post('/events', self.win())
        for question in ['你叫什么名字？', '我们上次玩了什么？', '你还记得我是怎么帮你打开暗门的吗？', '你现在对我的好感度是多少？', '你想不想和我一起玩下一款游戏？']:
            response = self.post('/chat', {'message': question})
            self.assertEqual(response.status_code, 200)
            system = MockArk.captured[-1]['messages'][0]['content']
            context = json.loads(system.split('真实状态：')[1])
            self.assertEqual(context['profile']['pet_name'], 'ECHO')
            self.assertEqual(context['relationship']['affection_points'], 10)
            self.assertEqual(context['recent_games'][0]['game_id'], 'LIGHTBOUND')
            self.assertTrue(json.loads(context['recent_games'][0]['actions_json'])['shadow_gate_used'])
            self.assertTrue(any('雨天' in memory['content'] for memory in context['memories']))
        # Assertions verify payload facts, never the mock's semantic intelligence.

    def test_duplicate_conflict_and_client_cannot_award_points(self):
        event = self.win()
        self.assertEqual(self.post('/events', event).json['affection'], 10)
        self.assertTrue(self.post('/events', event).json['duplicate'])
        self.assertEqual(self.client.get('/api/state').json['affection_points'], 10)
        self.assertEqual(self.post('/events', {**event, 'duration_ms': 30000}).status_code, 409)
        self.assertEqual(self.post('/events', {**self.win(), 'affection': 999}).status_code, 400)
        self.assertEqual(self.post('/events', {**self.win(), 'duration_ms': 0}).status_code, 400)
        with self.app.app_context(), connect() as db:
            self.assertEqual(db.execute('SELECT count(*) FROM game_sessions').fetchone()[0], 1)

    def test_daily_caps_growth_unlock_and_unique_growth_memory(self):
        self.post('/events', self.win())
        for day in ('2026-11-16', '2026-11-17'):
            with patch('app.services.event_service.reward_day', return_value=day):
                for _ in range(2):
                    self.post('/events', self.win())
                for _ in range(4):
                    event = {'event_id': str(uuid.uuid4()), 'event_type': 'companion_interaction'}
                    self.post('/events', event)
        state = self.client.get('/api/state').json
        self.assertEqual(state['affection_points'], 20); self.assertEqual(state['relationship_level'], '熟悉')
        self.assertTrue(next(game for game in state['unlocks'] if game['game_id'] == 'GRAVITY_SHIFT')['unlocked'])
        self.post('/events', event)
        with self.app.app_context(), connect() as db:
            self.assertEqual(db.execute("SELECT count(*) FROM memories WHERE memory_type='growth'").fetchone()[0], 1)

    def test_concurrent_duplicate_transactions_award_once(self):
        event = self.win()
        def send():
            with self.app.app_context():
                return receive(event)
        with ThreadPoolExecutor(max_workers=2) as executor:
            results = list(executor.map(lambda _: send(), range(2)))
        self.assertTrue(all(code == 200 for _, code in results))
        self.assertEqual(self.client.get('/api/state').json['affection_points'], 10)

    def test_ai_failure_retains_event_and_retry_does_not_award_twice(self):
        event = self.win()
        with patch('app.services.ai_service.requests.post', side_effect=requests.Timeout):
            response = self.post('/events', event)
        self.assertEqual(response.json['source'], 'fallback')
        self.assertEqual(self.client.get('/api/state').json['affection_points'], 10)
        response = self.post('/events/' + event['event_id'] + '/response', {})
        self.assertEqual(response.json['source'], 'ark')
        self.assertEqual(self.client.get('/api/state').json['affection_points'], 10)

    def test_restart_migration_and_protected_memories(self):
        self.post('/memories', {'content': '保留这条手动记忆'})
        self.post('/events', self.win())
        items = self.client.get('/api/memories').json['items']
        game = next(item for item in items if item['memory_type'] == 'game')
        manual = next(item for item in items if item['memory_type'] == 'user')
        self.assertEqual(self.client.delete('/api/memories/' + str(game['id']), headers=self.headers).status_code, 403)
        self.assertEqual(self.client.delete('/api/memories/' + str(manual['id']), headers=self.headers).status_code, 200)
        restarted = create_app(self.config)
        with restarted.app_context(), connect() as db:
            self.assertEqual(db.execute('PRAGMA user_version').fetchone()[0], 3)
            self.assertEqual(db.execute('SELECT count(*) FROM game_sessions').fetchone()[0], 1)
            self.assertEqual(db.execute('SELECT affection_points FROM relationships').fetchone()[0], 10)


if __name__ == '__main__':
    unittest.main()
