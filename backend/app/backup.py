"""python -m app.backup /data/backup.sqlite; safe online SQLite backup."""
import os
from pathlib import Path
import sqlite3
import sys

if __name__ == '__main__':
    source = Path(os.getenv('DATABASE_PATH', '/data/echo.sqlite')).resolve()
    target = Path(sys.argv[1]).resolve()
    if source == target or target.exists():
        raise SystemExit('Choose a new destination; existing databases are never overwritten.')
    with sqlite3.connect(source) as src, sqlite3.connect(target) as dst:
        src.backup(dst)
    print('SQLite backup completed.')
