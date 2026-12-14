#pragma once
#include "domain/repositories.hpp"
namespace sql { class Connection; }
namespace bank {
struct DatabaseConfig {
    std::string host, username, password, database;
    static DatabaseConfig environment();
};
class MySqlStore final : public UserRepository, public AccountRepository, public TransactionRepository, public UnitOfWork {
    std::unique_ptr<sql::Connection> connection_;
    bool active_ = false;
    Id lastId();
public:
    explicit MySqlStore(const DatabaseConfig& config);
    ~MySqlStore() override;
    std::optional<Credentials> findUser(const std::string& username) override;
    Id addUser(const std::string& username, const std::string& hash, Role role, const std::string& name) override;
    std::vector<Customer> customers() override;
    std::unique_ptr<Account> account(Id id, bool lock) override;
    std::vector<std::unique_ptr<Account>> accounts(Id owner) override;
    Id addAccount(Id owner, AccountType type, Money opening) override;
    void save(const Account& account) override;
    Policy policy(AccountType type) override;
    Id record(const Transaction& transaction) override;
    std::vector<Transaction> history(Id owner) override;
    void begin() override;
    void commit() override;
    void rollback() noexcept override;
};
class Argon2Hasher final : public PasswordHasher {
public:
    Argon2Hasher();
    std::string hash(const std::string& password) override;
    bool verify(const std::string& password, const std::string& hash) override;
};
// Explicit local provisioning mode; never called by public registration.
void initializeDemo(MySqlStore& store, PasswordHasher& hasher);
}
