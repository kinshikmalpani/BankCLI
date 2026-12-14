#include "application/services.hpp"
#include <algorithm>
#include <cctype>
namespace bank {
const User& Session::user() const { if (!user_) throw Error("Please log in."); return *user_; }
const User& Session::require(Role r) const { const auto& u = user(); if (u.role != r) throw Error("Operation is not authorized."); return u; }
void AuthService::registerCustomer(const std::string& u, const std::string& p, const std::string& n) {
    if (u.size()<3 || u.size()>64 || !std::all_of(u.begin(),u.end(),[](unsigned char c){return std::isalnum(c)||c=='_';})) throw Error("Username: use 3-64 letters, digits or underscores.");
    if (p.size()<12 || p.size()>128) throw Error("Password must contain 12-128 characters.");
    if (n.empty() || n.size()>100 || std::any_of(n.begin(),n.end(),[](unsigned char c){return c<32 || c==127;})) throw Error("Enter a valid name (1-100 characters).");
    auto hash = hasher_.hash(p); TransactionGuard guard(work_);
    users_.addUser(u,hash,Role::Customer,n); guard.commit();
}
void AuthService::login(const std::string& u, const std::string& p) {
    session_.logout();
    auto found = users_.findUser(u);
    if (!found || !hasher_.verify(p,found->hash)) throw Error("Invalid login credentials.");
    session_.user_ = found->user;
}
Id AccountService::open(AccountType t, Money opening) {
    auto owner = session_.require(Role::Customer).id;
    if (opening.paise()<0) throw Error("Opening balance cannot be negative.");
    TransactionGuard guard(work_); auto p = accounts_.policy(t);
    if (t == AccountType::Savings && opening.paise()<p.minimum.paise()) throw Error("Savings opening balance is below the configured minimum.");
    makeAccount(t,0,owner,opening,false,p);
    auto id = accounts_.addAccount(owner,t,opening);
    if (opening.paise()>0) transactions_.record(Transaction(0,owner,0,id,TransactionType::Deposit,opening));
    guard.commit(); return id;
}
std::vector<std::unique_ptr<Account>> AccountService::list() { return accounts_.accounts(session_.require(Role::Customer).id); }
static void own(const Account& a, Id owner) { if (a.owner()!=owner) throw Error("Account access is not authorized."); }
Id BankingService::deposit(Id id, Money m) {
    auto owner = session_.require(Role::Customer).id; m.requirePositive(); TransactionGuard guard(work_);
    auto a = accounts_.account(id,true); own(*a,owner); a->deposit(m); accounts_.save(*a);
    auto ref = transactions_.record(Transaction(0,owner,0,id,TransactionType::Deposit,m)); guard.commit(); return ref;
}
Id BankingService::withdraw(Id id, Money m) {
    auto owner = session_.require(Role::Customer).id; m.requirePositive(); TransactionGuard guard(work_);
    auto a = accounts_.account(id,true); own(*a,owner); a->withdraw(m); accounts_.save(*a);
    auto ref = transactions_.record(Transaction(0,owner,id,0,TransactionType::Withdrawal,m)); guard.commit(); return ref;
}
Id BankingService::transfer(Id source, Id destination, Money m) {
    auto owner = session_.require(Role::Customer).id; m.requirePositive();
    if (source==destination) throw Error("Choose two different accounts.");
    TransactionGuard guard(work_);
    auto first = accounts_.account(std::min(source,destination),true);
    auto second = accounts_.account(std::max(source,destination),true);
    Account& from = source<destination ? *first : *second;
    Account& to = source<destination ? *second : *first;
    own(from,owner); from.withdraw(m); to.deposit(m);
    accounts_.save(from); accounts_.save(to);
    auto ref = transactions_.record(Transaction(0,owner,source,destination,TransactionType::Transfer,m));
    guard.commit(); return ref;
}
std::vector<Transaction> BankingService::history() { return transactions_.history(session_.require(Role::Customer).id); }
std::vector<Customer> AdminService::customers() { session_.require(Role::Admin); return users_.customers(); }
std::vector<std::unique_ptr<Account>> AdminService::accounts() { session_.require(Role::Admin); return accounts_.accounts(0); }
std::vector<Transaction> AdminService::history() { session_.require(Role::Admin); return transactions_.history(0); }
void AdminService::freeze(Id id, bool frozen) { session_.require(Role::Admin); TransactionGuard guard(work_); auto a = accounts_.account(id,true); a->setFrozen(frozen); accounts_.save(*a); guard.commit(); }
}
