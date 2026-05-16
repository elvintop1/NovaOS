#include "quantos/timer.hpp"
#include "quantos/pic.hpp"
#include "quantos/port.hpp"
#include "quantos/task.hpp"

namespace quantos::timer {
namespace {
volatile uint32_t tick_count = 0;
uint32_t configured_frequency = 100;
}

void initialize(uint32_t frequency_hz)
{
	if (frequency_hz == 0) {
		frequency_hz = 100;
	}
	configured_frequency = frequency_hz;

	const uint32_t divisor = 1193180 / frequency_hz;
	port::outb(0x43, 0x36);
	port::outb(0x40, divisor & 0xFF);
	port::outb(0x40, (divisor >> 8) & 0xFF);
	pic::clear_mask(0);
}

uint32_t ticks()
{
	return tick_count;
}

uint32_t frequency()
{
	return configured_frequency;
}

uint32_t uptime_seconds()
{
	if (configured_frequency == 0) {
		return 0;
	}
	return tick_count / configured_frequency;
}

void on_tick()
{
	tick_count = tick_count + 1;
	task::on_tick(tick_count);
}
}
