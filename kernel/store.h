/* WCT-OS 2.0 persistent store: snapshot of ramfs + accounts + theme + desktop icon layout,
 * saved on the WCTSTORE2 GPT partition (inside the boot image / USB stick) through disk.h.
 * If no store partition is found the system still runs, just without persistence. */
#ifndef WCT_STORE_H
#define WCT_STORE_H

#include "disk.h"

#define STORE_MAGIC 0x32545357u   /* "WST2" */
#define STORE_VER   5u
#define STORE_SECTORS_MAX 48
#define STORE_ICON_MAX 48
#define STORE_DOCK_MAX 12

typedef struct {
    u32 magic, ver;
    int ramfs_n;
    RamFile ramfs[RAMFS_MAX];
    char user_name[24];       /* legacy mirror of the active user (for tools/debug) */
    char user_pass[24];
    int cur_theme, ui_wp;
    int icon_set[STORE_ICON_MAX], icon_x[STORE_ICON_MAX], icon_y[STORE_ICON_MAX];
    int dock_n;
    int dock_pins[STORE_DOCK_MAX];
    int user_n;               /* number of normal accounts (1..USER_MAX) */
    int active_user;          /* last logged-in account index */
    UserAccount users[USER_MAX];
    u32 csum;
} StoreImg;

static StoreImg store_img;
static u8 store_io[STORE_SECTORS_MAX * 512] __attribute__((aligned(16)));   /* sector-padded staging buffer (StoreImg ~22.4KB) */
static int store_mounted;
static int store_dirty;
#define STORE_SECTORS ((int)((sizeof(StoreImg) + 511) / 512))

static u32 store_csum(const StoreImg *s) {
    const u8 *p = (const u8 *)s;
    u32 n = (u32)((const u8 *)&s->csum - p);
    u32 h = 2166136261u;
    for (u32 i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
/* store_poll/store_sync are defined in desktop.h once ramfs/accounts/theme are all visible */
static void store_poll(void);
static void store_sync(void);

#endif