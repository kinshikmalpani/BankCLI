#!/usr/bin/env python3
"""Real process/database workflows; expects demo users initialized in *_test."""
import os
import re
import secrets
import subprocess
import sys

if not os.environ.get('BANK_DB_NAME', '').endswith('_test'):
    print('SKIP: CLI workflows require BANK_DB_NAME ending in _test.')
    sys.exit(77)
exe = sys.argv[1]
admin_password = os.environ.get('BANK_DEMO_ADMIN_PASSWORD')
if not admin_password:
    print('SKIP: CLI workflows require initialized demo credentials.')
    sys.exit(77)

def run(lines):
    p = subprocess.run([exe], input='\n'.join(lines) + '\n', text=True, capture_output=True, timeout=30)
    assert p.returncode == 0, 'CLI process failed'
    assert 'Database operation failed' not in p.stdout, 'Unexpected database failure'
    return p.stdout

username = 'cli_' + secrets.token_hex(8)
password = secrets.token_urlsafe(24)
login = ['2', username, password]
admin = ['2', 'demo_admin', admin_password]
out = run(['1', username, 'Fictional CLI Customer', password] + login +
          ['1', '1', '1000.00', 'yes', '1', '2', '0', 'yes', '2', '0', '0'])
assert 'Registration successful' in out and 'Login successful' in out
ids = re.findall(r'Account created: (\d+)', out)
assert len(ids) == 2, 'Two account types should be created'
a, b = ids
out = run(login + ['3', a, '100', 'yes', '4', a, '50', 'yes', '5', a, b, '100', 'yes', '6', '2', '0', '0'])
assert out.count('Success. Reference TX-') == 3
assert 'INR 950.00' in out and 'INR 100.00' in out and 'TRANSFER' in out
assert password not in out
out = run(admin + ['1', '2', '3', a, 'yes', '5', '0', '0'])
assert 'Fictional CLI Customer' in out and 'Account status updated' in out
out = run(login + ['4', a, '1', 'yes', '0', '0'])
assert 'Account is frozen' in out
out = run(admin + ['4', a, 'yes', '0'] + login + ['4', a, '1', 'yes', '2', '0', '0'])
assert 'Success. Reference TX-' in out and 'INR 949.00' in out
out = run(['2', username, 'incorrect-password', '1', username, 'Duplicate', password, '0'])
assert 'Invalid login credentials' in out and 'Username already exists' in out
print('PASS CLI registration, login, both account types, deposits, withdrawals, transfer, history, admin listing, freeze/unfreeze, logout, duplicate/invalid login, and persistence across six process launches.')
