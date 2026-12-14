#include "domain/model.hpp"
#include <limits>
#include <iomanip>
#include <sstream>

namespace bank {
Money Money::parse(const std::string& s) {
    if (s.empty()) throw Error("Enter an amount such as 500.00.");
    std::int64_t n = 0; int decimals = -1; bool digit = false;
    for (char c : s) {
        if (c == '.' && decimals == -1 && digit) { decimals = 0; continue; }
        if (c < '0' || c > '9' || decimals == 2) throw Error("Use digits and at most two decimal places.");
        if (n > (INT64_MAX - (c-'0')) / 10) throw Error("Amount is too large.");
        n = n * 10 + c-'0'; digit = true;
        if (decimals >= 0) ++decimals;
    }
    if (!digit || decimals == 0) throw Error("Invalid monetary amount.");
    int padding = decimals < 0 ? 2 : 2-decimals;
    while (padding--) { if (n > INT64_MAX/10) throw Error("Amount is too large."); n *= 10; }
    return Money(n);
}
std::string Money::format() const {
    auto magnitude = value_ < 0 ? std::uint64_t(-(value_+1))+1 : std::uint64_t(value_);
    std::ostringstream out; out << "INR " << (value_ < 0 ? "-" : "") << magnitude/100 << '.' << std::setw(2) << std::setfill('0') << magnitude%100;
    return out.str();
}
Money Money::add(Money o) const {
    if ((o.value_ > 0 && value_ > INT64_MAX-o.value_) || (o.value_ < 0 && value_ < INT64_MIN-o.value_)) throw Error("Balance overflow.");
    return Money(value_+o.value_);
}
Money Money::subtract(Money o) const {
    if ((o.value_ > 0 && value_ < INT64_MIN+o.value_) || (o.value_ < 0 && value_ > INT64_MAX+o.value_)) throw Error("Balance overflow.");
    return Money(value_-o.value_);
}
void Money::requirePositive() const { if (value_ <= 0) throw Error("Amount must be greater than zero."); }
void Account::deposit(Money m) { m.requirePositive(); if (frozen_) throw Error("Account is frozen."); balance_ = balance_.add(m); }
void Account::withdraw(Money m) {
    m.requirePositive(); if (frozen_) throw Error("Account is frozen.");
    auto next = balance_.subtract(m);
    if (next.paise() < floor().paise()) throw Error("Insufficient funds: minimum balance or overdraft limit exceeded.");
    balance_ = next;
}
std::unique_ptr<Account> makeAccount(AccountType t, Id id, Id owner, Money b, bool f, Policy p) {
    if (p.minimum.paise() < 0 || p.overdraft.paise() < 0) throw Error("Invalid account policy.");
    if (t == AccountType::Savings) return std::make_unique<SavingsAccount>(id,owner,b,f,p);
    if (t == AccountType::Current) return std::make_unique<CurrentAccount>(id,owner,b,f,p);
    throw Error("Invalid account type.");
}
Transaction::Transaction(Id id, Id actor, Id source, Id destination, TransactionType type, Money amount, std::string timestamp)
 : id_(id), actor_(actor), source_(source), destination_(destination), type_(type), amount_(amount), timestamp_(std::move(timestamp)) {
    amount.requirePositive();
    if ((type == TransactionType::Deposit && (source || destination <= 0)) ||
        (type == TransactionType::Withdrawal && (source <= 0 || destination)) ||
        (type == TransactionType::Transfer && (source <= 0 || destination <= 0 || source == destination))) throw Error("Invalid transaction endpoints.");
}
std::string typeName(TransactionType t) {
    switch(t) { case TransactionType::Deposit: return "DEPOSIT"; case TransactionType::Withdrawal: return "WITHDRAWAL"; case TransactionType::Transfer: return "TRANSFER"; }
    throw Error("Invalid transaction type.");
}
}
