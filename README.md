# BankCLI: Modular Command-Line Banking System

A C++17 educational banking simulation with a terminal interface, polymorphic account policies, Argon2id authentication, and real MySQL/InnoDB persistence. This is a portfolio project, **not production financial software**. All demonstration identities and money are fictional.

## Features

- Customer registration/login, logout, personal account listing and INR balances.
- Savings and Current accounts with configurable minimum-balance and overdraft rules.
- Deposits, withdrawals, transfers, transaction confirmations and `TX-<id>` references.
- Customer history includes outgoing and incoming transfers; administrators can inspect customers, accounts and records and freeze/unfreeze accounts.
- Application services enforce roles and ownership independently of menu visibility.
- Exact signed 64-bit paise arithmetic, input validation and overflow protection.
- Atomic balance changes and transaction records, ordered row locking, rollback and persistence across restarts.
- Real database tests for concurrency, injected failure and parameterized queries.

Default policies: Savings must open with at least INR 500 and maintain that balance; Current may open at zero and borrow up to INR 10,000. Frozen accounts reject both incoming and outgoing funds. Customers may deposit into their own accounts and transfer to any active account. Opening cash is recorded as a deposit.

## Stack and verified environment

| Component | Implementation / verified version |
|---|---|
| Language | C++17, GCC 15.2.0 |
| Build | CMake 4.2.3; project minimum 3.18 |
| Database | MySQL 8.4.13, InnoDB; schema requires MySQL 8.0.16+ for enforced CHECK constraints |
| Driver | MySQL Connector/C++ classic JDBC API, Ubuntu package 1.1.12 |
| Password hashing | libsodium 1.0.18, Argon2id v1.3 |
| Tests | Lightweight C++ assertion runner, CTest, Python CLI workflow harness |
| Development | Existing Git repository, Windows + Ubuntu WSL 2, VS Code |

Environment inspection found Windows Git and MinGW GCC 6.3, but no CMake or MySQL installation. The existing Ubuntu WSL distribution lacked build/database dependencies. The missing packages were installed there, avoiding mixed Windows compiler/connector binaries. The supported and tested target is Linux/WSL; the password prompt uses POSIX terminal APIs.

## Run the already configured workspace

Open Ubuntu WSL (from PowerShell: `wsl -d Ubuntu`) and run:

```bash
cd /mnt/c/Users/kinsh/OneDrive/Documents/ChatGPT/BankCLI
source .env
./build/bankcli
```

The local MySQL service, `bankcli` and `bankcli_test` databases, schemas, policies and demo users were initialized during implementation. If MySQL is stopped, run `sudo service mysql start`.

| Demo role | Username | Password |
|---|---|---|
| Administrator | `demo_admin` | Generated value of `BANK_DEMO_ADMIN_PASSWORD` in your local `.env` |
| Customer | `demo_customer` | Generated value of `BANK_DEMO_CUSTOMER_PASSWORD` in your local `.env` |

Open `.env` locally to retrieve these passwords; do not commit or share it. There is no public/default password. Initialization hashes both passwords with independent Argon2id salts. After initialization, `unset BANK_DEMO_ADMIN_PASSWORD BANK_DEMO_CUSTOMER_PASSWORD` when not running the CLI test harness. Runtime authentication only needs the database environment variables.

Choose **2 Login**, enter either demo identity, then use its dashboard. A customer can choose **1 Open account**, Savings, and `1000.00`, then confirm with `yes`. Create a Current account, note its account number, and transfer `100.00` from Savings to Current. Use Accounts and balances and Transaction history to inspect the result. Log in as the administrator to freeze or unfreeze an account. Main-menu option 1 registers additional customers.

## Fresh installation and database setup

