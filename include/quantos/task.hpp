#pragma once

#include <stdint.h>
#include <string_view>

namespace quantos::task {
constexpr uint32_t kIdlePriority = 0;
constexpr uint32_t kDefaultPriority = 10;
constexpr uint32_t kMaxPriority = 31;

enum class State : uint8_t {
	Unused,
	Ready,
	Running,
	Sleeping,
	Stopped,
};

enum class Program : uint8_t {
	Idle,
	Counter,
	Clock,
	Checksum,
	Io,
};

struct Task {
	uint32_t pid;
	uint32_t parent_pid;
	uint32_t uid;
	uint32_t gid;
	State state;
	Program program;
	uint8_t priority;
	bool system;
	bool threaded;
	bool stop_requested;
	char name[16];
	uint32_t* stack_pointer;
	void* stack_base;
	uint32_t stack_bytes;
	uint32_t cpu_ticks;
	uint32_t sleep_until_tick;
	uint32_t runtime_limit_ticks;
	uint32_t work_units;
	uint32_t events;
	uint32_t switches;
	uint32_t exit_code;
	uint32_t checksum;
};

struct SpawnResult {
	bool ok;
	uint32_t pid;
	std::string_view message;
};

void initialize(uint32_t timer_frequency_hz);
void on_tick(uint32_t tick);
void yield();
SpawnResult spawn(std::string_view program, uint32_t runtime_seconds);
bool kill(uint32_t pid);
bool sleep(uint32_t pid, uint32_t seconds);
bool set_priority(uint32_t pid, uint32_t priority);
uint32_t priority(uint32_t pid);
uint32_t reap_stopped();
const Task* find(uint32_t pid);
const Task* task_at(uint32_t index);
uint32_t max_tasks();
uint32_t task_count();
uint32_t task_count_for_uid(uint32_t uid);
uint32_t runnable_count();
uint32_t current_pid();
uint32_t context_switches();
uint32_t timer_frequency();
std::string_view state_name(State state);
std::string_view program_name(Program program);
}
