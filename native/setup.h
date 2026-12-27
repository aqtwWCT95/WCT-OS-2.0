#ifndef WCT_SETUP_H
#define WCT_SETUP_H

static int in_setup = 0;          
static int setup_lang_sel = 0;    
static int setup_theme_sel = 6;   /* 默认: 多色 rainbow 主题 */

#define SETUP_PW 640
#define SETUP_PH 400

// 🚀 新增：保存配置逻辑
static void setup_save(void) {
    char data[64];
    int n = 0;
    scopy(data, sizeof(data), "lang=");
    n = 5;
    data[n++] = (char)('0' + setup_lang_sel);
    data[n++] = '\n';
    scopy(data + n, sizeof(data) - n, "theme=");
    n += 6;
    data[n++] = (char)('0' + setup_theme_sel);
    data[n++] = '\n';
    data[n] = 0;
    
    write_bytes(L"\\setting.txt", data, n);
    
    ui_lang = setup_lang_sel;
    theme_index = setup_theme_sel;
    apply_theme();
    in_setup = 0; 
}

static void setup_draw(void) {
    int W = (int)gfx_w, H = (int)gfx_h;
    gfx_fill(0, 0, W, H, gfx_rgb(12, 15, 22));
    int pw = SETUP_PW, ph = SETUP_PH;
    int px = (W - pw) / 2, py = (H - ph) / 2;
    
    gfx_fill(px, py, pw, ph, gfx_panel);
    gfx_border(px, py, pw, ph, gfx_accent);
    gfx_rainbow_bar(px + 1, py + 1, pw - 2, 3);   /* 向导顶部多色条 */
    
    gfx_text_w(px + 210, py + 26, L"WCT-OS 初始配置向导", gfx_accent);
    gfx_text_w(px + 195, py + 52, L"Welcome to WCT-OS Setup Wizard", gfx_dim);
    
    gfx_text_w(px + 40, py + 102, L"语言 / Language:", gfx_text_c);
    ui_btn(px + 180, py + 94, 100, 32, L"中文", setup_lang_sel == 0);
    ui_btn(px + 290, py + 94, 100, 32, L"English", setup_lang_sel == 1);
    
    gfx_text_w(px + 40, py + 164, L"主题 / Theme:", gfx_text_c);
    const CHAR16 *t_names[10] = { L"紫", L"绿", L"矩阵", L"琥珀", L"蓝", L"纸片", L"多色", L"星光", L"夜色", L"果色" };
    UINT32 t_colors[10] = { 
        gfx_rgb(205,125,255), gfx_rgb(55,220,115), gfx_rgb(0,255,0), 
        gfx_rgb(255,190,60), gfx_rgb(100,210,255), gfx_rgb(52,86,138),
        gfx_rgb(255,96,170), gfx_rgb(140,255,170), gfx_rgb(255,150,84), gfx_rgb(200,120,255)
    };
    
    for (int i = 0; i < 10; ++i) {
        int bx = px + 150 + (i % 5) * 96;
        int by = py + 150 + (i / 5) * 52;
        int active = (setup_theme_sel == i);
        int hot = ui_hit(bx, by, 88, 42);
        
        gfx_fill(bx, by, 88, 42, active ? gfx_accent : (hot ? gfx_top : gfx_panel));
        gfx_border(bx, by, 88, 42, gfx_accent);
        gfx_fill(bx + 5, by + 8, 14, 14, t_colors[i]);
        if (i >= 6) gfx_fill(bx + 5, by + 24, 14, 4, gfx_rainbow(i - 6));   /* 多色主题: 色块下加彩虹条 */
        gfx_text_w(bx + 24, by + 12, t_names[i], active ? gfx_rgb(255,255,255) : gfx_text_c);
    }
    
    ui_btn(px + (pw - 140) / 2, py + ph - 56, 140, 36, L"完成 / Enter", 1);
}

static void setup_click(void) {
    int W = (int)gfx_w, H = (int)gfx_h;
    int pw = SETUP_PW, ph = SETUP_PH;
    int px = (W - pw) / 2, py = (H - ph) / 2;
    int lx = mouse_x - px;
    int ly = mouse_y - py;
    
    if (ly < 0 || ly >= ph || lx < 0 || lx >= pw) return;
    
    if (ly >= 94 && ly < 126) {
        if (lx >= 180 && lx < 280) setup_lang_sel = 0;
        if (lx >= 290 && lx < 390) setup_lang_sel = 1;
    }
    
    int rx = lx - 150, ry = ly - 150;
    if (rx >= 0 && ry >= 0) {
        int c = rx / 96, r = ry / 52;
        if (c >= 0 && c < 5 && r >= 0 && r < 2 && rx - c * 96 < 88 && ry - r * 52 < 42) {
            setup_theme_sel = r * 5 + c;
        }
    }
    
    if (ly >= ph - 56 && ly < ph - 20 && lx >= (pw - 140) / 2 && lx < (pw - 140) / 2 + 140) {
        setup_save(); // 🚀 调用抽离出的保存逻辑
    }
}
#endif // WCT_SETUP_H