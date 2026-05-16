#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::user {
struct Account {
	std::string_view name;
	uint32_t uid;
	uint32_t gid;
	std::string_view home;
	bool administrator;
};

void initialize();
const Account& current();
bool login(std::string_view name);
const Account* account_at(uint32_t index);
const Account* find(std::string_view name);
const Account* find_uid(uint32_t uid);
uint32_t account_count();
uint32_t uid();
uint32_t gid();
bool is_root();
std::string_view name_for_uid(uint32_t uid);
std::string_view name_for_gid(uint32_t gid);
}
