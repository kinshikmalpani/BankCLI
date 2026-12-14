#include "application/services.hpp"
#include "infrastructure/mysql.hpp"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <thread>

using namespace bank;
namespace {
int passed=0,failed=0;
void check(bool value) { if(!value) throw std::runtime_error("Assertion failed"); }
template<class F> void rejects(F f) { bool caught=false; try { f(); } catch(const Error&) { caught=true; } check(caught); }
void test(const char* name,const std::function<void()>& f) {
    try { f(); ++passed; std::cout << "PASS " << name << '\n'; }
    catch(...) { ++failed; std::cout << "FAIL " << name << " (exception or assertion; sensitive details suppressed)\n"; }
}
void unitTests() {
    test("money exact parsing and formatting",[]{check(Money::parse("123.45").paise()==12345); check(Money::parse("0.1").paise()==10); check(Money(-501).format()=="INR -5.01"); check(Money(INT64_MIN).format()=="INR -92233720368547758.08");});
    test("invalid and nonpositive amounts",[]{for(auto s:{"","-1","+1"," 2","1.",".5","1.234","1e3","nan","1.2.3","92233720368547758.08"}) rejects([&]{Money::parse(s);}); rejects([]{Money(0).requirePositive();}); rejects([]{Money(-1).requirePositive();});});
    test("checked arithmetic at signed limits",[]{rejects([]{Money(INT64_MAX).add(Money(1));}); rejects([]{Money(INT64_MIN).subtract(Money(1));}); rejects([]{Money(0).subtract(Money(INT64_MIN));}); check(Money(INT64_MAX).subtract(Money(INT64_MAX)).paise()==0);});
    test("savings polymorphic minimum",[]{auto a=makeAccount(AccountType::Savings,1,1,Money(60000),false,Policy{}); a->withdraw(Money(10000)); check(a->balance().paise()==50000); rejects([&]{a->withdraw(Money(1));}); a->deposit(Money(1)); check(a->balance().paise()==50001);});
    test("current polymorphic overdraft",[]{auto a=makeAccount(AccountType::Current,1,1,Money(0),false,Policy{}); a->withdraw(Money(1000000)); check(a->balance().paise()==-1000000); rejects([&]{a->withdraw(Money(1));}); a->deposit(Money(1000000)); check(a->balance().paise()==0);});
    test("frozen balances and overflow remain unchanged",[]{auto a=makeAccount(AccountType::Current,1,1,Money(INT64_MAX),false,Policy{}); rejects([&]{a->deposit(Money(1));}); check(a->balance().paise()==INT64_MAX); a->setFrozen(true); rejects([&]{a->deposit(Money(1));}); rejects([&]{a->withdraw(Money(1));});});
    test("transaction invariants and configurable policy",[]{rejects([]{Transaction(0,1,2,2,TransactionType::Transfer,Money(1));}); rejects([]{Transaction(0,1,1,2,TransactionType::Deposit,Money(1));}); auto a=makeAccount(AccountType::Savings,1,1,Money(100),false,Policy{Money(10),Money(0)}); a->withdraw(Money(90)); rejects([&]{a->withdraw(Money(1));});});
    test("Argon2id salted password verification",[]{Argon2Hasher h; auto a=h.hash("test-password-only"), b=h.hash("test-password-only"); check(a!=b); check(a.find("$argon2id$")==0); check(h.verify("test-password-only",a)); check(!h.verify("wrong-password",a));});
}
struct Fixture {
    DatabaseConfig config=DatabaseConfig::environment(); MySqlStore store{config}; Argon2Hasher hasher; Session session,adminSession;
    AuthService auth{store,store,hasher,session}, adminAuth{store,store,hasher,adminSession};
    AccountService accounts{store,store,store,session}; BankingService banking{store,store,store,session};
    AdminService admin{store,store,store,store,adminSession};
    std::string name="test_"+std::to_string(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    std::string password="test-only-strong-password"; Id owner=0;
    Fixture() {
        auth.registerCustomer(name,password,"Fictional Test Customer"); auth.login(name,password); owner=session.user().id;
        TransactionGuard guard(store); store.addUser(name+"_admin",hasher.hash(password),Role::Admin,""); guard.commit(); adminAuth.login(name+"_admin",password);
    }
    Id current(Money opening=Money(0)) { return accounts.open(AccountType::Current,opening); }
    Id savings(Money opening=Money(100000)) { return accounts.open(AccountType::Savings,opening); }
    std::int64_t balance(Id id) { return store.account(id,false)->balance().paise(); }
};
// Test-only decorator inserts a real database record, then simulates failure before commit.
struct FailAfterRecord final : TransactionRepository {
    TransactionRepository& real;
    explicit FailAfterRecord(TransactionRepository& r):real(r){}
    Id record(const Transaction& t) override { real.record(t); throw Error("Injected pre-commit failure"); }
    std::vector<Transaction> history(Id owner) override { return real.history(owner); }
};
void integrationTests() {
    Fixture f;
    test("registration duplicate and invalid login",[&]{rejects([&]{f.auth.registerCustomer(f.name,f.password,"Duplicate");}); rejects([&]{f.auth.login(f.name,"wrong");}); check(!f.session.loggedIn()); f.auth.login(f.name,f.password); check(f.session.user().id==f.owner);});
    test("account creation deposit withdrawal and opening record",[&]{auto id=f.savings(); auto before=f.banking.history().size(); f.banking.deposit(id,Money(5000)); f.banking.withdraw(id,Money(10000)); check(f.balance(id)==95000); check(f.banking.history().size()==before+2); rejects([&]{f.accounts.open(AccountType::Savings,Money(49999));}); rejects([&]{f.banking.withdraw(id,Money(45001));}); check(f.balance(id)==95000);});
    test("successful transfer preserves total with one record",[&]{auto a=f.savings(),b=f.current(); auto count=f.banking.history().size(); auto ref=f.banking.transfer(a,b,Money(20000)); check(ref>0); check(f.balance(a)==80000 && f.balance(b)==20000); check(f.banking.history().size()==count+1);});
    test("invalid endpoints amounts and overdraft rejected",[&]{auto a=f.current(); rejects([&]{f.banking.transfer(a,a,Money(1));}); rejects([&]{f.banking.transfer(a,INT64_MAX,Money(1));}); rejects([&]{f.banking.deposit(a,Money(0));}); rejects([&]{f.banking.withdraw(a,Money(-1));}); f.banking.withdraw(a,Money(1000000)); rejects([&]{f.banking.withdraw(a,Money(1));}); check(f.balance(a)==-1000000);});
    test("ownership enforced and recipient sees incoming transfer",[&]{auto a=f.savings(); Session other; AuthService auth(f.store,f.store,f.hasher,other); auth.registerCustomer(f.name+"_other",f.password,"Another Fictional Customer"); auth.login(f.name+"_other",f.password); AccountService accounts(f.store,f.store,f.store,other); BankingService banking(f.store,f.store,f.store,other); auto b=accounts.open(AccountType::Current,Money(0)); rejects([&]{banking.withdraw(a,Money(1));}); rejects([&]{banking.deposit(a,Money(1));}); rejects([&]{banking.transfer(a,b,Money(1));}); check(accounts.list().size()==1); check(banking.history().empty()); f.banking.transfer(a,b,Money(100)); check(banking.history().size()==1);});
    test("frozen sender and receiver rollback and unfreeze",[&]{auto a=f.savings(),b=f.current(); f.admin.freeze(b,true); rejects([&]{f.banking.transfer(a,b,Money(100));}); check(f.balance(a)==100000); rejects([&]{f.banking.deposit(b,Money(1));}); rejects([&]{f.banking.withdraw(b,Money(1));}); f.admin.freeze(a,true); rejects([&]{f.banking.transfer(a,b,Money(100));}); f.admin.freeze(a,false); f.admin.freeze(b,false); f.banking.transfer(a,b,Money(100)); check(f.balance(b)==100);});
    test("real SQL rollback after both balances and record written",[&]{auto a=f.savings(),b=f.current(); auto count=f.banking.history().size(); FailAfterRecord failure(f.store); BankingService banking(f.store,failure,f.store,f.session); rejects([&]{banking.transfer(a,b,Money(500));}); check(f.balance(a)==100000 && f.balance(b)==0); check(f.banking.history().size()==count); f.banking.transfer(a,b,Money(500)); check(f.balance(b)==500);});
    test("concurrent withdrawals serialize without lost updates",[&]{auto id=f.savings(); std::atomic<int> success{0},rejected{0},errors{0}; std::promise<void> start; auto gate=start.get_future().share();
        auto worker=[&]{try { MySqlStore s(f.config); Session session; AuthService auth(s,s,f.hasher,session); auth.login(f.name,f.password); BankingService b(s,s,s,session); gate.wait(); try { b.withdraw(id,Money(40000)); ++success; } catch(const Error&) { ++rejected; } } catch(...) { ++errors; }};
        std::thread a(worker),b(worker); start.set_value(); a.join(); b.join(); check(success==1 && rejected==1 && errors==0 && f.balance(id)==60000);});
    test("new connection reads persistent balances and history",[&]{auto a=f.current(Money(100)); f.banking.deposit(a,Money(200)); MySqlStore reopened(f.config); check(reopened.account(a,false)->balance().paise()==300); check(!reopened.history(f.owner).empty());});
    test("SQL input remains data and cannot bypass authentication",[&]{check(!f.store.findUser("' OR 1=1 -- ")); auto literal="O'Brien; DROP TABLE users; --"; f.auth.registerCustomer(f.name+"_literal",f.password,literal); bool found=false; for(auto c:f.store.customers()) if(c.name==literal) found=true; check(found); check(f.store.findUser(f.name).has_value());});
    test("service roles logout and administration enforced",[&]{AdminService denied(f.store,f.store,f.store,f.store,f.session); rejects([&]{denied.accounts();}); rejects([&]{denied.freeze(1,true);}); check(!f.admin.customers().empty()); check(!f.admin.accounts().empty()); check(!f.admin.history().empty()); BankingService adminBank(f.store,f.store,f.store,f.adminSession); rejects([&]{adminBank.deposit(1,Money(1));}); f.session.logout(); rejects([&]{f.accounts.list();}); rejects([&]{f.banking.history();}); f.auth.login(f.name,f.password);});
    test("opposing transfers use consistent row lock ordering",[&]{auto x=f.current(Money(10000)),y=f.current(Money(10000)); std::atomic<int> errors{0}; std::promise<void> start; auto gate=start.get_future().share();
        auto worker=[&](Id from,Id to){try { MySqlStore s(f.config); Session session; AuthService auth(s,s,f.hasher,session); auth.login(f.name,f.password); BankingService b(s,s,s,session); gate.wait(); for(int i=0;i<10;++i) b.transfer(from,to,Money(100)); } catch(...) { ++errors; }};
        std::thread a(worker,x,y),b(worker,y,x); start.set_value(); a.join(); b.join(); check(errors==0); check(f.balance(x)==10000 && f.balance(y)==10000);});
}
}
int main(int argc,char**) {
    if(argc>1) {
        const char* db=std::getenv("BANK_DB_NAME");
        if(!db || std::string(db).size()<5 || std::string(db).substr(std::string(db).size()-5)!="_test") { std::cout << "SKIP: set BANK_DB_NAME to a dedicated database ending in _test.\n"; return 77; }
        try { integrationTests(); } catch(...) { std::cerr << "Integration fixture failed: check MySQL credentials, schema and seed.\n"; return 1; }
    } else unitTests();
    std::cout << passed << " passed, " << failed << " failed\n"; return failed?1:0;
}
