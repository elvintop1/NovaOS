.section .text

.global load_gdt
load_gdt:
	mov 4(%esp), %eax
	lgdt (%eax)
	mov $0x10, %ax
	mov %ax, %ds
	mov %ax, %es
	mov %ax, %fs
	mov %ax, %gs
	mov %ax, %ss
	ljmp $0x08, $.flush_gdt
.flush_gdt:
	ret

.global load_idt
load_idt:
	mov 4(%esp), %eax
	lidt (%eax)
	ret

.global load_page_directory
load_page_directory:
	mov 4(%esp), %eax
	mov %eax, %cr3
	ret

.global enable_paging_4mib
enable_paging_4mib:
	mov %cr4, %eax
	or $0x00000010, %eax
	mov %eax, %cr4
	mov %cr0, %eax
	or $0x80000000, %eax
	mov %eax, %cr0
	ret

.macro ISR index
.global isr\index
isr\index:
	push $\index
	call exception_handler
.hang\index:
	cli
	hlt
	jmp .hang\index
.endm

ISR 0
ISR 1
ISR 2
ISR 3
ISR 4
ISR 5
ISR 6
ISR 7
ISR 8
ISR 9
ISR 10
ISR 11
ISR 12
ISR 13
ISR 14
ISR 15
ISR 16
ISR 17
ISR 18
ISR 19
ISR 20
ISR 21
ISR 22
ISR 23
ISR 24
ISR 25
ISR 26
ISR 27
ISR 28
ISR 29
ISR 30
ISR 31

.macro IRQ index
.global irq\index
irq\index:
	pusha
	push $\index
	call irq_handler
	add $4, %esp
	popa
	iret
.endm

IRQ 0
IRQ 1

.section .note.GNU-stack,"",@progbits
