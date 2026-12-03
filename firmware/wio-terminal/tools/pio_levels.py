"""PlatformIO pre-build: JSON is the source of truth, never stale generated maps."""
import runpy
from pathlib import Path
Import('env')
runpy.run_path(str(Path(env.subst('$PROJECT_DIR')) / 'tools/generate_levels.py'))
