#ifndef WCT_THEME_H
#define WCT_THEME_H

extern int theme_index;
#define GUI_THEME_COUNT 10

static UINT32 gfx_bg, gfx_top, gfx_panel, gfx_text_c, gfx_dim, gfx_accent;
static UINT32 gfx_accent2, gfx_accent3;
static int gfx_multi;   /* 1 = multicolor theme (rainbow / neon / sunset / candy) */

/* 8-colour rainbow wheel used by multicolor GUI themes */
static UINT32 gfx_rainbow(int i) {
    switch (((i % 8) + 8) % 8) {
    case 0: return gfx_rgb(255, 92, 92);    /* red */
    case 1: return gfx_rgb(255, 156, 64);   /* orange */
    case 2: return gfx_rgb(255, 226, 84);   /* yellow */
    case 3: return gfx_rgb(112, 232, 120);  /* green */
    case 4: return gfx_rgb(72, 220, 224);   /* cyan */
    case 5: return gfx_rgb(92, 152, 255);   /* blue */
    case 6: return gfx_rgb(162, 116, 255);  /* violet */
    default: return gfx_rgb(244, 108, 226); /* magenta */
    }
}

/* horizontal multicolor strip (falls back to gfx_accent on single-accent themes) */
static void gfx_rainbow_bar(int x, int y, int w, int h) {
    if (!gfx_multi) { gfx_fill(x, y, w, h, gfx_accent); return; }
    for (int i = 0; i < 8; ++i) {
        int x0 = x + i * w / 8;
        int x1 = x + (i + 1) * w / 8;
        gfx_fill(x0, y, x1 - x0, h, gfx_rainbow(i));
    }
}

static void apply_theme(void) {
    gfx_multi = 0; gfx_accent2 = gfx_accent3 = 0;
    switch (theme_index) {
    case 0: gfx_bg=gfx_rgb(15,10,25); gfx_top=gfx_rgb(60,20,80); gfx_panel=gfx_rgb(30,25,45); gfx_accent=gfx_rgb(205,125,255); break;
    case 1: gfx_bg=gfx_rgb(5,15,10); gfx_top=gfx_rgb(10,45,25); gfx_panel=gfx_rgb(15,32,22); gfx_accent=gfx_rgb(55,220,115); break;
    case 2: gfx_bg=gfx_rgb(0,10,0); gfx_top=gfx_rgb(0,40,0); gfx_panel=gfx_rgb(0,25,0); gfx_accent=gfx_rgb(0,255,0); break;
    case 3: gfx_bg=gfx_rgb(15,10,0); gfx_top=gfx_rgb(60,35,0); gfx_panel=gfx_rgb(35,25,5); gfx_accent=gfx_rgb(255,190,60); break;
    case 5: gfx_bg=gfx_rgb(226,222,212); gfx_top=gfx_rgb(250,248,241); gfx_panel=gfx_rgb(246,243,235); gfx_accent=gfx_rgb(52,86,138); break;
    case 6: /* rainbow */
        gfx_bg=gfx_rgb(16,12,32); gfx_top=gfx_rgb(58,30,96); gfx_panel=gfx_rgb(30,22,52); gfx_accent=gfx_rgb(255,120,210);
        gfx_accent2=gfx_rgb(110,230,255); gfx_accent3=gfx_rgb(255,214,90); gfx_multi=1; break;
    case 7: /* neon */
        gfx_bg=gfx_rgb(4,14,14); gfx_top=gfx_rgb(8,52,48); gfx_panel=gfx_rgb(10,34,34); gfx_accent=gfx_rgb(140,255,170);
        gfx_accent2=gfx_rgb(90,230,255); gfx_accent3=gfx_rgb(255,110,220); gfx_multi=1; break;
    case 8: /* sunset */
        gfx_bg=gfx_rgb(26,12,22); gfx_top=gfx_rgb(96,36,34); gfx_panel=gfx_rgb(50,24,32); gfx_accent=gfx_rgb(255,150,84);
        gfx_accent2=gfx_rgb(255,96,128); gfx_accent3=gfx_rgb(190,120,255); gfx_multi=1; break;
    case 9: /* candy */
        gfx_bg=gfx_rgb(26,14,36); gfx_top=gfx_rgb(74,34,86); gfx_panel=gfx_rgb(46,26,58); gfx_accent=gfx_rgb(255,140,206);
        gfx_accent2=gfx_rgb(140,226,255); gfx_accent3=gfx_rgb(255,226,140); gfx_multi=1; break;
    default: gfx_bg=gfx_rgb(5,10,20); gfx_top=gfx_rgb(20,45,70); gfx_panel=gfx_rgb(15,28,45); gfx_accent=gfx_rgb(100,210,255); break;
    }
    if (theme_index == 5) { gfx_text_c = gfx_rgb(38,36,34); gfx_dim = gfx_rgb(120,114,106); }
    else { gfx_text_c = gfx_rgb(235,235,245); gfx_dim = gfx_rgb(150,150,175); }
}

#endif