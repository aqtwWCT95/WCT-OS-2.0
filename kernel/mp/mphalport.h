/* Port HAL declarations for WCT OS; implementations live in mp_port.inc. */
#ifndef WCT_MPHALPORT_H
#define WCT_MPHALPORT_H

/* Avoid pulling in extmod/virtpin.h (not part of this port). */
#define mp_hal_pin_obj_t int
#define mp_hal_get_pin_obj(pin) (pin)
#define mp_hal_pin_read(pin) (0)
#define mp_hal_pin_write(pin, v) ((void)(pin), (void)(v))

void mpy_vm_hook(void);
void mpy_init_runtime(void);
void mpy_deinit_runtime(void);
int mpy_run_repl(void);
int mpy_run_file(const char *path);
int mpy_run_str(const char *src);
void mp_hal_set_interrupt_char(int c);
void mp_hal_move_cursor_back(mp_uint_t n);
void mp_hal_erase_line_from_cursor(mp_uint_t n);

#endif