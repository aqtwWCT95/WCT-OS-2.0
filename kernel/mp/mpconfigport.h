/* MicroPython port configuration for the WCT OS 2.0 native kernel.
 * The runtime is linked directly into the freestanding kernel and talks to the
 * user through kputc() and the PS/2 keyboard queue. */
#ifndef WCT_MPCONFIGPORT_H
#define WCT_MPCONFIGPORT_H

#include <stdint.h>

/* BASIC gives lists/dicts/slices/classes/exceptions; keep the binary compact. */
#define MICROPY_CONFIG_ROM_LEVEL (MICROPY_CONFIG_ROM_LEVEL_BASIC_FEATURES)

#define MICROPY_ENABLE_COMPILER           (1)
#define MICROPY_ENABLE_GC                 (1)
#define MICROPY_HELPER_REPL               (1)
#define MICROPY_ENABLE_EXTERNAL_IMPORT    (1)
#define MICROPY_MODULE_FROZEN_MPY         (0)
#define MICROPY_MODULE_FROZEN_STR         (0)
#define MICROPY_MODULE_FROZEN             (0)
#define MICROPY_USE_INTERNAL_PRINTF       (1)
#define MICROPY_ENABLE_SCHEDULER          (1)
#define MICROPY_KBD_EXCEPTION             (1)
#define MICROPY_ENABLE_VM_ABORT           (1)

/* Keep the port small and independent of a host OS/libc. */
#define MICROPY_FLOAT_IMPL                (MICROPY_FLOAT_IMPL_NONE)
#define MICROPY_PY_MATH                   (0)
#define MICROPY_PY_CMATH                  (0)
#define MICROPY_PY_TIME                   (0)
#define MICROPY_PY_IO                     (0)
#define MICROPY_PY_SYS_STDFILES           (0)
#define MICROPY_PY_SYS_STDIO_BUFFER       (0)
#define MICROPY_PY_BUILTINS_INPUT         (0)

/* Quality-of-life language features that do not pull in external modules. */
#define MICROPY_PY_FSTRINGS               (1)
#define MICROPY_PY_BUILTINS_STR_UNICODE   (1)
#define MICROPY_PY_BUILTINS_HELP          (1)
#define MICROPY_PY_SYS_PS1_PS2            (0)

#define MICROPY_ALLOC_PATH_MAX            (256)
#define MICROPY_ALLOC_PARSE_CHUNK_INIT    (16)

/* Our terminal does not implement ANSI cursor movement; readline uses \b. */
#define MICROPY_HAL_HAS_VT100             (0)

/* Poll the PS/2 queue between VM branches so Ctrl+C can break running code. */
extern void mpy_vm_hook(void);
#define MICROPY_VM_HOOK_LOOP              mpy_vm_hook();

/* Type definitions for x86-64 */
typedef intptr_t mp_int_t;
typedef uintptr_t mp_uint_t;
typedef long mp_off_t;

#define MICROPY_HW_BOARD_NAME             "WCT OS 2.0"
#define MICROPY_HW_MCU_NAME               "x86-64"
#define MP_STATE_PORT                     MP_STATE_VM

#endif