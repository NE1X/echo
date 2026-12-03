import os
from flask import current_app
from .memory_service import record_memory

LEVELS = [(0, '初识'), (20, '熟悉'), (50, '默契'), (100, '挚友')]


def rule(name, default):
    return max(0, min(100, int(current_app.config.get(name, os.getenv(name, str(default))))))


def award(db, event, day):
    event_id = event['event_id']
    points = 0
    kind = 'none'
    if event['event_type'] == 'game_completed' and event['result'] == 'WIN':
        if not db.execute("SELECT 1 FROM game_sessions WHERE result='WIN' AND session_id!=? AND game_id=? LIMIT 1", (event_id,event['game_id'])).fetchone():
            kind, points = 'first_win', rule('AFFECTION_FIRST_WIN', 10)
        elif not db.execute("SELECT 1 FROM affection_ledger WHERE kind='daily_win' AND reward_day=? AND points>0", (day,)).fetchone():
            kind, points = 'daily_win', rule('AFFECTION_DAILY_WIN', 2)
    elif event['event_type'] == 'companion_interaction':
        count = db.execute("SELECT count(*) FROM affection_ledger WHERE kind='companion' AND reward_day=? AND points>0", (day,)).fetchone()[0]
        if count < rule('AFFECTION_COMPANION_DAILY_LIMIT', 3):
            kind, points = 'companion', rule('AFFECTION_COMPANION', 1)
    db.execute('INSERT INTO affection_ledger VALUES(?,?,?,?)', (event_id, kind, points, day))
    previous = db.execute('SELECT affection_points FROM relationships WHERE id=1').fetchone()[0]
    total = previous + points
    level = next(label for minimum, label in reversed(LEVELS) if total >= minimum)
    db.execute("UPDATE relationships SET affection_points=?,relationship_level=?,updated_at=datetime('now') WHERE id=1", (total, level))
    changes = []
    for minimum, label in LEVELS[1:]:
        if previous < minimum <= total:
            change = dict(event_id=f'growth-{event_id}-{minimum}', level=label, threshold=minimum)
            changes.append(change)
            record_memory(db, change['event_id'], 'growth', f'好感度达到 {total}，关系成长为{label}。', 8, change)
    if total >= 20:
        db.execute("UPDATE game_unlocks SET unlocked=1,unlocked_at=datetime('now') WHERE game_id='GRAVITY_SHIFT' AND unlocked=0")
    return dict(affection=total, relationship=level, affection_earned=points, level_changes=changes)