Run these commands inside Ubuntu WSL. No dependencies are downloaded by CMake.

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake libmysqlcppconn-dev libsodium-dev mysql-server pkg-config python3
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
sudo python3 scripts/setup_local.py
source .env
./build/bankcli --init-demo
(export BANK_DB_NAME=bankcli_test; ./build/bankcli --init-demo)
./build/bankcli
```

`setup_local.py` starts MySQL and creates **new** `bankcli` and `bankcli_test` databases and a local `bankcli` database user. It loads `database/schema.sql` and `database/seed.sql` into both databases, generates random database/demo passwords, and writes an ignored `.env`. It refuses an existing `.env`, database or database user; it never drops or overwrites existing data. If initial provisioning fails midway, inspect the existing objects before making changes or selecting an alternative database. The script uses local MySQL root socket authentication and requires `sudo`; normal application execution does not.

The app user receives SELECT/INSERT/UPDATE on users, customers and accounts; SELECT/INSERT on transactions; and SELECT on account_types. It cannot delete records or alter schema/policies. Grant the equivalent permissions if configuring your own server. Application and test databases share this development-only database user; production-style isolation is outside scope.

For an existing MySQL installation, create a dedicated empty database and dedicated database user with the above privileges, then load:

```bash
mysql -u YOUR_SETUP_USER -p YOUR_DATABASE < database/schema.sql
mysql -u YOUR_SETUP_USER -p YOUR_DATABASE < database/seed.sql
cp .env.example .env
# Edit .env with your actual configuration and distinct demo passwords.
source .env
./build/bankcli --init-demo
```

Do not run the fresh setup commands again in the already configured workspace. `--init-demo` creates the fictional customer **Avery Example** and the administrator atomically and refuses duplicates; it never resets passwords. `seed.sql` contains fictional simulation policy data; credentials and the linked demo customer are deliberately created by the secure C++ initializer instead of storing plaintext passwords or reusable hashes in SQL.

The application reads `BANK_DB_HOST`, `BANK_DB_USER`, `BANK_DB_PASSWORD` and `BANK_DB_NAME` from its process environment; it does **not** load `.env` automatically. Source only your trusted local file. On Windows-mounted WSL paths, protect `.env` through Windows file permissions; Unix modes alone may not enforce access restrictions there. MySQL credentials and password hashes are never printed by the application.

Use VS Code with this folder opened in WSL and its WSL terminal for the same compiler, headers and libraries as the tested build. A native Windows build has not been implemented or verified.

## Architecture

```mermaid
flowchart TB
    CLI[Presentation: terminal menus and input] --> APP[Application: Auth / Account / Banking / Admin services]
    APP --> DOMAIN[Domain: entities, Money, Account policies]
    APP --> PORTS[Repository / UnitOfWork / PasswordHasher interfaces]
    MYSQL[Infrastructure: MySqlStore] -. implements .-> PORTS
    HASH[Infrastructure: Argon2Hasher] -. implements .-> PORTS
    MYSQL --> DB[(MySQL InnoDB)]
    MAIN[main.cpp: composition root] --> CLI
    MAIN --> APP
    MAIN --> MYSQL
    MAIN --> HASH
```

The domain has no database or terminal dependencies. Services receive narrow interfaces and a session by constructor injection. `main.cpp` supplies one `MySqlStore` as the repositories and unit of work so each operation shares the same connection. Each concurrent client/test worker creates its own connection and session; a store is not shared between threads.

```mermaid
classDiagram
    class Account {
        <<abstract>>
        -Id id_
        -Id owner_
        -Money balance_
        -bool frozen_
        +deposit(Money)
        +withdraw(Money)
        +type() AccountType
        #floor() Money
    }
    Account <|-- SavingsAccount
    Account <|-- CurrentAccount
    Account *-- Money
    class Transaction {
        -Id source_
        -Id destination_
        -Money amount_
        +amount() Money
        +type() TransactionType
    }
    User "1" --> "0..1" Customer
    Customer "1" --> "0..*" Account
    Transaction --> Account
    AccountFactory ..> Account : makeAccount
    BankingService --> AccountRepository
    BankingService --> TransactionRepository
    BankingService --> UnitOfWork
    BankingService --> Session
    AccountRepository <|.. MySqlStore
    TransactionRepository <|.. MySqlStore
    UserRepository <|.. MySqlStore
    UnitOfWork <|.. MySqlStore
    TransactionGuard --> UnitOfWork
    AuthService --> PasswordHasher
    PasswordHasher <|.. Argon2Hasher
