#include "quantos/resource.hpp"
#include "quantos/log.hpp"
#include "quantos/security.hpp"

#include <array>
#include <stddef.h>

namespace quantos::resource {
namespace {
constexpr uint32_t kUnlimited = 0xFFFFFFFFu;

struct LimitSlot {
	uint32_t uid;
	Limits limits;
};

std::array<LimitSlot, 3> limit_slots {{
	{0, {kUnlimited, kUnlimited, kUnlimited, kUnlimited}},
	{1000, {8, 6, 4096, 4}},
	{65534, {3, 2, 128, 1}},
}};

uint32_t allowed = 0;
uint32_t denied = 0;
char last_action_buffer[32] {};
char last_target_buffer[64] {};
std::string_view last_result = "none";

void copy_text(char* output, uint32_t capacity, std::string_view text)
{
	if (capacity == 0) {
		return;
	}

	uint32_t count = static_cast<uint32_t>(text.size());
	if (count >= capacity) {
		count = capacity - 1;
	}

	for (uint32_t i = 0; i < count; ++i) {
		output[i] = text[i];
	}
	output[count] = '\0';
}

size_t bounded_length(const char* text, size_t max_length)
{
	size_t length = 0;
	while (length < max_length && text[length] != '\0') {
		++length;
	}
	return length;
}

Limits default_limits_for_uid(uint32_t uid)
{
	if (uid == 0) {
		return {kUnlimited, kUnlimited, kUnlimited, kUnlimited};
	}
	if (uid == 1000) {
		return {8, 6, 4096, 4};
	}
	if (uid == 65534) {
		return {3, 2, 128, 1};
	}
	return {4, 2, 512, 1};
}

LimitSlot* slot_for_uid(uint32_t uid)
{
	for (auto& slot : limit_slots) {
		if (slot.uid == uid) {
			return &slot;
		}
	}
	return nullptr;
}

void audit(bool ok, Kind kind, std::string_view action, std::string_view target)
{
	copy_text(last_action_buffer, sizeof(last_action_buffer), action);
	copy_text(last_target_buffer, sizeof(last_target_buffer), target);
	last_result = ok ? "allow" : "deny";

	if (ok) {
		++allowed;
	} else {
		++denied;
	}

	log::write(ok ? log::Level::Info : log::Level::Warn, ok ? "resource allow" : "resource deny");
	log::write(log::Level::Debug, name(kind));
	log::write(log::Level::Debug, action);
	log::write(log::Level::Debug, target);
}
}

void initialize()
{
	limit_slots = {{
		{0, {kUnlimited, kUnlimited, kUnlimited, kUnlimited}},
		{1000, {8, 6, 4096, 4}},
		{65534, {3, 2, 128, 1}},
	}};
	allowed = 0;
	denied = 0;
	last_action_buffer[0] = '\0';
	last_target_buffer[0] = '\0';
	last_result = "none";
}

Limits limits_for_uid(uint32_t uid)
{
	const LimitSlot* slot = slot_for_uid(uid);
	return slot == nullptr ? default_limits_for_uid(uid) : slot->limits;
}

bool set_limit(uint32_t uid, Kind kind, uint32_t value)
{
	if (!security::require(security::Capability::SystemAdmin, "resource.set", name(kind))) {
		return false;
	}

	LimitSlot* slot = slot_for_uid(uid);
	if (slot == nullptr) {
		return false;
	}

	switch (kind) {
	case Kind::RamFiles:
		slot->limits.ram_files = value;
		break;
	case Kind::RamDirectories:
		slot->limits.ram_directories = value;
		break;
	case Kind::RamBytes:
		slot->limits.ram_bytes = value;
		break;
	case Kind::Tasks:
		slot->limits.tasks = value;
		break;
	}

	audit(true, kind, "resource.set", name(kind));
	return true;
}

bool allow(Kind kind, uint32_t uid, uint32_t proposed, std::string_view action, std::string_view target)
{
	const uint32_t limit = limit_value(limits_for_uid(uid), kind);
	const bool ok = limit == kUnlimited || proposed <= limit;
	audit(ok, kind, action, target);
	return ok;
}

uint32_t limit_value(const Limits& limits, Kind kind)
{
	switch (kind) {
	case Kind::RamFiles:
		return limits.ram_files;
	case Kind::RamDirectories:
		return limits.ram_directories;
	case Kind::RamBytes:
		return limits.ram_bytes;
	case Kind::Tasks:
		return limits.tasks;
	}
	return 0;
}

std::string_view name(Kind kind)
{
	switch (kind) {
	case Kind::RamFiles:
		return "ram-files";
	case Kind::RamDirectories:
		return "ram-dirs";
	case Kind::RamBytes:
		return "ram-bytes";
	case Kind::Tasks:
		return "tasks";
	}
	return "unknown";
}

bool parse_kind(std::string_view text, Kind& kind)
{
	if (text == "ram-files" || text == "files") {
		kind = Kind::RamFiles;
		return true;
	}
	if (text == "ram-dirs" || text == "ram-directories" || text == "dirs") {
		kind = Kind::RamDirectories;
		return true;
	}
	if (text == "ram-bytes" || text == "bytes") {
		kind = Kind::RamBytes;
		return true;
	}
	if (text == "tasks" || text == "task") {
		kind = Kind::Tasks;
		return true;
	}
	return false;
}

uint32_t allow_count()
{
	return allowed;
}

uint32_t deny_count()
{
	return denied;
}

std::string_view last_decision()
{
	return last_result;
}

std::string_view last_action()
{
	return {last_action_buffer, bounded_length(last_action_buffer, sizeof(last_action_buffer))};
}

std::string_view last_target()
{
	return {last_target_buffer, bounded_length(last_target_buffer, sizeof(last_target_buffer))};
}
}
