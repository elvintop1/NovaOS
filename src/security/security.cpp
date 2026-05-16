#include "quantos/security.hpp"
#include "quantos/log.hpp"
#include "quantos/user.hpp"

#include <array>

namespace quantos::security {
namespace {
struct CapabilityDescriptor {
	Capability capability;
	std::string_view name;
};

constexpr std::array<CapabilityDescriptor, 7> kCapabilities {{
	{Capability::Inspect, "inspect"},
	{Capability::FileWrite, "file-write"},
	{Capability::DeviceWrite, "device-write"},
	{Capability::LogWrite, "log-write"},
	{Capability::TaskManage, "task-manage"},
	{Capability::UserSwitch, "user-switch"},
	{Capability::SystemAdmin, "system-admin"},
}};

uint32_t effective_mask = 0;
uint32_t tracked_uid = 0xFFFFFFFFu;
uint32_t allowed = 0;
uint32_t denied = 0;
char last_action_buffer[32] {};
char last_target_buffer[64] {};
std::string_view last_result = "none";

uint32_t bit(Capability capability)
{
	return static_cast<uint32_t>(capability);
}

uint32_t all_mask()
{
	uint32_t mask = 0;
	for (const auto& capability : kCapabilities) {
		mask |= bit(capability.capability);
	}
	return mask;
}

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

uint32_t base_mask_for_current_user()
{
	if (user::is_root()) {
		return all_mask();
	}
	if (user::uid() == 1000) {
		return bit(Capability::Inspect)
			| bit(Capability::FileWrite)
			| bit(Capability::DeviceWrite)
			| bit(Capability::LogWrite);
	}

	return bit(Capability::Inspect)
		| bit(Capability::FileWrite)
		| bit(Capability::DeviceWrite);
}

void refresh_if_user_changed()
{
	if (tracked_uid == user::uid()) {
		return;
	}

	tracked_uid = user::uid();
	effective_mask = base_mask_for_current_user();
}

void audit(bool ok, Capability capability, std::string_view action, std::string_view target)
{
	copy_text(last_action_buffer, sizeof(last_action_buffer), action);
	copy_text(last_target_buffer, sizeof(last_target_buffer), target);
	last_result = ok ? "allow" : "deny";

	if (ok) {
		++allowed;
	} else {
		++denied;
	}

	log::write(ok ? log::Level::Info : log::Level::Warn, ok ? "audit allow" : "audit deny");
	log::write(log::Level::Debug, name(capability));
	log::write(log::Level::Debug, action);
	log::write(log::Level::Debug, target);
}
}

void initialize()
{
	tracked_uid = user::uid();
	effective_mask = base_mask_for_current_user();
	allowed = 0;
	denied = 0;
	last_action_buffer[0] = '\0';
	last_target_buffer[0] = '\0';
	last_result = "none";
}

uint32_t base_mask()
{
	return base_mask_for_current_user();
}

uint32_t current_mask()
{
	refresh_if_user_changed();
	return effective_mask;
}

bool has(Capability capability)
{
	refresh_if_user_changed();
	return (effective_mask & bit(capability)) != 0;
}

bool require(Capability capability, std::string_view action, std::string_view target)
{
	const bool ok = has(capability);
	audit(ok, capability, action, target);
	return ok;
}

bool drop(Capability capability)
{
	refresh_if_user_changed();
	if ((effective_mask & bit(capability)) == 0) {
		return false;
	}

	effective_mask &= ~bit(capability);
	audit(true, capability, "cap.drop", name(capability));
	return true;
}

void reset()
{
	refresh_if_user_changed();
	effective_mask = base_mask_for_current_user();
	log::info("security capabilities reset");
}

bool switch_user(std::string_view user_name)
{
	if (!require(Capability::UserSwitch, "user.switch", user_name)) {
		return false;
	}
	if (!user::login(user_name)) {
		return false;
	}
	tracked_uid = user::uid();
	effective_mask = base_mask_for_current_user();
	log::info("security session user switched");
	return true;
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

std::string_view name(Capability capability)
{
	for (const auto& descriptor : kCapabilities) {
		if (descriptor.capability == capability) {
			return descriptor.name;
		}
	}
	return "unknown";
}

bool parse_capability(std::string_view cap_name, Capability& capability)
{
	for (const auto& descriptor : kCapabilities) {
		if (descriptor.name == cap_name) {
			capability = descriptor.capability;
			return true;
		}
	}
	return false;
}

uint32_t capability_count()
{
	return kCapabilities.size();
}

Capability capability_at(uint32_t index)
{
	if (index >= kCapabilities.size()) {
		return Capability::Inspect;
	}
	return kCapabilities[index].capability;
}
}
