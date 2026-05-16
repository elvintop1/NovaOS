#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::resource {
enum class Kind : uint8_t {
	RamFiles,
	RamDirectories,
	RamBytes,
	Tasks,
};

struct Limits {
	uint32_t ram_files;
	uint32_t ram_directories;
	uint32_t ram_bytes;
	uint32_t tasks;
};

void initialize();
Limits limits_for_uid(uint32_t uid);
bool set_limit(uint32_t uid, Kind kind, uint32_t value);
bool allow(Kind kind, uint32_t uid, uint32_t proposed, std::string_view action, std::string_view target);
uint32_t limit_value(const Limits& limits, Kind kind);
std::string_view name(Kind kind);
bool parse_kind(std::string_view text, Kind& kind);
uint32_t allow_count();
uint32_t deny_count();
std::string_view last_decision();
std::string_view last_action();
std::string_view last_target();
}
