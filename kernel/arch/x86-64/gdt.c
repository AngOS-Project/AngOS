#include <types.h>
#include <memory.h>

#define ENTRIES 8

typedef struct {
	u16 size;
	void *offset;
} __attribute__((packed)) gdt_ptr;
gdt_ptr GDTP;

typedef struct {
	u16 limit;
	u16 base1;
	u8 base2;
	u8 access;
	u8 flags;
	u8 base3;
} __attribute__((packed)) gdt_entry;
_Static_assert(sizeof(gdt_entry) == 8, "Invalid GDT descriptor layout");
gdt_entry GDT[ENTRIES] __attribute__((aligned(16)));
u8 GDT_entry = 0;

typedef struct {
	u32 resv1;
	void *RSP0;
	void *RSP1;
	void *RSP2;
	u64 resv2;
	void *IST1;
	void *IST2;
	void *IST3;
	void *IST4;
	void *IST5;
	void *IST6;
	void *IST7;
	u64 resv3;
	u16 resv4;
	u16 IOPB;
} __attribute__((packed)) TSS_t;
TSS_t TSS;
static u8 privilege_stack[16384] __attribute__((aligned(16)));
static u8 double_fault_stack[16384] __attribute__((aligned(16)));
static u8 nmi_stack[16384] __attribute__((aligned(16)));
static u8 machine_check_stack[16384] __attribute__((aligned(16)));
static u8 page_fault_stack[16384] __attribute__((aligned(16)));
_Static_assert(sizeof(TSS_t) == 104, "Invalid x86-64 TSS layout");

void flushregs();

static void gdtadd(u32 base, u32 size, u8 access, bool longcode) {
	if (GDT_entry >= ENTRIES)
		return;
	gdt_entry *sector = &GDT[GDT_entry];

	size >>= 12;

	sector->base1 = base & 0xFFFF;
	sector->base2 = (base >> 16) & 0xFF;
	sector->base3 = (base >> 24) & 0xFF;

	sector->limit = size & 0xFFFF;

	if (longcode)
		sector->flags = 0xA0 | ((size >> 16) & 0x0F);
	else
		sector->flags = 0xC0 | ((size >> 16) & 0x0F);
	sector->access = access;
	++GDT_entry;
}

static void init_tss(void) {
	TSS = (TSS_t){0};
	TSS.RSP0 = privilege_stack + sizeof(privilege_stack);
	TSS.IST1 = double_fault_stack + sizeof(double_fault_stack);
	TSS.IST2 = nmi_stack + sizeof(nmi_stack);
	TSS.IST3 = machine_check_stack + sizeof(machine_check_stack);
	TSS.IST4 = page_fault_stack + sizeof(page_fault_stack);
	TSS.IOPB = sizeof(TSS);

	u64 base = (u64)&TSS;
	u64 limit = sizeof(TSS) - 1;
	u64 *descriptor = (u64 *)&GDT[6];
	descriptor[0] = limit | ((base & 0xFFFFFF) << 16) |
		((u64)0x89 << 40) | ((base & 0xFF000000) << 32);
	descriptor[1] = base >> 32;
}

void x86_64_gdt_init(void) {
	GDT_entry = 1;
	GDT[0] = (gdt_entry){0};					// Null			0x00
	gdtadd(0, 0xFFFFFFFF, 0x9A, true);		// Code			0x08
	gdtadd(0, 0xFFFFFFFF, 0x92, false);		// Data			0x10
	GDT[GDT_entry++] = (gdt_entry){0};					// User Base	0x18
	gdtadd(0, 0xFFFFFFFF, 0xF2, false);		// User Data	0x20
	gdtadd(0, 0xFFFFFFFF, 0xFA, true);		// User Code	0x28

init_tss();

	GDTP.offset = &GDT;
	GDTP.size = sizeof(GDT) - 1;

	__asm__("lgdt (%0)" :: "r"(&GDTP));
	flushregs();
	u16 selector = 0x30;
	__asm__ volatile("ltr %0" :: "r"(selector) : "memory");
}