```

`AccountFactory` in the diagram is the free factory function `makeAccount`, not an unnecessary factory class. Customer IDs and authenticated user IDs are distinct; repository joins map account ownership back to the session's user ID.

## Database model

```mermaid
erDiagram
    users ||--o| customers : has_profile
    customers ||--o{ accounts : owns
    account_types ||--o{ accounts : governs
    users ||--o{ transactions : initiates
    accounts o|--o{ transactions : source
    accounts o|--o{ transactions : destination
    users {
        bigint id PK
        varchar username UK
        varchar password_hash
        varchar role
    }
    customers {
        bigint id PK
        bigint user_id FK,UK
        varchar full_name
    }
    account_types {
        int id PK
        varchar name UK
        bigint minimum_paise
        bigint overdraft_paise
    }
    accounts {
        bigint id PK
        bigint customer_id FK
        int type_id FK
        bigint balance_paise
        boolean frozen
        timestamp created_at
    }
    transactions {
        bigint id PK
        bigint actor_user_id FK
        bigint source_account_id FK
        bigint destination_account_id FK
        varchar kind
        bigint amount_paise
        timestamp created_at
    }
```

The schema separates authentication, customer profiles, reusable account policies, account state and immutable transaction events. Attributes depend on their entity keys, with no copied customer details or policy names in accounts (3NF). Current balances are maintained atomically with the event history. Transactions store one transfer event referencing both endpoints, rather than duplicating customer identities. Foreign keys, unique usernames/customer user IDs, CHECK constraints and account/history indexes protect structure. Policy-specific balance floors are enforced under row locks by the application; SQL CHECK constraints cannot reference the policy table. Change policies only during maintenance with operations stopped, after reviewing existing balances.

## OOP, SOLID and patterns

| Principle | Concrete implementation |
|---|---|
| Encapsulation | Private account balance; validated deposit/withdrawal methods. Transaction fields are private and construction validates endpoints and amount. |
| Abstraction | Abstract Account and repository/password/transaction interfaces. |
| Inheritance | SavingsAccount and CurrentAccount specialize Account. |
| Polymorphism | Services use `unique_ptr<Account>`; the virtual `floor()` supplies the correct withdrawal rule. |
| Single responsibility | Money handles exact arithmetic; account classes handle policy; services orchestrate use cases; repositories execute SQL; CLI handles interaction. |
| Open/closed | Withdrawal orchestration works for new account subclasses without changing the banking service; registration in the factory/schema is explicit. |
| Liskov substitution | Each account honors the same positive-amount, frozen-state and overflow contract while applying its documented permitted balance floor. |
| Interface segregation | User, account and transaction repositories, password hashing and unit of work are separate interfaces. Services request only what they need. |
| Dependency inversion | Services depend on domain interfaces, not MySQL or libsodium. Concrete dependencies are assembled in main. |

Patterns: Repository isolates SQL; the account factory constructs concrete types; an RAII transaction guard provides rollback unless commit completes. Smart pointers own database resources and polymorphic accounts. `FailAfterRecord` is a test-only repository decorator that injects failure after an actual SQL insert, demonstrating the dependency boundary without adding a production failure switch.

## Transaction integrity and ACID

Every deposit, withdrawal, account opening, freeze/unfreeze and registration uses `TransactionGuard`. Transfers:

1. Begin a transaction on the store's connection with autocommit disabled.
2. `SELECT id FROM accounts WHERE id=? FOR UPDATE` for the lower account ID, then the higher ID. Separate account-row locks avoid locking shared customer/policy join rows.
3. Read current committed account state after locking, check sender ownership, status, positive amount, account floor and recipient overflow.
4. Save debit and credit balances and insert one transaction event using prepared statements on that same connection.
5. Commit; any pre-commit exception unwinds the guard and rolls back both balances and the event.

- **Atomicity:** InnoDB commit/rollback includes both account rows and the history insert.
- **Consistency:** Domain invariants, exact arithmetic, foreign keys and CHECK constraints validate changes.
- **Isolation:** READ COMMITTED plus explicit row locks serializes competing updates; consistent transfer lock ordering prevents the tested opposing-transfer deadlock pattern.
- **Durability:** Committed records persist through application restarts; server crash durability relies on MySQL's InnoDB configuration, notably `innodb_flush_log_at_trx_commit=1`. Server/power-failure durability was not fault-tested.

All runtime SQL uses prepared statements; external values are bound parameters, including usernames, IDs, customer names and amounts. Fixed query fragments select read versus lock behavior and never contain user input. Generic infrastructure failures do not reveal SQL or secrets. A connection failure during commit may leave an uncertain outcome: inspect history before retrying; this project does not implement idempotency keys or automatic retries.

## Testing and actual results

After the build and one-time initialization above:

```bash
source .env
BANK_DB_NAME=bankcli_test ctest --test-dir build --output-on-failure -V
```

Individual suites:

```bash
./build/bank_tests
BANK_DB_NAME=bankcli_test ./build/bank_tests --integration
BANK_DB_NAME=bankcli_test python3 tests/cli_smoke.py ./build/bankcli
```

Verified on **11 December 2026** in the environment listed above:

| Suite | Actual result |
|---|---|
| C++ domain/security | 8 passed, 0 failed |
| Real MySQL integration | 12 passed, 0 failed |
| CLI workflow harness | Passed across six separate process launches |
| CTest | 3/3 suites passed, none skipped; 3.24 seconds |

The 20 C++ cases cover exact money parsing/formatting, invalid/overflowing values, both polymorphic balance policies, frozen accounts, transaction invariants, salted Argon2id verification, registration/duplicates, invalid login, opening/deposit/withdrawal, transfer conservation, invalid endpoints, overdraft limits, ownership, incoming history, frozen receivers, rollback after both updates and a real record insert, concurrent withdrawals, reconnect persistence, SQL metacharacters, role/logout enforcement and opposing concurrent transfers. CLI tests exercise registration, both dashboards, account creation, money operations, history, freeze/unfreeze and persistence between processes. See [test details](docs/testing.md).

Database tests refuse databases whose names do not end in `_test` and report **skipped**, not passed, if prerequisites are absent. They create uniquely named fictional customers and retain their records; they never truncate existing data. The CLI suite also needs the demo administrator initialized in the test database and its password in the environment. Use the full command above to avoid accidentally running only the unit suite.

## Project layout

```text
BankCLI/
  CMakeLists.txt
  README.md
  .gitignore
  .env.example
  include/
    domain/          model.hpp, repositories.hpp
    application/     services.hpp
    infrastructure/  mysql.hpp
    presentation/    cli.hpp
  src/
    domain/          model.cpp
    application/     services.cpp
    infrastructure/  mysql.cpp
    presentation/    cli.cpp
    main.cpp
  database/          schema.sql, seed.sql
  scripts/           setup_local.py
  tests/             tests.cpp, cli_smoke.py
  docs/              testing.md
```

## Known limitations

- Simulated cash deposits/opening balances are entered by the user; no payment rails, interest accrual, fees, KYC or real currency settlement.
- Not a double-entry general ledger; no reconciliation, immutable external audit system, backups or recovery tooling.
- No authentication rate limiting, MFA, password reset, session expiry or equalized login timing. Admin provisioning is an explicit local operation for someone already holding database credentials.
- Local MySQL deployment only; remote TLS configuration and native Windows terminal support are not implemented.
- History is limited to the newest 100 visible records; listings do not paginate. Database timestamps use the server's configured time zone.
- No deadlock/lock-timeout retry or idempotent transaction replay; ambiguous commit outcomes require checking history.
- Account policies are global per type. SQL administrators can bypass application invariants; policy changes require maintenance review.
- Test records accumulate in the dedicated test database. Credentials in environment variables and the ignored `.env` are intended for local development, not a production secret-management design.
