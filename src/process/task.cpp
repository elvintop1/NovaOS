#include "quantos/task.hpp"
#include "quantos/memory.hpp"
#include "quantos/resource.hpp"
#include "quantos/user.hpp"

#include <array>
#include <stddef.h>

namespace quantos::task {
namespace {
constexpr uint32_t kMaxTasks = 16;
constexpr uint32_t kIdlePid = 1;
constexpr uint32_t kQuantumTicks = 5;
constexpr uint32_t kStackBytes = 8 * 1024;

std::array<Task, kMaxTasks> tasks {};
uint32_t next_pid = kIdlePid;
uint32_t current_index = 0;
uint32_t scheduler_tick = 0;
uint32_t timer_hz = 100;
uint32_t slice_ticks = 0;
uint32_t switches = 0;

extern "C" void quantos_context_switch(uint32_t** old_stack, uint32_t* new_stack);
extern "C" void task_thread_entry();

uintptr_t align_down(uintptr_t value, uintptr_t alignment)
{
	return value & ~(alignment - 1u);
}

void copy_name(Task& task, std::string_view name)
{
	size_t length = name.size();
	if (length >= sizeof(task.name)) {
		length = sizeof(task.name) - 1;
	}

	for (size_t i = 0; i < length; ++i) {
		task.name[i] = name[i];
	}
	task.name[length] = '\0';
}

Task* task_slot_at(uint32_t index)
{
	if (index >= tasks.size()) {
		return nullptr;
	}
	if (tasks[index].state == State::Unused) {
		return nullptr;
	}
	return &tasks[index];
}

Task* current_task()
{
	return task_slot_at(current_index);
}

Task* free_slot()
{
	for (auto& task : tasks) {
		if (task.state == State::Unused) {
			return &task;
		}
	}
	return nullptr;
}

bool is_runnable(const Task& task)
{
	return task.state == State::Ready || task.state == State::Running;
}

bool is_thread_runnable(const Task& task)
{
	return is_runnable(task) && task.threaded && !task.stop_requested;
}

Program parse_program(std::string_view name, bool& ok)
{
	ok = true;
	if (name == "counter" || name == "count") {
		return Program::Counter;
	}
	if (name == "clock" || name == "timer") {
		return Program::Clock;
	}
	if (name == "checksum" || name == "hash") {
		return Program::Checksum;
	}
	if (name == "io" || name == "events") {
		return Program::Io;
	}

	ok = false;
	return Program::Counter;
}

std::string_view default_name(Program program)
{
	switch (program) {
	case Program::Idle:
		return "idle";
	case Program::Counter:
		return "counter";
	case Program::Clock:
		return "clock";
	case Program::Checksum:
		return "checksum";
	case Program::Io:
		return "io-worker";
	}
	return "task";
}

uint32_t choose_next_index()
{
	uint32_t best_index = 0;
	uint32_t best_priority = 0;
	bool found = false;

	for (uint32_t offset = 1; offset <= tasks.size(); ++offset) {
		const uint32_t index = (current_index + offset) % tasks.size();
		if (index == 0) {
			continue;
		}
		const Task& candidate = tasks[index];
		if (is_thread_runnable(candidate) && candidate.state == State::Ready) {
			if (!found || candidate.priority > best_priority) {
				best_index = index;
				best_priority = candidate.priority;
				found = true;
			}
		}
	}

	if (found) {
		return best_index;
	}

	if (current_index == 0 && is_thread_runnable(tasks[current_index])) {
		return current_index;
	}

	return 0;
}

void prepare_initial_stack(Task& task)
{
	auto* stack = static_cast<uint8_t*>(memory::allocate(kStackBytes, 16));
	if (stack == nullptr) {
		task.stack_pointer = nullptr;
		task.stack_base = nullptr;
		task.stack_bytes = 0;
		return;
	}

	uintptr_t top = reinterpret_cast<uintptr_t>(stack) + kStackBytes;
	top = align_down(top, 16);
	auto* sp = reinterpret_cast<uint32_t*>(top);
	*--sp = reinterpret_cast<uint32_t>(task_thread_entry);
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;
	*--sp = 0;

	task.stack_pointer = sp;
	task.stack_base = stack;
	task.stack_bytes = kStackBytes;
	task.threaded = true;
}

void release_stack(Task& task)
{
	if (task.stack_base != nullptr) {
		memory::deallocate(task.stack_base);
	}
	task.stack_pointer = nullptr;
	task.stack_base = nullptr;
	task.stack_bytes = 0;
	task.threaded = false;
}

void wake_sleepers(uint32_t tick)
{
	for (auto& task : tasks) {
		if (task.state == State::Sleeping && tick >= task.sleep_until_tick) {
			task.state = State::Ready;
			task.sleep_until_tick = 0;
		}
	}
}

void run_current_work_unit(Task& task)
{
	switch (task.program) {
	case Program::Idle:
		++task.work_units;
		break;
	case Program::Counter:
		task.work_units += 1;
		break;
	case Program::Clock:
		if (timer_hz == 0 || task.cpu_ticks % timer_hz == 0) {
			++task.events;
		}
		break;
	case Program::Checksum:
		task.checksum = task.checksum * 1664525u + 1013904223u;
		task.work_units += task.checksum & 0xFu;
		break;
	case Program::Io:
		if ((task.work_units % 128u) == 0) {
			++task.events;
		}
		++task.work_units;
		break;
	}
}

void stop_current(uint32_t exit_code)
{
	Task* task = current_task();
	if (task == nullptr || task->system) {
		return;
	}

	task->state = State::Stopped;
	task->stop_requested = true;
	task->exit_code = exit_code;
	for (;;) {
		yield();
	}
}
}

void initialize(uint32_t timer_frequency_hz)
{
	for (auto& task : tasks) {
		task = {};
	}

	next_pid = kIdlePid;
	current_index = 0;
	scheduler_tick = 0;
	timer_hz = timer_frequency_hz == 0 ? 100 : timer_frequency_hz;
	slice_ticks = 0;
	switches = 0;

	Task& idle = tasks[0];
	idle.pid = next_pid++;
	idle.parent_pid = 0;
	idle.uid = 0;
	idle.gid = 0;
	idle.state = State::Running;
	idle.program = Program::Idle;
	idle.priority = kIdlePriority;
	idle.system = true;
	copy_name(idle, "idle");
}

void on_tick(uint32_t tick)
{
	scheduler_tick = tick;
	wake_sleepers(tick);

	Task* current = current_task();
	if (current != nullptr && current->state == State::Running) {
		++current->cpu_ticks;
		if (!current->system && current->runtime_limit_ticks != 0 && current->cpu_ticks >= current->runtime_limit_ticks) {
			current->stop_requested = true;
		}
	}

	++slice_ticks;
}

void yield()
{
	Task* previous = current_task();
	const uint32_t previous_index = current_index;
	const uint32_t next_index = choose_next_index();
	if (previous_index == next_index) {
		slice_ticks = 0;
		return;
	}

	Task* next = task_slot_at(next_index);
	if (previous == nullptr || next == nullptr || next->stack_pointer == nullptr) {
		return;
	}

	if (previous->state == State::Running) {
		previous->state = State::Ready;
	}

	current_index = next_index;
	if (next->state == State::Ready) {
		next->state = State::Running;
	}
	++switches;
	++next->switches;
	slice_ticks = 0;
	quantos_context_switch(&previous->stack_pointer, next->stack_pointer);
}

extern "C" void task_thread_entry()
{
	for (;;) {
		Task* task = current_task();
		if (task == nullptr || task->system || task->stop_requested || task->state == State::Stopped) {
			stop_current(task == nullptr ? 1 : task->exit_code);
		}

		run_current_work_unit(*task);
		if (task->stop_requested) {
			stop_current(task->exit_code);
		}
		yield();
	}
}

SpawnResult spawn(std::string_view program_name_text, uint32_t runtime_seconds)
{
	bool parsed = false;
	const Program program = parse_program(program_name_text, parsed);
	if (!parsed) {
		return {false, 0, "unknown program; try counter, clock, checksum, or io"};
	}

	Task* slot = free_slot();
	if (slot == nullptr) {
		return {false, 0, "process table is full; run reap after tasks stop"};
	}

	const uint32_t owner_uid = user::uid();
	if (!resource::allow(resource::Kind::Tasks, owner_uid, task_count_for_uid(owner_uid) + 1, "task.spawn", program_name_text)) {
		return {false, 0, "resource task limit reached"};
	}

	const uint32_t pid = next_pid++;
	if (next_pid == 0) {
		next_pid = kIdlePid + 1;
	}

	*slot = {};
	slot->pid = pid;
	slot->parent_pid = kIdlePid;
	slot->uid = owner_uid;
	slot->gid = user::gid();
	slot->state = State::Ready;
	slot->program = program;
	slot->priority = kDefaultPriority;
	slot->system = false;
	slot->runtime_limit_ticks = runtime_seconds * timer_hz;
	slot->checksum = 0x51544F53u ^ pid;
	copy_name(*slot, default_name(program));
	prepare_initial_stack(*slot);
	if (slot->stack_pointer == nullptr) {
		*slot = {};
		return {false, 0, "kernel stack allocation failed"};
	}
	return {true, pid, "started"};
}

bool kill(uint32_t pid)
{
	Task* task = nullptr;
	for (auto& candidate : tasks) {
		if (candidate.state != State::Unused && candidate.pid == pid) {
			task = &candidate;
			break;
		}
	}
	if (task == nullptr || task->system) {
		return false;
	}

	task->exit_code = 130;
	task->stop_requested = true;
	if (task->state != State::Running) {
		task->state = State::Stopped;
	}
	return true;
}

bool sleep(uint32_t pid, uint32_t seconds)
{
	Task* task = nullptr;
	for (auto& candidate : tasks) {
		if (candidate.state != State::Unused && candidate.pid == pid) {
			task = &candidate;
			break;
		}
	}
	if (task == nullptr || task->system || task->state == State::Stopped || task->stop_requested) {
		return false;
	}

	task->state = State::Sleeping;
	task->sleep_until_tick = scheduler_tick + seconds * timer_hz;
	return true;
}

bool set_priority(uint32_t pid, uint32_t priority_value)
{
	if (priority_value > kMaxPriority) {
		return false;
	}

	Task* task = nullptr;
	for (auto& candidate : tasks) {
		if (candidate.state != State::Unused && candidate.pid == pid) {
			task = &candidate;
			break;
		}
	}
	if (task == nullptr || task->system) {
		return false;
	}

	task->priority = static_cast<uint8_t>(priority_value);
	return true;
}

uint32_t priority(uint32_t pid)
{
	const Task* task = find(pid);
	if (task == nullptr) {
		return 0xFFFFFFFFu;
	}
	return task->priority;
}

uint32_t reap_stopped()
{
	uint32_t count = 0;
	for (auto& task : tasks) {
		if (task.state == State::Stopped && !task.system) {
			release_stack(task);
			task = {};
			++count;
		}
	}
	if (current_task() == nullptr) {
		current_index = 0;
	}
	return count;
}

const Task* find(uint32_t pid)
{
	for (const auto& task : tasks) {
		if (task.state != State::Unused && task.pid == pid) {
			return &task;
		}
	}
	return nullptr;
}

const Task* task_at(uint32_t index)
{
	return task_slot_at(index);
}

uint32_t max_tasks()
{
	return tasks.size();
}

uint32_t task_count()
{
	uint32_t count = 0;
	for (const auto& task : tasks) {
		if (task.state != State::Unused) {
			++count;
		}
	}
	return count;
}

uint32_t task_count_for_uid(uint32_t uid)
{
	uint32_t count = 0;
	for (const auto& task : tasks) {
		if (task.state != State::Unused && !task.system && task.uid == uid) {
			++count;
		}
	}
	return count;
}

uint32_t runnable_count()
{
	uint32_t count = 0;
	for (const auto& task : tasks) {
		if (is_runnable(task)) {
			++count;
		}
	}
	return count;
}

uint32_t current_pid()
{
	const Task* task = current_task();
	return task == nullptr ? 0 : task->pid;
}

uint32_t context_switches()
{
	return switches;
}

uint32_t timer_frequency()
{
	return timer_hz;
}

std::string_view state_name(State state)
{
	switch (state) {
	case State::Unused:
		return "unused";
	case State::Ready:
		return "ready";
	case State::Running:
		return "running";
	case State::Sleeping:
		return "sleep";
	case State::Stopped:
		return "stopped";
	}
	return "?";
}

std::string_view program_name(Program program)
{
	switch (program) {
	case Program::Idle:
		return "idle";
	case Program::Counter:
		return "counter";
	case Program::Clock:
		return "clock";
	case Program::Checksum:
		return "checksum";
	case Program::Io:
		return "io";
	}
	return "?";
}
}
