/* WCT-OS 2.0 true-color UI palettes: one palette per console theme (index matches themes[] in kernel.c) */
#ifndef WCT_PALETTE_H
#define WCT_PALETTE_H

typedef struct { u32 w1, w2, panel, accent, accent2, text, dim, ok, warn; } Pal;

static const Pal pals[N_THEMES] = {
    /* 0 ubuntu  */ { g_rgb(44,16,60),   g_rgb(114,34,84),  g_rgb(24,20,38),  g_rgb(233,84,32),  g_rgb(255,172,82), g_rgb(244,244,248), g_rgb(154,148,176), g_rgb(120,230,140), g_rgb(255,190,80) },
    /* 1 wct     */ { g_rgb(8,18,44),    g_rgb(16,64,120),  g_rgb(10,18,34),  g_rgb(38,150,255), g_rgb(0,220,200),  g_rgb(236,244,255), g_rgb(140,160,190), g_rgb(90,220,150),  g_rgb(255,200,90) },
    /* 2 matrix  */ { g_rgb(2,10,4),     g_rgb(6,42,16),    g_rgb(3,14,7),    g_rgb(40,230,90),  g_rgb(150,255,120),g_rgb(200,255,210), g_rgb(90,150,100),  g_rgb(60,240,110),  g_rgb(230,255,120) },
    /* 3 amber   */ { g_rgb(24,12,2),    g_rgb(90,46,6),    g_rgb(18,10,2),   g_rgb(255,176,32), g_rgb(255,230,120),g_rgb(255,240,215), g_rgb(170,130,80),  g_rgb(255,200,60),  g_rgb(255,120,70) },
    /* 4 ice     */ { g_rgb(8,24,40),    g_rgb(30,96,128),  g_rgb(10,22,34),  g_rgb(90,210,255), g_rgb(220,245,255),g_rgb(232,248,255), g_rgb(130,170,190), g_rgb(110,240,220), g_rgb(255,200,120) },
    /* 5 paper   */ { g_rgb(244,241,232),g_rgb(214,206,188),g_rgb(250,248,242),g_rgb(52,96,200), g_rgb(230,120,60), g_rgb(34,36,46),    g_rgb(120,116,108), g_rgb(40,160,90),   g_rgb(220,140,40) },
    /* 6 rainbow */ { g_rgb(30,14,60),   g_rgb(130,30,110), g_rgb(20,14,36),  g_rgb(255,72,140), g_rgb(80,220,255), g_rgb(250,244,255), g_rgb(170,150,200), g_rgb(90,230,160),  g_rgb(255,210,90) },
    /* 7 neon    */ { g_rgb(8,4,24),     g_rgb(44,10,90),   g_rgb(10,6,26),   g_rgb(190,80,255), g_rgb(60,255,190), g_rgb(240,236,255), g_rgb(150,130,190), g_rgb(70,255,180),  g_rgb(255,120,200) },
    /* 8 sunset  */ { g_rgb(40,12,28),   g_rgb(236,110,56), g_rgb(26,10,20),  g_rgb(255,120,90), g_rgb(255,214,120),g_rgb(255,244,236), g_rgb(200,150,130), g_rgb(140,230,150), g_rgb(255,210,100) },
    /* 9 candy   */ { g_rgb(40,20,60),   g_rgb(140,70,170), g_rgb(24,16,40),  g_rgb(255,130,200),g_rgb(120,230,190),g_rgb(250,244,255), g_rgb(180,160,200), g_rgb(120,235,190), g_rgb(255,200,120) },
    /* 10 怀旧主题 - Windows XP Luna: sky blue, beige client area, #0054E3 blue accent, green start */
                   { g_rgb(42,116,204), g_rgb(188,222,246), g_rgb(236,233,216), g_rgb(0,84,227), g_rgb(56,142,60), g_rgb(18,18,18), g_rgb(98,98,98), g_rgb(0,140,60), g_rgb(196,32,32) },
};
static const Pal *pal(void) { return &pals[cur_theme]; }
static int ui_is_xp(void) { return cur_theme == THEME_XP; }

#endif