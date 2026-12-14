#include "presentation/cli.hpp"
#include <iostream>
#include <limits>
#include <termios.h>
#include <unistd.h>
namespace bank {
namespace {
struct EndInput {};
std::string input(const std::string& prompt, bool secret=false) {
    std::cout << prompt << std::flush;
    struct EchoGuard {
        termios old{}; bool changed=false;
        explicit EchoGuard(bool secret) { if(secret && isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO,&old)==0) { auto hidden=old; hidden.c_lflag &= ~ECHO; changed=tcsetattr(STDIN_FILENO,TCSANOW,&hidden)==0; } }
        ~EchoGuard() { if(changed) { tcsetattr(STDIN_FILENO,TCSANOW,&old); std::cout << '\n'; } }
    } guard(secret);
    std::string value; if(!std::getline(std::cin,value)) throw EndInput{}; return value;
}
Id accountId(const std::string& prompt="Account number: ") {
    auto s=input(prompt); if(s.empty()) throw Error("Invalid account number."); Id id=0;
    for(char c:s) { if(c<'0'||c>'9'||id>(INT64_MAX-(c-'0'))/10) throw Error("Invalid account number."); id=id*10+c-'0'; }
    if(id<=0) throw Error("Invalid account number."); return id;
}
bool confirmed() { return input("Confirm transaction [yes/no]: ")=="yes"; }
void displayAccounts(const std::vector<std::unique_ptr<Account>>& accounts) {
    std::cout << "\nACCOUNT | OWNER USER | TYPE | BALANCE | STATUS\n";
    for(const auto& a:accounts) std::cout << a->id() << " | " << a->owner() << " | " << (a->type()==AccountType::Savings?"Savings":"Current") << " | " << a->balance().format() << " | " << (a->frozen()?"FROZEN":"ACTIVE") << '\n';
    if(accounts.empty()) std::cout << "No accounts.\n";
}
void displayHistory(const std::vector<Transaction>& transactions) {
    std::cout << "\nLatest 100 records: REF | TYPE | FROM | TO | AMOUNT | DATABASE TIME\n";
    for(const auto& t:transactions) std::cout << "TX-" << t.id() << " | " << typeName(t.type()) << " | " << t.source() << " | " << t.destination() << " | " << t.amount().format() << " | " << t.timestamp() << '\n';
    if(transactions.empty()) std::cout << "No transactions.\n";
}
}
void runCli(AuthService& auth,AccountService& accounts,BankingService& banking,AdminService& admin,Session& session) {
    std::cout << "\n=== BankCLI: Modular Command-Line Banking System ===\nEducational simulation | amounts in INR\n";
    try { for(;;) { try {
        if(!session.loggedIn()) {
            std::cout << "\n1 Register customer\n2 Login (customer/admin)\n0 Exit\n"; auto choice=input("> ");
            if(choice=="0") break;
            if(choice=="1") { auto u=input("Username: "); auto n=input("Full name: "); auto p=input("Password (12-128 characters): ",true); auth.registerCustomer(u,p,n); std::cout << "Registration successful. Please log in.\n"; }
            else if(choice=="2") { auto u=input("Username: "); auto p=input("Password: ",true); auth.login(u,p); std::cout << "Login successful.\n"; }
            else std::cout << "Choose a menu option.\n";
        } else if(session.user().role==Role::Customer) {
            std::cout << "\nCUSTOMER | " << session.user().username << "\n1 Open account\n2 Accounts and balances\n3 Deposit\n4 Withdraw\n5 Transfer\n6 Transaction history\n0 Logout\n";
            auto choice=input("> ");
            if(choice=="0") { session.logout(); continue; }
            if(choice=="1") {
                auto t=input("Type [1 Savings / 2 Current]: "); if(t!="1" && t!="2") throw Error("Invalid account type.");
                auto opening=Money::parse(input("Opening cash deposit (INR): "));
                if(confirmed()) { auto id=accounts.open(t=="1"?AccountType::Savings:AccountType::Current,opening); std::cout << "Account created: " << id << '\n'; }
            } else if(choice=="2") displayAccounts(accounts.list());
            else if(choice=="3" || choice=="4" || choice=="5") {
                auto id=accountId(); Id destination=0; if(choice=="5") destination=accountId("Destination account: ");
                auto amount=Money::parse(input("Amount (INR): "));
                if(confirmed()) { auto ref=choice=="3"?banking.deposit(id,amount):choice=="4"?banking.withdraw(id,amount):banking.transfer(id,destination,amount); std::cout << "Success. Reference TX-" << ref << '\n'; }
            } else if(choice=="6") displayHistory(banking.history());
            else std::cout << "Choose a menu option.\n";
        } else {
            std::cout << "\nADMINISTRATOR\n1 Customers\n2 All accounts\n3 Freeze account\n4 Unfreeze account\n5 Transaction records\n0 Logout\n";
            auto choice=input("> ");
            if(choice=="0") session.logout();
            else if(choice=="1") { for(const auto& c:admin.customers()) std::cout << c.id << " | user " << c.userId << " | " << c.name << '\n'; }
            else if(choice=="2") displayAccounts(admin.accounts());
            else if(choice=="3"||choice=="4") { auto id=accountId(); if(confirmed()) { admin.freeze(id,choice=="3"); std::cout << "Account status updated.\n"; } }
            else if(choice=="5") displayHistory(admin.history());
            else std::cout << "Choose a menu option.\n";
        }
    } catch(const Error& e) { std::cout << "Error: " << e.what() << '\n'; }
      catch(const std::exception&) { std::cout << "Database operation failed. No success was confirmed; check history before retrying.\n"; }
    } } catch(const EndInput&) { session.logout(); }
    std::cout << "Goodbye.\n";
}
}
