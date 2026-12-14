#include "infrastructure/mysql.hpp"
#include <mysql_driver.h>
#include <cppconn/connection.h>
#include <cppconn/prepared_statement.h>
#include <cppconn/resultset.h>
#include <cppconn/exception.h>
#include <cppconn/datatype.h>
#include <sodium.h>
#include <cstdlib>

namespace bank {
namespace {
std::string env(const char* key) { const char* v = std::getenv(key); if (!v || !*v) throw Error(std::string("Missing environment variable: ")+key); return v; }
using Statement = std::unique_ptr<sql::PreparedStatement>;
using Rows = std::unique_ptr<sql::ResultSet>;
Statement prepare(sql::Connection& c, const std::string& query) { return Statement(c.prepareStatement(query)); }
std::unique_ptr<Account> readAccount(sql::ResultSet& r) {
    return makeAccount(static_cast<AccountType>(r.getInt("type_id")),r.getInt64("id"),r.getInt64("user_id"),Money(r.getInt64("balance_paise")),r.getBoolean("frozen"),Policy{Money(r.getInt64("minimum_paise")),Money(r.getInt64("overdraft_paise"))});
}
const std::string accountSelect = "SELECT a.id,c.user_id,a.type_id,a.balance_paise,a.frozen,t.minimum_paise,t.overdraft_paise FROM accounts a JOIN customers c ON c.id=a.customer_id JOIN account_types t ON t.id=a.type_id";
}
DatabaseConfig DatabaseConfig::environment() { return {env("BANK_DB_HOST"),env("BANK_DB_USER"),env("BANK_DB_PASSWORD"),env("BANK_DB_NAME")}; }
MySqlStore::MySqlStore(const DatabaseConfig& c) {
    try {
        connection_.reset(sql::mysql::get_mysql_driver_instance()->connect(c.host,c.username,c.password));
        connection_->setSchema(c.database);
        connection_->setTransactionIsolation(sql::TRANSACTION_READ_COMMITTED);
    } catch (const sql::SQLException&) { throw Error("Database connection failed. Check database service and BANK_DB_* configuration."); }
}
MySqlStore::~MySqlStore() { if (active_) rollback(); }
void MySqlStore::begin() { if (active_) throw Error("Nested transactions are not supported."); connection_->setAutoCommit(false); active_=true; }
void MySqlStore::commit() { connection_->commit(); active_=false; connection_->setAutoCommit(true); }
void MySqlStore::rollback() noexcept { try { connection_->rollback(); connection_->setAutoCommit(true); } catch (...) {} active_=false; }
Id MySqlStore::lastId() { auto s=prepare(*connection_,"SELECT LAST_INSERT_ID()"); Rows r(s->executeQuery()); r->next(); return r->getInt64(1); }
std::optional<Credentials> MySqlStore::findUser(const std::string& u) {
    auto s=prepare(*connection_,"SELECT id,username,password_hash,role FROM users WHERE username=?"); s->setString(1,u); Rows r(s->executeQuery());
    if (!r->next()) return std::nullopt;
    return Credentials{User{r->getInt64("id"),r->getString("username"),r->getString("role")=="ADMIN"?Role::Admin:Role::Customer},r->getString("password_hash")};
}
Id MySqlStore::addUser(const std::string& u,const std::string& h,Role role,const std::string& n) {
    auto s=prepare(*connection_,"INSERT INTO users(username,password_hash,role) VALUES(?,?,?)");
    s->setString(1,u); s->setString(2,h); s->setString(3,role==Role::Admin?"ADMIN":"CUSTOMER");
    try { s->executeUpdate(); } catch (const sql::SQLException& e) { if(e.getErrorCode()==1062) throw Error("Username already exists."); throw; }
    Id id=lastId();
    if(role==Role::Customer) { auto c=prepare(*connection_,"INSERT INTO customers(user_id,full_name) VALUES(?,?)"); c->setInt64(1,id); c->setString(2,n); c->executeUpdate(); }
    return id;
}
std::vector<Customer> MySqlStore::customers() {
    auto s=prepare(*connection_,"SELECT id,user_id,full_name FROM customers ORDER BY id"); Rows r(s->executeQuery()); std::vector<Customer> result;
    while(r->next()) result.push_back({r->getInt64(1),r->getInt64(2),r->getString(3)});
    return result;
}
Policy MySqlStore::policy(AccountType t) {
    auto s=prepare(*connection_,"SELECT minimum_paise,overdraft_paise FROM account_types WHERE id=?"); s->setInt(1,static_cast<int>(t)); Rows r(s->executeQuery());
    if(!r->next()) throw Error("Invalid account type.");
    return {Money(r->getInt64(1)),Money(r->getInt64(2))};
}
std::unique_ptr<Account> MySqlStore::account(Id id,bool lock) {
    if(id<=0) throw Error("Invalid account number.");
    // Lock only the account row: joining policy/customer tables in FOR UPDATE
    // would introduce shared-row locks and unnecessary cross-account contention.
    if(lock) {
        if(!active_) throw Error("Account lock requires a transaction.");
        auto s=prepare(*connection_,"SELECT id FROM accounts WHERE id=? FOR UPDATE"); s->setInt64(1,id); Rows r(s->executeQuery());
        if(!r->next()) throw Error("Account not found.");
    }
    auto s=prepare(*connection_,accountSelect+" WHERE a.id=?"); s->setInt64(1,id); Rows r(s->executeQuery());
    if(!r->next()) throw Error("Account not found.");
    return readAccount(*r);
}
std::vector<std::unique_ptr<Account>> MySqlStore::accounts(Id owner) {
    auto s=prepare(*connection_,accountSelect+" WHERE (?=0 OR c.user_id=?) ORDER BY a.id"); s->setInt64(1,owner); s->setInt64(2,owner); Rows r(s->executeQuery());
    std::vector<std::unique_ptr<Account>> result; while(r->next()) result.push_back(readAccount(*r)); return result;
}
Id MySqlStore::addAccount(Id owner,AccountType t,Money opening) {
    auto s=prepare(*connection_,"INSERT INTO accounts(customer_id,type_id,balance_paise) SELECT id,?,? FROM customers WHERE user_id=?");
    s->setInt(1,static_cast<int>(t)); s->setInt64(2,opening.paise()); s->setInt64(3,owner);
    if(s->executeUpdate()!=1) throw Error("Customer not found.");
    return lastId();
}
void MySqlStore::save(const Account& a) {
    if(!active_) throw Error("Account update requires a transaction.");
    auto s=prepare(*connection_,"UPDATE accounts SET balance_paise=?,frozen=? WHERE id=?");
    s->setInt64(1,a.balance().paise()); s->setBoolean(2,a.frozen()); s->setInt64(3,a.id()); s->executeUpdate();
}
Id MySqlStore::record(const Transaction& t) {
    auto s=prepare(*connection_,"INSERT INTO transactions(actor_user_id,source_account_id,destination_account_id,kind,amount_paise) VALUES(?,?,?,?,?)");
    s->setInt64(1,t.actor());
    if(t.source()) s->setInt64(2,t.source()); else s->setNull(2,sql::DataType::BIGINT);
    if(t.destination()) s->setInt64(3,t.destination()); else s->setNull(3,sql::DataType::BIGINT);
    s->setString(4,typeName(t.type())); s->setInt64(5,t.amount().paise()); s->executeUpdate(); return lastId();
}
std::vector<Transaction> MySqlStore::history(Id owner) {
    auto s=prepare(*connection_,"SELECT t.id,t.actor_user_id,t.source_account_id,t.destination_account_id,t.kind,t.amount_paise,t.created_at FROM transactions t WHERE ?=0 OR EXISTS (SELECT 1 FROM accounts a JOIN customers c ON c.id=a.customer_id WHERE c.user_id=? AND (a.id=t.source_account_id OR a.id=t.destination_account_id)) ORDER BY t.id DESC LIMIT 100");
    s->setInt64(1,owner); s->setInt64(2,owner); Rows r(s->executeQuery()); std::vector<Transaction> result;
    while(r->next()) { std::string kind=r->getString(5); auto type=kind=="DEPOSIT"?TransactionType::Deposit:kind=="WITHDRAWAL"?TransactionType::Withdrawal:TransactionType::Transfer;
        result.emplace_back(r->getInt64(1),r->getInt64(2),r->getInt64(3),r->getInt64(4),type,Money(r->getInt64(6)),r->getString(7)); }
    return result;
}
Argon2Hasher::Argon2Hasher() { if(sodium_init()<0) throw Error("Password security initialization failed."); }
std::string Argon2Hasher::hash(const std::string& p) {
    char output[crypto_pwhash_STRBYTES];
    if(crypto_pwhash_str_alg(output,p.data(),p.size(),crypto_pwhash_OPSLIMIT_INTERACTIVE,crypto_pwhash_MEMLIMIT_INTERACTIVE,crypto_pwhash_ALG_ARGON2ID13)!=0) throw Error("Unable to hash password.");
    return output;
}
bool Argon2Hasher::verify(const std::string& p,const std::string& h) { return p.size()<=128 && crypto_pwhash_str_verify(h.c_str(),p.data(),p.size())==0; }
void initializeDemo(MySqlStore& store,PasswordHasher& hasher) {
    auto admin=env("BANK_DEMO_ADMIN_PASSWORD"), customer=env("BANK_DEMO_CUSTOMER_PASSWORD");
    if(admin.size()<12 || admin.size()>128 || customer.size()<12 || customer.size()>128 || admin==customer) throw Error("Use distinct demo passwords of 12-128 characters.");
    auto ah=hasher.hash(admin), ch=hasher.hash(customer); TransactionGuard guard(store);
    store.addUser("demo_admin",ah,Role::Admin,"");
    store.addUser("demo_customer",ch,Role::Customer,"Avery Example"); guard.commit();
}
}
