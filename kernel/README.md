# WCT OS 2.0 (Kernel 1.0, native Multiboot2)

在 WCT-OS LTS 1.0 基础上做的 2.0 大版本：从 UEFI 应用改为**自带内核的完整操作系统**，GRUB2 以 Multiboot2 加载，进入长模式后不再调用任何 UEFI Boot/Runtime Services；保留并升级了原版的桌面图标、多主题、幽灵框拖窗、终端命令体验与用户态/进程表，界面改为 32 位真彩色的现代极简风格，源码按职责拆分为多个头文件（不再有单个巨型 main.c）。

## 源码结构（kernel/）
| 文件 | 职责 |
|---|---|
| `boot.S` | Multiboot2 头（首选 1920x1080x32；GRUB `gfxmode` 依次回退 1600x900/1366x768/1024x768/800x600/auto 并保留帧缓冲）+ 32→64 位长模式引导 + 自建页表/GDT + SYSCALL 入口与 `lx_enter`/退出跳板 + 协程切换 `wct_ctx_switch`（Windows x64 ABI，保存 rbp/rbx/rdi/rsi/r12-r15） |
| `kernel.c` | 内核核心：帧缓冲层支持 32/24/16bpp、任意 RGB 位域；≥1024x768 时使用原生 1:1 逻辑分辨率（1920x1080/2560x1440 清晰点对点，窗口/终端/Dock/壁纸随分辨率自适应），更小面板（如 800x600）按宽高比缩放到 1024x768 逻辑画布（`fb_pixel/fb_fill/fb_scroll/fb_getpx`）、`mm_ensure_mapped` 动态恒等映射（支持 >4GB 的 PCIe/USB BAR）；离屏渲染目标 `rt_set/rt_clear`、VGA 文本回退、11 套控制台主题、原生控制台光标闪烁、CMOS RTC、PS/2 键鼠 + USB HID 输入轮询（`input_poll`/`ui_get_event`）、UTF-8 控制台输出、`kprintf`、Multiboot2 解析与帧缓冲参数日志、`kernel_main`（`store_boot_load()` 挂载持久分区 → 未设密码 `user` 直进桌面；之后 多窗口桌面 ↔ 原生终端 ↔ 注销回登录） |
| `pci.h` | PCI/PCIe 驱动基础：CF8/CFC 配置空间读写、`pc_enable`（MEM+BUSMASTER）、`pc_bar_mem`（兼容 32/64 位 BAR）、全总线（0..255）class 扫描与设备日志（AHCI/IDE、xHCI、网卡等） |
| `usb.h` | USB 驱动：xHCI 控制器（PCI class 0C/03/30 扫描、LEGSUP BIOS/OS 握手、64 个 scratchpad、命令/事件环、任意端口数、FSE/HS/LS 设备枚举）+ USB HID boot 键盘/鼠标（复合设备多接口、PS/2 set1 映射）+ USB Bulk-Only 大容量存储（SCSI INQUIRY/READ CAPACITY/READ(10)/WRITE(10)，512 字节扇区，供 U 盘启动时挂载 `WCTSTORE` 持久分区）；中断不可用时全部轮询 |
| `proc.h` | 用户态与真实任务表：`cur_uid`、`sudo_depth`、多用户账户 `UserAccount accounts[8]`（名字/密码/头像：0-5 预设 + root 6 + **自绘 7**，附 `avatar_px[24*24]` 16 色调色板像素画与 `avatar_px_default()`）、`active_user`、`uid_of_user()`、`uname_of()`、`accounts_find/account_add(name,pass,avatar,px)/accounts_need_login()`；默认仅 `user` 空密码，root 密码 root；`Task tasks[16]`，`proc_init/app_start/app_end/set/find/find_name/kill_name/cleanup_apps/count` |
| `disk.h` | 磁盘驱动：AHCI（PCI/PCIe 全总线扫描 class 01/06 → 32/64 位 ABAR，SATA 端口 0..31，命令表/PRDT，READ/WRITE DMA EXT）+ 旧 IDE PIO 备用 + USB 大容量存储（经 `usb.h` 的 Bulk-Only Transport 注册为最多 4 个设备）；`dk_read/dk_write` 按 128 扇区分块；GPT 扫描找到首扇区带 `WCTSTORE2` magic 的分区 → `dk_store_dev/dk_store_lba/dk_store_ok` |
| `store.h` | 持久化快照 `StoreImg`（STORE_VER=5：magic/ver/ramfs_n/RamFile[16]/legacy 用户名密码/cur_theme/ui_wp/图标布局[48]/dock_pins[12]/user_n/active_user/users[8]（含 24x24 自绘头像像素）/csum，约 22.4 KB，48 扇区对齐暂存缓冲）；由 `desktop.h` 的 `store_boot_load/store_poll/store_sync` 读写 |
| `gfx.h` | 真彩图形库：混色、圆角/渐变矩形、圆、直线、UTF-8 文本（`g_text`/`g_len`）、放大文字；包含 `zhfont.h` |
| `zhfont.h` | 16x16 点阵中文字库：完整 GB2312（6763 汉字 + 符号）共 7447 字形 |
| `mouse.h` | 指针与鼠标输入：PS/2 3 字节数据包 + xHCI HID 鼠标共用 `mouse_report()`、12x19 箭头指针精灵（可移动到屏幕最外圈像素，贴边窗口边框也可抓取）、关闭命中区、**窗口拖动区寄存器**（`ui_drag_set/hit/reset`）与窗口坐标/尺寸 `win_x/win_y/win_w/win_h/ui_win_w/ui_win_h` |
| `gterm.h` | 窗口内终端仿真器（字符网格 128x40 + 光标 + 滚动 + 闪烁/抑制绘制 `gt_blink`/`gt_suppress` + **`gt_resize()` 窗口缩放时按新行列重排并保留已有内容**） |
| `ramfs.h` | **层级内存文件系统**：0 号索引为根目录 `/`，`RamFile{name,data[1024],size,is_dir,parent,uid}`，16 项；支持相对/绝对路径、`mkdir/touch/write/rm/cp`、owner 权限（仅 root 或属主可改删；`home`、`docs`、`readme.txt` 属 root → 只读，演示 `sudo`） |
| `palette.h` | 11 套真彩 UI 调色板（与内核主题一一对应；含 XP Luna 配色的怀旧主题：蓝 `#0054E3`、米色客户区、绿色开始色）与 `ui_is_xp()` 判定 |
| `wallpaper.h` | 4 种壁纸：starry night、neon grid、soft gradient、**怀旧蓝天（Windows XP "Bliss" 风格：深蓝天空、白云、远处青绿山脊、阳光草地大山坡）**；`wp_cycle()` 负责循环切换，怀旧主题锁定该壁纸 |
| `icons.h` | 11 个圆角渐变磁贴图标（终端/文件/编辑器/计算器/主题/监视器/时钟/系统/**设置**/**游戏**/**画图**）+ 6 种预设头像 + root 徽章 + 16 色 `av_pal` 与 **自绘头像圆形裁剪渲染** `draw_avatar_ex()` / `draw_user_avatar()` + `draw_fs_icon()` 桌面文件夹/文本文档图标 |
| `avatar_edit.h` | 自绘像素头像编辑器共享模块：`AvLayout` 自适应布局（24x24 画布、4x4 调色板、实时圆形预览、保存/清空/取消按钮）、`av_editor_render()`、命中测试、`av_px_cell/av_px_line()` 拖动连续上色；注册页与设置 App 共用 |
| `widgets.h` | 圆角窗口框架（阴影/标题栏/关闭提示/红黄绿三色点，绿点与怀旧主题蓝色方块为最大化/还原按钮）、**幽灵框拖动** `ui_drag_run()`（按住标题栏拖出 2px 浅色极简边框，松手后窗口落到新位置并重绘）、文本盒排版、数字格式化 |
| `terminal_gui.h` | Ubuntu GNOME 风格 GUI 终端（深紫底、红黄绿按钮、Tango 配色、动态标题 `wct-os@用户: 路径 - WCT 终端`、可拖动、`native` 进入全屏原生终端、`exit` root 时降回 wct95） |
| `apps.h` | 多窗口应用集合：Terminal、Files、Editor、Calculator、Themes、Monitor、Clock、System、Settings、Help（另含 `games.h`、`paint.h` 两个新应用）；System/Help 文案已同步多用户与新应用 |
| `games.h` | **经典小游戏 App**（760x600 窗口，顶部三标签）：贪吃蛇（24x15，方向键/WASD、Space 暂停、R 重开，定时步进）、2048（4x4 合并、分数、胜负判断、R 重开）、扫雷（9x9/10 雷，首次点击安全、左键翻开/洪水展开、右键插旗、R 重开）；鼠标点击标签或按 1/2/3 切换 |
| `paint.h` | **画图 App**（560x380 16 色调色板画布）：按住左键连续绘制（实时局部刷新、笔刷圆点+DDA 连线）、细/中/粗笔刷（4/8/14）、橡皮、清空、C/E/B/1/2/3 快捷键 |
| `shell.h` | `wctsh`：**61 条命令**（含 `users/passwd/rename/lock/logout`、内嵌 Python 的 `mpy`、终端编辑器 `edit`/`nano`）、动态用户名提示符、真实 `ps`、路径化文件命令、Tab 补全、历史、**淡蓝色行内命令建议（→/End 接受）+ 原生块光标闪烁**、`gui`/`native`/`desk`、全屏原生终端 `run_terminal()` |
| `nano.h` | **类 nano 全屏终端文本编辑器**（`edit`/`nano`）：在 GUI 终端（gterm 字符网格）和原生 framebuffer 终端共用 `kputc/kclear` 全屏重绘；头部标题/修改状态、正文多行 + 横向滚动、底部状态与快捷键栏；支持 `^S`/F2 保存、`^O` 另存为（输入路径）、`^X` 退出（未保存时 Y/N/C 确认）、`^G`/F1 帮助、`^K`/`^U` 剪切/粘贴行、`^W` 循环搜索、`^C` 取消/行列提示；UTF-8 光标按字符移动、上下行按视觉列对齐；按当前用户权限检查只读（root 属主可看不可改）；保存后调用 `store_poll()` 持久化 |
| `desktop.h` | 桌面：壁纸 + 图标网格（11 应用 + ramfs 根目录文件夹/文件实时显示）+ 顶栏（`wct-os@用户`、主题/壁纸可点）+ **图标双击打开 / 长按 420ms 幽灵框拖动改位置 / 右键菜单**；多窗口合成主循环 `desktop_loop()`、返回码 1=原生终端 3=注销/锁屏；**持久化粘合层**：`store_boot_load()`（`dk_init()` 后读回快照并校验 CRC，恢复 ramfs/账户/主题/壁纸/图标坐标）、`store_poll()`（比较 live 与快照，有差异即写回，桌面每秒 tick、右键菜单后、终端每条命令后、设置修改后调用）、`store_sync()`（注销/关机/重启前强制写盘） |
| `wm.h` | **多窗口管理器（协同式协程，最多 6 窗，终端单实例）**：每窗独立离屏画布（12 MiB 池，缩放时按需重分配/复用并清空 WM_KEY）、112 KB 协程栈、z 序/焦点/最小化、**悬浮 Dock**（图标化无文字；默认固定 终端/文件/设置/帮助/游戏/画图，可右键桌面应用或文件固定/取消固定并持久化到 WCTSTORE；运行中显示红点、最小化隐藏显示红线；点击打开/切换/最小化；Dock 正下方独立红色关机按钮）、窗口幽灵框拖动 + **四边/四角幽灵框自由缩放（`wm_resize_mode`/`wm_resize`/`wm_apply_geom`，带各应用最小宽高与屏幕/Dock 边界约束，EV_RESIZE 通知应用重排）** + **最大化/还原（`wm_toggle_max`，工作区 1024x630，绿点/XP 蓝方块/双击标题栏/右键菜单，最大化后拖边自动退出最大化）**、每秒 tick（时钟窗刷新/终端光标闪烁/`store_poll()` 存盘）+ 约 12fps 游戏帧 tick（仅聚焦的游戏窗口收到 EV_TICK）、**紧凑右键菜单**（桌面/图标/窗口标题区/Dock 图标，图标右键可重命名/删除/固定，系统应用图标只有打开/固定/刷新）、模态输入对话框（新建/重命名） |
| `settings.h` | 设置应用：显示当前头像/用户名/真实 uid、**更换头像**（循环 6 个预设）、**自绘头像**（24x24 像素画编辑器：16 色/橡皮背景、点击或按住拖动上色、实时圆形预览、清空/保存并写入 WCTSTORE）、修改用户名（2-20 位字母数字_-、不能为 root、查重）、修改密码（当前/新/确认三栏）、主题/壁纸切换、锁定屏幕、注销登录；修改后立即写盘并提示 |
| `auth.h` | **多用户头像登录界面 + 注册页**：左侧用户卡片网格（头像+名字，含 root 管理员卡）、右侧大号头像/用户名/角色/密码框/登录按钮；方向键/Tab 选用户、鼠标点击；`+ 注册新用户` 进入注册卡（6 个预设头像 + 第 7 个 **自绘头像**入口，点击后进入 800x620 自绘编辑器卡：24x24 画布、16 色、拖动上色、实时预览、保存返回；用户名/密码/确认密码校验重名与长度，写入 WCTSTORE）；密码错误提示；单默认 `user` 无密码时仍开机直达桌面 |
| `lxabi.h` | 原生 Linux x86-64 ABI 兼容层（ELF64 加载器 + SYSCALL 分发，加载 busybox-static 模块） |
| `mp/` | **内嵌 MicroPython v1.23.0 移植层**：`mpconfigport.h`（BASIC 功能级、禁用浮点/math/io/time 以保持精简；启用 scheduler/KBD 中断/UTF-8 字符串/f-string/help）、`mphalport.h`、`qstrdefsport.h`、`Makefile`（经 Git Bash 调用 MinGW gcc 编译 `third_party/micropython` 核心为 123 个 COFF 对象到 `build_mpy/`）、`mp_port.inc`（`mp_hal_stdout_tx_strn`→`kputc`、`mp_hal_stdin_rx_chr`→PS/2 队列并映射方向键/Home/End/Del 为 VT100 序列、GUI 下调用 `ui_get_event()` 让出协程以实时合成终端画面、`mpy_vm_hook` 每 64 个分支轮询 Ctrl+C、1 MiB GC 堆、282 KiB 内核栈、`mp_lexer_new_from_file` 读取 ramfs、`gc_collect` 扫描内核栈） |
| `font8x16.h` / `zhfont.h` | ASCII 8x16 字体 / GB2312 点阵 |
| `linker-pe.ld` + `tools/pe2elf.py` | MinGW 无 ELF ld：PE 链接后转 Multiboot2 ELF64 |

构建：`powershell -File build-kernel.ps1` → `dist/WCT-OS-kernel.elf`，再用 `grub-mkstandalone` 打进 `boot_k/esp/EFI/BOOT/BOOTX64.EFI`，最后 `python linux\make_wct_image.py boot_k\esp dist\WCT-OS-2.0-USB.img 64`（GPT 两个分区：ESP FAT32 + 尾部 1 MiB `WCTSTORE` 持久分区，首扇区 magic `WCTSTORE2`，快照从下一扇区开始）。

## 桌面操作
- **开机与账户（多用户头像登录）**：默认只有普通账户 `user`（uid 1000）且**未设密码，开机不拦截、直接进桌面**；管理员 `root` 密码 `root`。当存在多个账户或任一账户设置了密码时，开机会显示头像+密码登录页：左侧选用户（含 root），右侧输入密码登录；`+ 注册新用户` 可选 6 种预设头像或第 7 个 **自绘头像**（24x24 调色板像素画，支持点击/拖动上色、实时圆形预览）并创建新账户（最多 8 个，2-20 位用户名+1-20 位密码，写入 WCTSTORE 重启保留）。设置 App 可更换预设或自绘当前账户头像、改用户名/密码；终端 `passwd`/`rename`/`users`/`su <用户>`/`logout` 同步支持。顶部/提示符显示 `wct-os@用户名`（如 `wct-os@alice`）。未检测到 `WCTSTORE` 时退回纯内存模式，照常可用但不保存。
- **持久化存储**：GPT 尾部 `WCTSTORE` 分区保存 `StoreImg` 快照（ramfs 文件/目录、多用户账户/头像/最后登录用户、主题、壁纸、桌面图标位置、Dock 固定项），带 CRC 校验；每秒 tick、右键菜单操作后、终端每条命令后、设置修改后自动写回，注销/关机/重启前强制 `store_sync()`；重启后文件、账户、主题、图标位置全部保留（QEMU 实测：q35 的 AHCI/SATA 盘，以及仅用 xHCI U 盘存储启动时的 USB BOT 路径均可挂载并写回）。
- **悬浮 Dock**：底部居中玻璃质感圆角条，只显示图标不显示文字；默认固定 终端/文件/设置/帮助/游戏/画图，右键桌面应用或文件可固定到任务栏/取消固定（存入 WCTSTORE，重启保留）；右键 Dock 图标可取消固定/关闭应用；运行中图标右下角红点，全部窗口隐藏时改为图标下方红线；红色电源按钮独立悬浮在 Dock 正下方，点击先保存再关机；开始菜单已移除。
- **鼠标**：移动指针；**双击桌面图标打开应用/文件夹/文件**（单击只选中）；**长按图标约 0.42 秒进入拖动**——2px 单色极简幽灵框跟随鼠标，松手后图标停在新位置；**右键菜单**为紧凑面板：桌面右键（新建文件夹/新建文件/刷新桌面/切换主题/切换壁纸/打开终端/系统设置/显示桌面/帮助）、用户文件夹/文件图标右键（打开/重命名/删除/刷新桌面，**系统应用图标没有改名和删除**，只有打开/刷新桌面）、窗口标题区右键（最小化/关闭窗口/关闭其他窗口/显示桌面）；**按住窗口标题栏拖动**同样为 2px 幽灵框；**拖动窗口四边或四角可自由缩放**（2px 幽灵框预览，松手后所有应用按新尺寸重排，终端/`mpy`/nano 会保留现有内容并重算行列；屏幕最外圈像素也能点到，贴边窗口的边框同样可抓）；**最大化/还原**可点标题栏绿色圆点（怀旧主题为红色 X 左侧蓝色方块）、双击标题栏或右键菜单“最大化/还原窗口”，最大化时可用绿色圆点/双击还原，直接拖边会退出最大化并恢复自由尺寸；关闭可点左上红色圆点、右上角 `×` 或按 `Esc`（终端红点/右上提示均可，等输入时拖动也不会留下旧边框或残影）
- **多窗口**：最多同时 6 个窗口（终端单实例，再次打开会置顶），每个窗口通过悬浮 Dock 的应用图标切换/最小化/还原（同应用多开时再次点击 Dock 图标恢复或隐藏其窗口），窗口各自保留状态与进程表条目，关闭窗口会清理对应任务
- **壁纸/主题**：`T` 切 11 套主题（顺序 … candy → 怀旧主题 → ubuntu；`theme` 命令也支持 `theme 怀旧主题` / `theme xp` / `theme 怀旧`）、`W` 切 4 种壁纸（怀旧主题下锁定为怀旧蓝天），也可直接鼠标点击顶栏“主题/壁纸”区域或使用设置应用/右键菜单。**怀旧主题**为 Windows XP Luna 风格：顶栏/任务栏蓝色渐变、绿色 WCT 开始按钮、蓝色渐变标题栏 + 红色 X 关闭按钮、米色窗口与经典按钮；进入该主题自动切到 Bliss 风格壁纸，切走时恢复星空壁纸
- **中文**：界面、终端、文件内容全部为中文，UTF-8 + 完整 GB2312 点阵
- **经典小游戏与画图**：桌面新增 `游戏`（贪吃蛇/2048/扫雷，标签或 1/2/3 切换；扫雷右键插旗）与 `画图`（16 色、3 档笔刷、橡皮/清空、按住拖动实时绘制）应用，Dock 默认已固定
- 方向键 / Tab 移动图标光标，Enter / 空格 / 数字键 1-9 打开应用（键盘方式保留；游戏/画图通过双击桌面图标打开）
- **用户态**：多账户 uid = 1000 + 账户序号（默认 `user`=1000，`alice`=1001...），root=0；终端内 `sudo su` 或 `sudo -i` 提权成 root，提示符变 `wct-os@root:~#`，`exit` 降回当前普通用户；`sudo <命令>` 单条提权；设置应用或 `rename <新名>`、`passwd <新密码>` 可改当前普通账户，属 root 的 `readme.txt`、`docs` 等需 sudo 才能改写
- **原生终端**：GUI 终端输入 `native` 退出到全屏文本终端，输入 `desk` 或 `gui` 返回图形桌面；原生终端里 `exit` 直接回桌面
- **桌面文件**：终端 `mkdir 文件夹`、`touch 文件`、`write 文件 内容`，或桌面右键“新建文件夹/新建文件”，或对用户图标右键“重命名/删除”，桌面图标立即更新；双击文件夹用 Files 进入，双击文件用 Files 查看内容，`edit`/`nano` 在终端里打开 nano 风格全屏编辑器
- **终端增强（GUI 终端与原生终端都有）**：光标块闪烁；输入时在光标后显示**淡蓝色行内命令建议**（只匹配首词，如输入 `ec` 显示 `ho`），按 `→` 或 `End` 接受整条命令，继续输入其它字母忽略；Tab 补全、↑↓ 历史仍保留
- **作者显示**：登录界面、系统信息窗口、桌面/帮助等处统一显示为 `aqtwWCT95 个人开发者`（不再出现工作室字样）

## Shell 命令（61 条）
```
help clear echo banner ver neofetch about date time uptime hw mem [free] cpu font
ls cd pwd cat write new touch cp rm mkdir edit nano run
theme calc history log ps pid kill pkg api apps
whoami id users passwd rename lock logout sudo su uname gui desk exit
beep sleep rand ping ifconfig dhcp mpy linux native lxrun reboot poweroff
```
- `ps` 读取 `proc.h` 实时任务表（运行应用时 PID/内存/状态实时变化）；`kill` 普通用户不能杀 PID≤3，`sudo kill` 可
- `ls` 按当前目录列出类型/权限/属主/名称；`cd`、`pwd` 支持 `..` 与绝对路径
- 行编辑：Tab 补全（命令/路径/主题名）、↑↓ 历史、←→/Home/End/Del、Ctrl+L 清屏
- ramfs 初始内容（根目录，属主）：`home`(root, 空目录)、`docs`(root, 空目录)、`readme.txt`(root 只读)、`hello.txt`(user/普通用户)、`note.txt`(普通用户)、`hello.py`(user/普通用户，内嵌 MicroPython 示例脚本：打印问候/中文/斐波那契)；挂载了 `WCTSTORE` 分区时，所有改动（含新建文件/文件夹、改名、编辑保存）均写回磁盘，重启保留
- `edit [file]` / `nano [file]` 打开 WCT nano 2.0 全屏终端编辑器（`^S`/F2 保存、`^O` 另存为、`^X` 退出并确认未保存修改、`^G`/F1 帮助、`^K`/`^U` 剪切粘贴行、`^W` 循环搜索、方向键/Home/End/Del/Backspace/Enter/Tab；文件不存在时先创建空文件；`readme.txt` 等 root 属主文件只读；保存立即 `store_poll()` 写盘）；桌面图形「编辑器」应用保留不变。`run <脚本>` 逐行执行 ramfs 脚本；`pkg`、`api` 保留脚本包/系统 API

## 内嵌 MicroPython（`mpy`）
- 内核直接链接 MicroPython v1.23.0 核心（`third_party/micropython/`，MIT 许可，见 `third_party/micropython/LICENSE`）；不是外部解释器，也不依赖 Linux 兼容层，实体机/离线都可用。
- 命令：
  - `mpy` → 进入交互式 REPL（`>>>` 提示符），可直接写表达式、变量、循环、函数、列表推导式等；`Ctrl+D` 退出回 wctsh，`Ctrl+C` 中断正在运行的 Python 代码。
  - `mpy hello.py` → 运行 ramfs 当前目录/绝对路径中的 `.py` 脚本（根目录自带 `hello.py` 示例，也支持 `cd` 后用相对路径）。
  - `mpy -c "print(1+2)"`（或无需空格的 `mpy -c print(1+2)`）→ 直接执行一段代码。
- REPL 支持 ↑↓ 命令历史、←→/Home/End 行编辑、Backspace；输出支持 UTF-8 中文（经 gterm/原生控制台点阵绘制）；GUI 终端中 REPL 通过协作式让出刷新画面，输出逐行可见。
- 资源：1 MiB 静态 GC 堆（`mp_heap`）、内核栈扩到 256 KiB、Python 递归限制 220 KiB；`mpy` 每次运行会重置 GC 与运行时状态，脚本异常打印 traceback 后返回 shell。
- 构建：`build-kernel.ps1` 会自动通过 Git Bash 调用 `kernel/mp/Makefile`，用 MinGW gcc 将 MicroPython 核心编译为 `build_mpy/*.o` 并与内核链接（新增 `-I kernel/mp -I build_mpy -I third_party/micropython` 及 `libgcc`）；若源码缺失可运行 `python tools/fetch_micropython.py` 重新拉取（GitHub API，MIT 源码子集 229 文件）。

## 已知问题 / 未完成
- **Windows 软件兼容层**：内核内尚未实现 PE 加载；`.wct` 脚本窗口 API 由 `run`/`pkg`/`api` 对应。
- `lxrun`（运行静态 Linux ELF，如 busybox）在进程收尾阶段仍会崩溃，Linux 兼容层未完全修好。
- **持久化存储的支持范围**：`disk.h` 支持 AHCI（SATA，含 64 位 ABAR）、旧 IDE PIO 和 xHCI USB 大容量存储（Bulk-Only Transport，512 字节扇区 U 盘，最多 4 个），无 NVMe 驱动，不支持 USB Hub 下的子设备。镜像尾部自带 `WCTSTORE` 分区；从 SATA 盘或 U 盘本身启动都能识别并持久保存，只有所有存储驱动均未找到分区时才退回纯内存。其余 1 MiB 存储分区之外的分区不可见，文件仍为 ramfs 语义（最多 16 项、单文件 1 KB）。
- **输入/显示兼容性**：键鼠支持 xHCI 根端口上的 USB HID boot 键盘/鼠标（含复合接收器）与 PS/2 8042 回退；不支持 EHCI/UHCI 老控制器与 USB Hub 级联。显示原生支持 1920x1080x32（含最大化全屏终端、窗口拖动/缩放，幽灵框缓存上限 2560x1600），并兼容 1600x900/1366x768/1024x768/800x600 的 32/24/16bpp GOP 帧缓冲；小于 1024x768 时按宽高比缩放。VRAM/MMIO 位于 4GB 以上时通过动态 2MiB 页映射访问。
- 窗口为**协同式**多窗口（最多 6 个，终端单实例，支持拖动、四边/四角自由缩放与最大化/还原，无重叠透明），协程在 ring0 内切换，并非 CPU ring3 抢占式调度；用户态为账户+权限+真实任务表。
- 账户名/密码/主题/壁纸/图标位置随 `StoreImg` 快照持久化（写盘成功后重启保留）；只有找不到 `WCTSTORE` 分区时才退回纯内存，重启恢复默认（user/无密码、root/root、rainbow 主题、星空壁纸、标准网格）。
- 桌面图标重命名仅限用户自己的文件夹/文件（root 属主的 home、docs、readme.txt 等只读项不显示重命名，只能以 root 登录操作）；输入对话框只支持 ASCII 键盘输入（QEMU/实体键盘），中文文件名请用终端或使用默认中文名创建。
- i386-pc/BIOS 引导未打包；仅 UEFI 启动。
- 编辑器可显示中文，键盘只能输入 ASCII（无中文输入法）。
- 目标机需 **UEFI 启动、关闭 Secure Boot**，显卡需支持 1024x768 以上 GOP 帧缓冲。
- U 盘写入：`dd if=dist\WCT-OS-2.0-USB.img of=\\.\PhysicalDriveN bs=4M`（管理员 PowerShell，先 `Get-Disk` 确认盘号，2GB U 盘足够）。