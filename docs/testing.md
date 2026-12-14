# Verification record

Executed 11 December 2026 using the existing Ubuntu WSL 2 distribution and the current Windows workspace mounted under `/mnt/c`. The application uses the real MySQL Connector/C++ driver, MySQL InnoDB and libsodium; no persistence mock or SQLite substitute is used.

## Commands executed

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
source .env
./build/bankcli --init-demo
export BANK_DB_NAME=bankcli_test
./build/bankcli --init-demo
ctest --test-dir build --output-on-failure -V
```

Database/schema provisioning was completed beforehand using `scripts/setup_local.py` as WSL root. The initialization commands are one-time operations and intentionally reject duplicate demo usernames.

## Observed results

```text
domain_and_services: 8 passed, 0 failed   (0.29 seconds)
mysql_integrity:    12 passed, 0 failed   (1.75 seconds)
cli_workflows:      Passed               (1.03 seconds)
100% tests passed, 0 tests failed out of 3
Total Test time (real) = 3.24 sec
```

The CTest name `domain_and_services` contains the domain/password unit cases; application services are exercised against real SQL in `mysql_integrity`. The lightweight test runner uses runtime checks and exception capture, not `assert`, so tests remain active in release builds.

## Integrity experiments

- **Rollback:** The test-only transaction repository decorator delegates the history INSERT to MySQL and then throws before commit. Both account balances return to their exact prior values and the history count is unchanged. A subsequent normal transfer succeeds, checking connection recovery.
- **Concurrent withdrawal:** Two threads with distinct authenticated sessions and database connections attempt INR 400 withdrawals from a Savings account containing INR 1,000. Exactly one succeeds, one is rejected, and the final balance is INR 600.
- **Opposing transfers:** Two connections each make ten transfers in opposing directions between the same pair of accounts. Both complete and the original balances are restored. Each transfer locks the same lower-ID row first.
- **Prepared queries:** A SQL injection-shaped username finds no user. A customer name containing an apostrophe and SQL text is stored and returned exactly as data, and the users table remains queryable.
- **Restart persistence:** A new connection reads committed balances/history; the CLI workflow independently launches six processes and observes the previous processes' state.
- **Authorization:** Customer/admin service role checks, ownership of debits and deposits, filtered accounts/history, incoming transfers and logout are tested independently of CLI menus.

These tests are bounded integration checks, not a proof against every possible concurrent schedule. They do not test server crashes, power loss, network failure during commit, remote TLS or high-volume load. A configured MySQL server remains necessary for integrity and CLI tests; missing prerequisites produce explicit skips.

CTest's detailed local output is available in `build/Testing/Temporary/LastTest.log` after a run. Logs contain test names and outcomes, not database or login passwords.

An additional manual connection-failure check used `BANK_DB_HOST=tcp://127.0.0.1:1`. The application exited with status 1 and printed only `Database connection failed. Check database service and BANK_DB_* configuration.` No credentials or internal SQL appeared.
