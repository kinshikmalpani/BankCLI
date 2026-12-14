#pragma once
#include "application/services.hpp"
namespace bank {
void runCli(AuthService& auth, AccountService& accounts, BankingService& banking, AdminService& admin, Session& session);
}
