import copy
import tempfile
import time
import unittest
from pathlib import Path
from app import create_app
from app.auth import _attempts
from app.db import connect, init_db


class DeviceTests(unittest.TestCase):
    def setUp(self):
        _attempts.clear()
        self.temp = tempfile.TemporaryDirectory()
        self.app = create_app(
            dict(
                TESTING=True,
                DATABASE_PATH=str(Path(self.temp.name) / "test.db"),
                SECRET_KEY="s" * 40,
                APP_PASSWORD="password-for-test",
                ARK_API_KEY="",
            )
        )
        self.owner = self.app.test_client()
        r = self.owner.post("/api/login", json={"password": "password-for-test"})
        self.csrf = {"X-CSRF-Token": r.json["csrf"]}
        self.device = self.app.test_client()
        self.pair()

    def tearDown(self):
        self.temp.cleanup()

    def pair(self):
        code = self.owner.post("/api/devices/pairing-code", headers=self.csrf).json[
            "code"
        ]
        self.pair_data = dict(
            code=code, device_id="wio-test-0001", firmware_version="0.4.0"
        )
        r = self.device.post("/api/device/pair", json=self.pair_data)
        self.assertEqual(r.status_code, 200)
        self.token = {"Authorization": "Bearer " + r.json["token"]}

    def score(self, i, campaign="campaign-0001"):
        par = [6, 7, 9, 11, 12][i - 1]
        return dict(
            event_id=f"{campaign}-level-{i}",
            campaign_id=campaign,
            game_id="GRAVITY_SHIFT",
            level_id=i,
            status="COMPLETE",
            instructions=par,
            moved_cells=par * 8,
            cores=[1, 2, 2, 2, 3][i - 1],
            hazards=0,
            duration_ms=20000,
            rating=3,
            completed_at=None,
            firmware_version="0.4.0",
        )

    def send(self, d):
        return self.device.post("/api/device/events", json=d, headers=self.token)

    def campaign(self, c):
        result = None
        for i in range(1, 6):
            result = self.send(self.score(i, c))
            self.assertEqual(result.status_code, 200, result.json)
        return result.json

    def test_pair_expiry_revocation_csrf_and_tls(self):
        self.assertEqual(
            self.device.post("/api/device/pair", json=self.pair_data).status_code, 400
        )
        self.assertEqual(self.owner.post("/api/devices/pairing-code").status_code, 403)
        self.assertEqual(
            self.device.get("/api/devices", headers=self.token).status_code, 401
        )
        self.assertEqual(
            self.device.post(
                "/api/device/heartbeat",
                json={},
                headers={"Authorization": "Bearer " + "x" * 43},
            ).status_code,
            401,
        )
        code = self.owner.post("/api/devices/pairing-code", headers=self.csrf).json[
            "code"
        ]
        with self.app.app_context(), connect() as db:
            db.execute("UPDATE device_pair_codes SET expires=0")
        self.assertEqual(
            self.device.post(
                "/api/device/pair", json=dict(self.pair_data, code=code)
            ).status_code,
            400,
        )
        self.app.config["TESTING"] = False
        self.assertEqual(
            self.device.post(
                "/api/device/heartbeat", json={}, headers=self.token
            ).status_code,
            426,
        )
        self.app.config["TESTING"] = True
        self.owner.post("/api/devices/wio-test-0001/revoke", headers=self.csrf)
        self.assertEqual(self.send(self.score(1)).status_code, 401)

    def test_scores_idempotency_shared_rewards_memory(self):
        first = self.send(self.score(1))
        self.assertEqual(first.status_code, 200, first.json)
        self.assertEqual(first.json["affection_earned"], 0)
        self.assertTrue(self.send(self.score(1)).json["duplicate"])
        changed = self.score(1)
        changed["duration_ms"] += 1
        self.assertEqual(self.send(changed).status_code, 409)
        for i in range(2, 6):
            last = self.send(self.score(i))
            self.assertEqual(last.status_code, 200, last.json)
        self.assertEqual(last.json["affection_earned"], 10)
        self.assertEqual(self.campaign("campaign-0002")["affection_earned"], 2)
        self.assertEqual(self.campaign("campaign-0003")["affection_earned"], 0)
        with self.app.app_context(), connect() as db:
            self.assertEqual(
                db.execute("SELECT affection_points FROM relationships").fetchone()[0],
                12,
            )
            m = db.execute(
                "SELECT content FROM memories WHERE memory_type='game' ORDER BY id LIMIT 1"
            ).fetchone()[0]
            self.assertIn("10 个核心", m)
            self.assertIn("45 次", m)
            self.assertEqual(
                db.execute("SELECT count(*) FROM device_scores").fetchone()[0], 15
            )
        init_db(self.app)
        init_db(self.app)
        catalog = self.owner.get("/api/games/catalog").json
        self.assertEqual(catalog["games"][1]["completed_levels"], 5)
        self.assertEqual(catalog["games"][1]["best_rating"], 3)

    def test_order_validation_and_heartbeat(self):
        self.assertEqual(self.send(self.score(5)).status_code, 200)
        for key, val in [
            ("rating", 99),
            ("cores", True),
            ("instructions", -1),
            ("duration_ms", "slow"),
            ("completed_at", "tomorrow"),
        ]:
            d = self.score(1)
            d[key] = val
            self.assertEqual(self.send(d).status_code, 400, (key, val))
        d = self.score(1)
        d["affection"] = 100
        self.assertEqual(self.send(d).status_code, 400)
        self.assertFalse(self.owner.get("/api/devices").json["devices"][0]["online"])
        r = self.device.post(
            "/api/device/heartbeat",
            json=dict(pending_events=4, firmware_version="0.4.0"),
            headers=self.token,
        )
        self.assertEqual(r.status_code, 200)
        self.assertTrue(self.owner.get("/api/devices").json["devices"][0]["online"])
        with self.app.app_context(), connect() as db:
            db.execute("UPDATE devices SET last_seen=?", (time.time() - 100,))
        self.assertFalse(self.owner.get("/api/devices").json["devices"][0]["online"])

    def test_lightbound_shares_reward_cap_and_device_identity(self):
        def lb(event_id):
            return self.device.post(
                "/api/device/lightbound",
                headers=self.token,
                json=dict(
                    event_id=event_id,
                    event_type="game_completed",
                    game_id="LIGHTBOUND",
                    result="WIN",
                    duration_ms=30000,
                    actions=dict(shadow_gate_used=True, movement_count=62),
                ),
            )

        self.assertEqual(lb("device-lightbound-01").json["affection_earned"], 10)
        self.assertTrue(lb("device-lightbound-01").json["duplicate"])
        self.assertEqual(self.campaign("campaign-0001")["affection_earned"], 10)
        self.assertEqual(lb("device-lightbound-02").json["affection_earned"], 2)
        self.assertEqual(self.campaign("campaign-0002")["affection_earned"], 0)
        # All five records may arrive out of order, and replaying a level is history, not another reward.
        for i in [5, 3, 1, 4, 2]:
            self.assertEqual(self.send(self.score(i, "campaign-0003")).status_code, 200)
        again = self.score(5, "campaign-0003")
        again["event_id"] = "another-level-five"
        self.assertEqual(self.send(again).json["affection_earned"], 0)
        with self.app.app_context(), connect() as db:
            self.assertEqual(
                db.execute("SELECT count(*) FROM device_campaigns").fetchone()[0], 3
            )
            self.assertEqual(
                db.execute("SELECT affection_points FROM relationships").fetchone()[0],
                22,
            )

    def test_upgrade_from_v2_preserves_original_records(self):
        with self.app.app_context(), connect() as db:
            db.execute("UPDATE profiles SET pet_name='preserved-echo'")
            db.execute(
                "INSERT INTO memories(event_id,memory_type,content,importance,metadata_json,created_at) VALUES('old-memory','user','preserve-me',3,'{}',datetime('now'))"
            )
            for table in (
                "device_scores",
                "device_campaigns",
                "devices",
                "device_pair_codes",
            ):
                db.execute("DROP TABLE " + table)
            db.execute("PRAGMA user_version=2")
        init_db(self.app)
        init_db(self.app)
        with self.app.app_context(), connect() as db:
            self.assertEqual(db.execute("PRAGMA user_version").fetchone()[0], 3)
            self.assertEqual(
                db.execute("SELECT pet_name FROM profiles").fetchone()[0],
                "preserved-echo",
            )
            self.assertEqual(
                db.execute(
                    "SELECT content FROM memories WHERE event_id='old-memory'"
                ).fetchone()[0],
                "preserve-me",
            )


if __name__ == "__main__":
    unittest.main()
