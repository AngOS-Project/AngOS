TOPDIR := $(CURDIR)

EFICFLAGS := --target=x86_64-pc-windows-msvc \
             -ffreestanding -fbuiltin -fshort-wchar \
             -march=x86-64 -mno-red-zone \
             -fno-stack-protector -fno-stack-check

CFLAGS := -g -Os -Wall

CXXFLAGS := $(CFLAGS) -std=c++17 \
            -fno-rtti \
            -fno-exceptions \
            -fno-unwind-tables \
            -fno-asynchronous-unwind-tables

CXX := clang++
CC := clang

VIS_HDR := -include $(TOPDIR)/include/visibility-header.h

CXXPPFLAGS := -nostdinc++ \
              -I $(TOPDIR)/include \
              $(VIS_HDR)


export EFICFLAGS CXXFLAGS CXXPPFLAGS CXX CC

.PHONY: all clean

all:
	$(MAKE) -C src all

clean:
	$(MAKE) -C src clean
