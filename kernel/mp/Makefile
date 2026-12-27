# Build the MicroPython core objects for the WCT OS kernel port.
# Invoked from build-kernel.ps1 through Git Bash (make + sed + python).
# Objects land in $(ROOT)/build_mpy and are linked into WCT-OS-kernel.elf.

TOP = ../../third_party/micropython
BUILD = ../../build_mpy

include $(TOP)/py/mkenv.mk

CC = gcc
QSTR_DEFS = qstrdefsport.h
MICROPY_ROM_TEXT_COMPRESSION = 0
# No frozen bytecode, and no mpy-cross dependency.
FROZEN_MANIFEST =

include $(TOP)/py/py.mk

INC += -I.
INC += -I$(TOP)
INC += -I$(BUILD)

CFLAGS += $(INC) -std=gnu99 -Os -DNDEBUG -Dalloca=__builtin_alloca -DMICROPY_ROM_TEXT_COMPRESSION=0 \
	-ffreestanding -fno-stack-protector -fno-builtin -mno-red-zone \
	-fno-asynchronous-unwind-tables -fno-unwind-tables -fno-ident -g0 \
	-Wno-unused-parameter -Wno-unused-function -Wno-sign-compare \
	-Wno-implicit-fallthrough -Wno-missing-field-initializers

LIBS =

SRC_C = \
	shared/libc/printf.c \
	shared/readline/readline.c \
	shared/runtime/pyexec.c \
	shared/runtime/stdout_helpers.c

SRC_QSTR += shared/readline/readline.c shared/runtime/pyexec.c

OBJ += $(PY_CORE_O)
OBJ += $(addprefix $(BUILD)/, $(SRC_C:.c=.o))

all: $(OBJ)

.PHONY: all

include $(TOP)/py/mkrules.mk