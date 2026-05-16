#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::security {
enum class Capability : uint32_t {
	Inspect = 1u << 0,
	FileWrite = 1u << 1,
	DeviceWrite = 1u << 2,
	LogWrite = 1u << 3,
	TaskManage = 1u << 4,
	UserSwitch = 1u << 5,
	SystemAdmin = 1u << 6,
};

void initialize();
uint32_t base_mask();
uint32_t current_mask();
bool has(Capability capability);
bool require(Capability capability, std::string_view action, std::string_view target);
bool drop(Capability capability);
void reset();
bool switch_user(std::string_view name);
uint32_t allow_count();
uint32_t deny_count();
std::string_view last_decision();
std::string_view last_action();
std::string_view last_target();
std::string_view name(Capability capability);
bool parse_capability(std::string_view name, Capability& capability);
uint32_t capability_count();
Capability capability_at(uint32_t index);
}
