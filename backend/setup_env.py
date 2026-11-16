"""Create local credentials without printing them or overwriting an existing .env."""
import argparse
import getpass
from pathlib import Path
import secrets

parser = argparse.ArgumentParser()
parser.add_argument('--generate-password', action='store_true')
args = parser.parse_args()
root = Path(__file__).resolve().parent.parent
target = root / '.env'
if target.exists():
    raise SystemExit('.env already exists; edit it locally. Nothing was overwritten.')
password = secrets.token_urlsafe(24) if args.generate_password else getpass.getpass('Choose APP_PASSWORD (12+ chars): ')
if len(password) < 12:
    raise SystemExit('Password must contain at least 12 characters.')
text = (root / '.env.example').read_text(encoding='utf-8')
text = text.replace('FLASK_SECRET_KEY=\n', 'FLASK_SECRET_KEY=' + secrets.token_urlsafe(48) + '\n')
text = text.replace('APP_PASSWORD=\n', 'APP_PASSWORD=' + password + '\n')
with target.open('x', encoding='utf-8', newline='\n') as file:
    file.write(text)
print('Created .env with strong local credentials. Read APP_PASSWORD locally to sign in; set ARK_API_KEY locally when ready.')
