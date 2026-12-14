#!/usr/bin/env python3
"""Provision fresh, local MySQL databases. Run as root inside Ubuntu WSL."""
import os
import pathlib
import secrets
import subprocess

root = pathlib.Path(__file__).resolve().parents[1]
os.umask(0o077)
if os.geteuid() != 0:
    raise SystemExit("Run with sudo python3 scripts/setup_local.py inside WSL.")
if (root / '.env').exists():
    raise SystemExit(".env already exists; leaving credentials and databases unchanged.")
def mysql(sql, database=None):
    subprocess.run(['mysql', '--protocol=socket'] + ([database] if database else []), input=sql, text=True, check=True, stdout=subprocess.DEVNULL)
subprocess.run(['service', 'mysql', 'start'], check=True, stdout=subprocess.DEVNULL)
password = secrets.token_hex(24)
# All identifiers are constants and the only interpolated value is generated hex.
# CREATE (without IF NOT EXISTS) deliberately refuses to replace existing data/users.
mysql("CREATE DATABASE bankcli CHARACTER SET utf8mb4; CREATE DATABASE bankcli_test CHARACTER SET utf8mb4;")
for db in ('bankcli', 'bankcli_test'):
    mysql((root/'database/schema.sql').read_text(), db)
    mysql((root/'database/seed.sql').read_text(), db)
mysql("CREATE USER 'bankcli'@'localhost' IDENTIFIED BY '" + password + "';")
for db in ('bankcli', 'bankcli_test'):
    for table in ('users','customers','accounts'):
        mysql(f"GRANT SELECT,INSERT,UPDATE ON {db}.{table} TO 'bankcli'@'localhost';")
    mysql(f"GRANT SELECT,INSERT ON {db}.transactions TO 'bankcli'@'localhost'; GRANT SELECT ON {db}.account_types TO 'bankcli'@'localhost';")
values = {'BANK_DB_HOST':'tcp://127.0.0.1:3306','BANK_DB_USER':'bankcli','BANK_DB_PASSWORD':password,'BANK_DB_NAME':'bankcli',
          'BANK_DEMO_ADMIN_PASSWORD':secrets.token_urlsafe(24),'BANK_DEMO_CUSTOMER_PASSWORD':secrets.token_urlsafe(24)}
(root/'.env').write_text(''.join(f"export {key}='{value}'\n" for key,value in values.items()))
print('Created bankcli and bankcli_test. Generated credentials saved to ignored .env; no passwords printed.')
