#include <types.h>
#include <task.h>
#include <cpu/IO.h>
#include <memory/paging.h>
#include <terminal.h>

#define EFER 0xC0000080
#define STAR 0xC0000081
#define LSTAR 0xC0000082
#define SFMASK 0xC0000084

static u8 syscall_stack[16384] __attribute__((aligned(16), used));
u64 syscall_user_rsp;
static bool syscall_ready;
static bool syscall_console_write_seen;

static bool user_address(u64 address) {
	return address && address < 0x0000800000000000ULL;
}

u64 syscall_dispatch(u64 number, u64 pointer, u64 length) {
	switch (number) {
	case 0:
		return task_current_id();
	case 1:
		if (task_current_id() != 0)
			task_exit();
		return (u64)-1;
	case 2: {
		char message[129];
		if (length == 0 || length > sizeof(message) - 1 ||
		    pointer < 0x10000ULL ||
		    pointer >= 0x0000800000000000ULL ||
		    length > 0x0000800000000000ULL - pointer)
			return (u64)-1;
		for (u64 i = 0; i < length; ++i) {
			void *address = (void *)(pointer + i);
			if (!paging_query_user(address, false))
				return (u64)-1;
			message[i] = *(const char *)address;
		}
		message[length] = '\0';
		terminal_write(message);
		syscall_console_write_seen = true;
		return length;
	}
	default:
		return (u64)-1;
	}
}

__asm__(
	".global sys_handler\n"
	"sys_handler:\n"
	"mov %rsp, syscall_user_rsp(%rip)\n"
	"lea syscall_stack+16384(%rip), %rsp\n"
	"pushq $0x23\n"
	"push syscall_user_rsp(%rip)\n"
	"and $0x8D5, %r11\n"
	"or $0x202, %r11\n"
	"push %r11\n"
	"pushq $0x2B\n"
	"push %rcx\n"
	"push %rbx\n"
	"push %rbp\n"
	"push %r12\n"
	"push %r13\n"
	"push %r14\n"
	"push %r15\n"
	"push %rdi\n"
	"push %rsi\n"
	"push %rdx\n"
	"push %r8\n"
	"push %r9\n"
	"push %r10\n"
	"mov %rsi, %rdx\n"
	"mov %rdi, %rsi\n"
	"mov %rax, %rdi\n"
	"cld\n"
	"sub $8, %rsp\n"
	"call syscall_dispatch\n"
	"add $8, %rsp\n"
	"pop %r10\n"
	"pop %r9\n"
	"pop %r8\n"
	"pop %rdx\n"
	"pop %rsi\n"
	"pop %rdi\n"
	"pop %r15\n"
	"pop %r14\n"
	"pop %r13\n"
	"pop %r12\n"
	"pop %rbp\n"
	"pop %rbx\n"
	"iretq\n"
);

bool init_syscall(void) {
	syscall_ready = false;
	syscall_console_write_seen = false;
	if (!paging_enable_nx())
		return false;
	wrmsr(SFMASK, (1ULL << 8) | (1ULL << 9) | (1ULL << 10) | (1ULL << 14) | (1ULL << 18));
	wrmsr(STAR, 0x0018000800000000ULL);
	wrmsr(LSTAR, (u64)sys_handler);
	wrmsr(EFER, rdmsr(EFER) | 1);
	syscall_ready = true;
	return true;
}

bool syscall_console_write_seen(void) {
	return syscall_console_write_seen;
}

__attribute__((naked, noreturn))
static void userspace_return(u64 rip __attribute__((unused)), u64 rsp __attribute__((unused))) {
	__asm__ volatile(
		"mov $0x23, %ax\n"
		"mov %ax, %ds\n"
		"mov %ax, %es\n"
		"pushq $0x23\n"
		"push %rsi\n"
		"pushq $0x202\n"
		"pushq $0x2B\n"
		"push %rdi\n"
		"iretq\n"
	);
}

void enter_userspace(void *rip, void *rsp) {
	if (!syscall_ready || !user_address((u64)rip) || !user_address((u64)rsp) ||
	    !paging_query_user_code(rip) ||
	    !paging_query_user((void *)((u64)rsp - 1), true))
		return;
	userspace_return((u64)rip, (u64)rsp);
}
