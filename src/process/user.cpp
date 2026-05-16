#include "quantos/user.hpp"

#include <array>

namespace quantos::user {
namespace {
constexpr std::array<Account, 3> accounts {{
	{"root", 0, 0, "", true},
	{"user", 1000, 1000, "home/user", false},
	{"guest", 65534, 65534, "tmp/guest", false},
}};

uint32_t current_index = 0;
}

void initialize()
{
	current_index = 0;
}

const Account& current()
{
	return accounts[current_index];
}

bool login(std::string_view name)
{
	for (uint32_t i = 0; i < accounts.size(); ++i) {
		if (accounts[i].name == name) {
			current_index = i;
			return true;
		}
	}
	return false;
}

const Account* account_at(uint32_t index)
{
	if (index >= accounts.size()) {
		return nullptr;
	}
	return &accounts[index];
}

const Account* find(std::string_view name)
{
	for (const auto& account : accounts) {
		if (account.name == name) {
			return &account;
		}
	}
	return nullptr;
}

const Account* find_uid(uint32_t uid_value)
{
	for (const auto& account : accounts) {
		if (account.uid == uid_value) {
			return &account;
		}
	}
	return nullptr;
}

uint32_t account_count()
{
	return accounts.size();
}

uint32_t uid()
{
	return current().uid;
}

uint32_t gid()
{
	return current().gid;
}

bool is_root()
{
	return uid() == 0;
}

std::string_view name_for_uid(uint32_t uid_value)
{
	const Account* account = find_uid(uid_value);
	return account == nullptr ? "unknown" : account->name;
}

std::string_view name_for_gid(uint32_t gid_value)
{
	for (const auto& account : accounts) {
		if (account.gid == gid_value) {
			return account.name;
		}
	}
	return "unknown";
}
}
