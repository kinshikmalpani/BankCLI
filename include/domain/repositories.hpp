#pragma once
#include "domain/model.hpp"
#include <optional>
namespace bank {
struct Credentials { User user; std::string hash; };
struct UserRepository {
    virtual ~UserRepository() = default;
    virtual std::optional<Credentials> findUser(const std::string& username) = 0;
    virtual Id addUser(const std::string& username, const std::string& hash, Role role, const std::string& name) = 0;
    virtual std::vector<Customer> customers() = 0;
};
struct AccountRepository {
    virtual ~AccountRepository() = default;
    virtual std::unique_ptr<Account> account(Id id, bool lock) = 0;
    virtual std::vector<std::unique_ptr<Account>> accounts(Id owner) = 0;
    virtual Id addAccount(Id owner, AccountType type, Money opening) = 0;
    virtual void save(const Account& account) = 0;
    virtual Policy policy(AccountType type) = 0;
};
struct TransactionRepository {
    virtual ~TransactionRepository() = default;
    virtual Id record(const Transaction& transaction) = 0;
    virtual std::vector<Transaction> history(Id owner) = 0;
};
struct UnitOfWork {
    virtual ~UnitOfWork() = default;
    virtual void begin() = 0;
    virtual void commit() = 0;
    virtual void rollback() noexcept = 0;
};
class TransactionGuard {
    UnitOfWork& work_; bool committed_ = false;
public:
    explicit TransactionGuard(UnitOfWork& work) : work_(work) { work_.begin(); }
    ~TransactionGuard() { if (!committed_) work_.rollback(); }
    TransactionGuard(const TransactionGuard&) = delete;
    TransactionGuard& operator=(const TransactionGuard&) = delete;
    void commit() { work_.commit(); committed_ = true; }
};
struct PasswordHasher {
    virtual ~PasswordHasher() = default;
    virtual std::string hash(const std::string& password) = 0;
    virtual bool verify(const std::string& password, const std::string& hash) = 0;
};
}
