#include "infrastructure/mysql.hpp"
#include "presentation/cli.hpp"
#include <iostream>
int main(int argc,char** argv) {
    try {
        if(argc>2 || (argc==2 && std::string(argv[1])!="--init-demo")) { std::cerr << "Usage: bankcli [--init-demo]\n"; return 2; }
        bank::MySqlStore store(bank::DatabaseConfig::environment()); bank::Argon2Hasher hasher;
        if(argc==2) { bank::initializeDemo(store,hasher); std::cout << "Created demo_admin and demo_customer. Passwords came from your environment.\n"; return 0; }
        bank::Session session; bank::AuthService auth(store,store,hasher,session);
        bank::AccountService accounts(store,store,store,session); bank::BankingService banking(store,store,store,session); bank::AdminService admin(store,store,store,store,session);
        bank::runCli(auth,accounts,banking,admin,session); return 0;
    } catch(const bank::Error& e) { std::cerr << "Error: " << e.what() << '\n'; }
      catch(const std::exception&) { std::cerr << "Database operation failed. Check service availability and schema configuration.\n"; }
    return 1;
}
