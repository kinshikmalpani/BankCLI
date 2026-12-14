#pragma once
#include "domain/repositories.hpp"
namespace bank {
class Session {
    std::optional<User> user_;
    friend class AuthService;
public:
    const User& require(Role role) const;
    const User& user() const;
    bool loggedIn() const { return user_.has_value(); }
    void logout() { user_.reset(); }
};
class AuthService {
    UserRepository& users_; UnitOfWork& work_; PasswordHasher& hasher_; Session& session_;
public:
    AuthService(UserRepository& u, UnitOfWork& w, PasswordHasher& h, Session& s) : users_(u),work_(w),hasher_(h),session_(s) {}
    void registerCustomer(const std::string& username, const std::string& password, const std::string& name);
    void login(const std::string& username, const std::string& password);
};
class AccountService {
    AccountRepository& accounts_; TransactionRepository& transactions_; UnitOfWork& work_; Session& session_;
public:
    AccountService(AccountRepository& a, TransactionRepository& t, UnitOfWork& w, Session& s) : accounts_(a),transactions_(t),work_(w),session_(s) {}
    Id open(AccountType type, Money opening);
    std::vector<std::unique_ptr<Account>> list();
};
class BankingService {
    AccountRepository& accounts_; TransactionRepository& transactions_; UnitOfWork& work_; Session& session_;
public:
    BankingService(AccountRepository& a, TransactionRepository& t, UnitOfWork& w, Session& s) : accounts_(a),transactions_(t),work_(w),session_(s) {}
    Id deposit(Id id, Money amount);
    Id withdraw(Id id, Money amount);
    Id transfer(Id source, Id destination, Money amount);
    std::vector<Transaction> history();
};
class AdminService {
    UserRepository& users_; AccountRepository& accounts_; TransactionRepository& transactions_; UnitOfWork& work_; Session& session_;
public:
    AdminService(UserRepository& u, AccountRepository& a, TransactionRepository& t, UnitOfWork& w, Session& s) : users_(u),accounts_(a),transactions_(t),work_(w),session_(s) {}
    std::vector<Customer> customers();
    std::vector<std::unique_ptr<Account>> accounts();
    std::vector<Transaction> history();
    void freeze(Id id, bool frozen);
};
}
