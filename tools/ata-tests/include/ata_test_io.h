#ifndef ANGOS_ATA_TEST_IO_H
#define ANGOS_ATA_TEST_IO_H

#include <types.h>

u8 ata_test_inb(u16 port);
void ata_test_outb(u16 port, u8 value);
u16 ata_test_inw(u16 port);
void ata_test_outw(u16 port, u16 value);

#define inb ata_test_inb
#define outb ata_test_outb
#define inw ata_test_inw
#define outw ata_test_outw

#endif
