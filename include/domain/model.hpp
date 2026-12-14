#pragma once
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace bank {
using Id = std::int64_t;
class Error : public std::runtime_error { public: using std::runtime_error::runtime_error; };
class Money {
    std::int64_t value_;
public:
    explicit Money(std::int64_t paise = 0) : value_(paise) {}
    static Money parse(const std::string& input);
    std::int64_t paise() const { return value_; }
    std::string format() const;
    Money add(Money other) const;
    Money subtract(Money other) const;
    void requirePositive() const;
};
enum class Role { Customer, Admin };
enum class AccountType { Savings = 1, Current = 2 };
enum class TransactionType { Deposit, Withdrawal, Transfer };
struct User { Id id; std::string username; Role role; };
struct Customer { Id id; Id userId; std::string name; };
struct Policy { Money minimum{50000}; Money overdraft{1000000}; };
class Account {
    Id id_, owner_;
    Money balance_;
    bool frozen_;
protected:
    virtual Money floor() const = 0;
public:
    Account(Id id, Id owner, Money balance, bool frozen) : id_(id), owner_(owner), balance_(balance), frozen_(frozen) {}
    virtual ~Account() = default;
    virtual AccountType type() const = 0;
    Id id() const { return id_; }
    Id owner() const { return owner_; }
    Money balance() const { return balance_; }
    bool frozen() const { return frozen_; }
    void setFrozen(bool frozen) { frozen_ = frozen; }
    void deposit(Money amount);
    void withdraw(Money amount);
};
class SavingsAccount final : public Account {
    Money minimum_;
    Money floor() const override { return minimum_; }
public:
    SavingsAccount(Id id, Id owner, Money balance, bool frozen, Policy p) : Account(id,owner,balance,frozen), minimum_(p.minimum) {}
    AccountType type() const override { return AccountType::Savings; }
};
class CurrentAccount final : public Account {
    Money overdraft_;
    Money floor() const override { return Money(-overdraft_.paise()); }
public:
    CurrentAccount(Id id, Id owner, Money balance, bool frozen, Policy p) : Account(id,owner,balance,frozen), overdraft_(p.overdraft) {}
    AccountType type() const override { return AccountType::Current; }
};
std::unique_ptr<Account> makeAccount(AccountType type, Id id, Id owner, Money balance, bool frozen, Policy policy);
class Transaction {
    Id id_, actor_, source_, destination_;
    TransactionType type_;
    Money amount_;
    std::string timestamp_;
public:
    Transaction(Id id, Id actor, Id source, Id destination, TransactionType type, Money amount, std::string timestamp = "");
    Id id() const { return id_; }
    Id actor() const { return actor_; }
    Id source() const { return source_; }
    Id destination() const { return destination_; }
    TransactionType type() const { return type_; }
    Money amount() const { return amount_; }
    const std::string& timestamp() const { return timestamp_; }
};
std::string typeName(TransactionType type);
}
