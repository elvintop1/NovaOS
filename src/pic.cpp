#include "quantos/pic.hpp"
#include "quantos/port.hpp"

namespace quantos::pic {
namespace {
constexpr uint16_t kPic1Command = 0x20;
constexpr uint16_t kPic1Data = 0x21;
constexpr uint16_t kPic2Command = 0xA0;
constexpr uint16_t kPic2Data = 0xA1;
constexpr uint8_t kEoi = 0x20;
}

void remap()
{
	uint8_t master_mask = port::inb(kPic1Data);
	uint8_t slave_mask = port::inb(kPic2Data);

	port::outb(kPic1Command, 0x11);
	port::outb(kPic2Command, 0x11);
	port::outb(kPic1Data, 0x20);
	port::outb(kPic2Data, 0x28);
	port::outb(kPic1Data, 0x04);
	port::outb(kPic2Data, 0x02);
	port::outb(kPic1Data, 0x01);
	port::outb(kPic2Data, 0x01);

	port::outb(kPic1Data, master_mask);
	port::outb(kPic2Data, slave_mask);
}

void set_mask(uint8_t irq)
{
	uint16_t port_number = irq < 8 ? kPic1Data : kPic2Data;
	if (irq >= 8) {
		irq -= 8;
	}

	port::outb(port_number, port::inb(port_number) | (1 << irq));
}

void clear_mask(uint8_t irq)
{
	uint16_t port_number = irq < 8 ? kPic1Data : kPic2Data;
	if (irq >= 8) {
		irq -= 8;
	}

	port::outb(port_number, port::inb(port_number) & ~(1 << irq));
}

void send_eoi(uint8_t irq)
{
	if (irq >= 8) {
		port::outb(kPic2Command, kEoi);
	}

	port::outb(kPic1Command, kEoi);
}
}

