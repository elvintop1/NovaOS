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

.global enable_paging
enable_paging:
	mov %cr0, %eax
	or $0x80000000, %eax
	mov %eax, %cr0
	ret

.global flush_tlb_page
flush_tlb_page:
	mov 4(%esp), %eax
	invlpg (%eax)
	ret

.global quantos_context_switch
quantos_context_switch:
	mov 4(%esp), %eax
	mov 8(%esp), %edx
	push %ebp
	push %ebx
	push %esi
	push %edi
	mov %esp, (%eax)
	mov %edx, %esp
	pop %edi
	pop %esi
	pop %ebx
	pop %ebp
	ret

.macro ISR_NOERR index
.global isr\index
isr\index:
	push $0
	push $\index
	call exception_handler
.hang\index:
	cli
	hlt
	jmp .hang\index
.endm

.macro ISR_ERR index
.global isr\index
isr\index:
	push $\index
	call exception_handler
.hang\index:
	cli
	hlt
	jmp .hang\index
.endm

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR 8
ISR_NOERR 9
ISR_ERR 10
ISR_ERR 11
ISR_ERR 12
ISR_ERR 13
ISR_ERR 14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR 17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR 29
ISR_ERR 30
ISR_NOERR 31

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

.global syscall128
syscall128:
	pusha
	push %esp
	call syscall_handler
	add $4, %esp
	mov %eax, 28(%esp)
	popa
	iret

.section .note.GNU-stack,"",@progbits
