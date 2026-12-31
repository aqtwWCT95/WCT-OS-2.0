# WCT OS 2.0 开发手册

本手册面向需要修改内核、驱动、桌面、浏览器或构建镜像的开发者。项目为 **WCT OS 2.0 / Kernel 1.0**，采用 AGPLv3 许可证，仓库：<https://github.com/aqtwWCT95/WCT-OS-2.0>，官网：<https://aqtwWCT95.github.io/WCT-OS-2.0/>（源文件为 `docs/index.html`，GitHub Pages 从 `main` 分支 `/docs` 目录发布）。

> 说明：WCT OS 2.0 是原生 x86-64 内核，不是 UEFI 应用，也不是 Linux 发行版。除 `third_party/micropython` 外，内核代码全部位于 `kernel/` 并以头文件形式由 `kernel/kernel.c` 单编译单元包含。修改后必须保持 `-ffreestanding` 环境可编译。

## 1. 启动流程

```text
UEFI 固件
  └─ BOOTX64.EFI（GRUB2 standalone，内置 grub.cfg / 六份内核 / busybox / 字体）
       ├─ 读取 FAT32 根目录 WCTRES.CFG -> wct_default=0..5（默认 720p）
       ├─ menuentry：multiboot2 (memdisk)/boot/WCT-<mode>.elf
       └─ 跳转内核入口 _start（kernel/boot.S）
            ├─ 保存 Multiboot2 信息指针 -> 设置初始页表与栈（32→64 位长模式）
            ├─ 建立 GDT/IDT/TSS，启用 PIT 100Hz
            ├─ kernel_main（kernel/kernel.c）
            │    ├─ 解析 Multiboot2 tag：帧缓冲、内存图、ACPI RSDP、模块 busybox
            │    ├─ 初始化帧缓冲、动态恒等映射、PCI 扫描、网络、USB
            │    ├─ store_boot_load：dk_init → fat32_init(/WCTUSER) → 读 WCTSTORE 快照(CRC)
            │    ├─ 账户初始化：默认 user 无密码 → 直接桌面；否则进入登录轮播页
            │    └─ desktop_loop()：多窗口合成主循环（返回 1 原生终端 / 3 注销）
            └─ 关机/重启：power.h（ACPI S5 / ACPI reset）
```

关键点：

- **仅 UEFI 启动**，Secure Boot 需关闭；GRUB standalone 内含六个不同首选视频模式的内核，避免在操作系统内重建 GOP。
- GRUB 传入的 `multiboot2` 信息中帧缓冲类型、地址、分辨率、bpp 由 `kernel.c` 解析；内存映射用于确定堆/页表可用区域。
- 进入内核后不再调用 UEFI Runtime Services；ACPI 表通过 Multiboot2 ACPI tag 的 RSDP 获取。

## 2. 源码模块地图

| 文件 | 职责与要点 |
| --- | --- |
| `boot.S` | Multiboot2 头（720p 首选等由 `mkvideo.py` 按模式修改）；32→64 位切换；页表；GDT/IDT/TSS；Ring3 入口、PIT 抢占桩、`int 0x80`、`wct_ctx_switch` 协程切换 |
| `kernel.c` | 全局状态、帧缓冲抽象、字体与文字绘制入口、PS/2 输入、Multiboot 解析、PCI/USB/网络初始化、`kernel_main`、桌面/终端与登录循环 |
| `gfx.h`、`font8x16_aa.h`、`zhfont.h` | 真彩图形库、抗锯齿 ASCII 字体、GB2312 点阵中文字库 |
| `mouse.h` | 指针状态、绘制、`ui_get_event`、拖动区寄存器、屏幕边界处理 |
| `wm.h` | 多窗口协程管理器、每个窗口离屏画布、z 序/焦点、悬浮 Dock、缩放/最大化、拖动模式、动画与局部渲染调度、右键菜单、输入对话框 |
| `desktop.h` | 壁纸、4 列桌面图标网格、图标命中/拖动/右键、桌面主循环、`store_boot_load`/`store_poll`/`store_sync` |
| `widgets.h` | 圆角窗口框、按钮/输入框控件、幽灵框拖动 `ui_drag_run`、通知与关闭提示 |
| `icons.h`、`palette.h`、`wallpaper.h` | 图标、11 套调色板（含 XP Luna）、4 种壁纸生成与切换 |
| `auth.h`、`avatar_edit.h` | 登录页头像横向轮播、注册页、密码验证；24×24 自绘头像编辑器共享模块 |
| `settings.h` | 设置 App：账户/密码/头像、主题/壁纸、窗口拖动、分辨率、锁屏注销 |
| `proc.h` | 用户账户、uid/root、`sudo`、任务表（16 项）、应用启动/结束记账 |
| `ramfs.h` | 24 项、单文件 512 KiB 的内存文件缓存，属主权限，FAT32 后端挂载/同步入口 |
| `fat32.h` | FAT32 解析、簇链、LFN、目录修改、`/WCTUSER` 递归加载与同步 |
| `store.h` | `StoreImg` 快照（版本/CRC）与 1 MiB `WCTSTORE` 分区读写 |
| `pci.h` | PCI/PCIe 配置空间、BAR、全总线 class 扫描与日志 |
| `disk.h` | AHCI SATA、IDE PIO 备用、xHCI USB BOT 大容量存储，GPT `WCTSTORE` 查找 |
| `usb.h` | xHCI 与 EHCI 控制器、HID 键盘/鼠标、BOT 存储、USB 有线网卡（CDC ECM / RTL8152 / ASIX） |
| `net.h`、`net_tcp.h` | 网卡驱动与以太网/ARP/IPv4/ICMP/DHCP/DNS/UDP/TCP/HTTP |
| `browser.h` | HTML DOM 解析、CSS 解析与选择器匹配、布局、绘制、点击命中、下载、浏览器 App |
| `apps.h`、`games.h`、`paint.h` | 应用集合、贪吃蛇/2048/扫雷、画图与 BMP 导出/BMP 查看器 |
| `wctmeta.h`、`appstore.h`、`wctapp.h` | 自研 `.wctapp` 元数据/FNV 校验、HTTP 应用商店（`app` 命令）、WCT App Runtime v1 窗口宿主与脚本解释器 |
| `terminal_gui.h`、`gterm.h`、`shell.h` | GUI 终端、字符网格终端仿真器、wctsh 66 条命令与命令表 |
| `nano.h` | 全屏 nano 风格编辑器（`edit`/`nano`） |
| `ime.h`、`pinyin.h` | 中英文输入法状态机、拼音音节表与候选字库 |
| `power.h` | ACPI RSDP→FADT→DSDT `_S5_` 解析、软关机与重启 |
| `ring3.h`、`uprog.S` | Ring3 用户进程、独立 CR3、抢占调度与系统调用 |
| `lxabi.h` | Linux x86-64 ELF64 加载与 SYSCALL 兼容层（实验）；含 fbdev/evdev Linux GUI ABI（`/dev/fb0`、`/dev/input/event*`） |
| `gguf.h` | GGUF v2/v3 模型容器解析：FAT32 集群链流式读取、元数据 KV、张量目录、量化类型表与原始张量读取 |
| `mp/` | MicroPython 移植配置、Makefile 与端口胶水 `mp_port.inc` |
| `linker-pe.ld` | MinGW PE 链接脚本，之后由 `tools/pe2elf.py` 转 ELF64 |

## 3. 显示与图形

### 3.1 帧缓冲

- 支持 16/24/32bpp 与任意 RGB 位域；`fb_pixel`/`fb_fill`/`fb_getpx` 等封装底层像素格式。
- `≥1024×768` 使用 1:1 原生逻辑分辨率（逻辑宽高 = 面板宽高）；更小面板按宽高比缩放到 1024×768 逻辑画布。
- 超出 4 GiB 的 MMIO/VRAM 通过 `mm_ensure_mapped` 动态创建 2 MiB 恒等映射，支持大 BAR 的 PCIe/USB 控制器。
- 窗口内容画在各自的离屏渲染目标上（`rt_set`/`rt_clear`），合成时拷贝到屏幕；这是脏矩形局部重绘的基础。

### 3.2 脏矩形与动画

- `wm.h` 维护屏幕脏区；窗口打开/关闭/移动/Dock 过渡只重绘受影响矩形，并避免把旧内容留在合成缓存中，从而消除整屏闪烁和 Dock 黑框。
- Dock 采用半透明混色与滑入/缩放曲线；窗口可覆盖/穿过 Dock 区域。
- 动画按帧推进，但仅在变化区域提交像素。

### 3.3 主题、壁纸与字体

- `palette.h` 定义 11 套真彩调色板；`ui_is_xp()` 用于怀旧主题的 XP 风格控件与标题栏按钮。
- `wallpaper.h` 在首帧生成壁纸像素；`wp_cycle()` 循环，怀旧主题锁定 Bliss 风格。
- 英文 `font8x16_aa.h` 为预生成的 8×16 灰度抗锯齿位图（`tools/gen_aa_fonts.py` 生成）；中文 `zhfont.h` 为 16×16 GB2312 点阵，覆盖 7447 个字形。

## 4. 窗口管理器与桌面

### 4.1 窗口模型

- 最多 6 个窗口（`WM_MAX`），终端单实例；每个窗口拥有：

  - 112 KiB 协程栈与独立协程上下文（Windows x64 ABI：保存 `rbp/rbx/rdi/rsi/r12-r15`）；
  - 离屏画布（12 MiB 池按需分配/复用，缩放时重分配并清空 `WM_KEY`）；
  - 几何、最小宽高、标题、应用类型、焦点/z 序、最小化状态、进程任务 PID。

- 窗口通过协作式让出（`ui_wait`/事件队列）实现并发；每个应用函数是长生命周期循环，收到 `EV_RESIZE` 时重排、收到 `EV_TICK`（约 12 fps，仅聚焦窗口）时推进游戏帧，`WM_CLOSE` 时退出并清理任务。
- 缩放：`wm_resize_mode` 进入四边/四角幽灵框预览，`wm_resize`/`wm_apply_geom` 提交；最大化 `wm_toggle_max`（工作区 1024×630 逻辑坐标），最大化后拖边自动退出最大化。

### 4.2 拖动模式与输入路由

- 设置持久化字段 `store_img.drag_full` 控制标题栏拖动：`0`=幽灵框（2px 边框，松手落位），`1`=完整拖动（实时移动并重绘）。
- 桌面/窗口/控件按 z 序与命中区路由鼠标事件；`mouse.h` 提供窗口拖动区寄存器（`ui_drag_set/hit/reset`），等待输入的应用（如终端、nano、mpy）通过事件队列让出协程，拖动时不会残留旧边框。
- 输入法在按键进入应用/终端前由 `ime_filter()` 处理：`Ctrl+Space` 切换中/英；中文状态缓冲拼音并弹出候选栏，提交 UTF-8 字节；`ime_overlay_bounds`/`ime_draw_overlay` 只刷新候选栏所在小区域。

### 4.3 Dock 与桌面持久化

- Dock 固定项保存在 `store_img.dock_pins`；右键桌面应用/文件可固定或取消固定。点击 Dock 图标根据应用窗口状态执行打开/置顶/最小化/恢复；运行中红点、全部隐藏红线由 `wm.h` 按任务表与窗口状态计算。
- 桌面图标位置保存在 `store_img`；默认按 4 列网格排布，每屏行数随高度自适应；超出可视区域的用户文件可用滚动/文件应用访问。
- 关机按钮调用 `power_shutdown()` 前先 `store_poll()`/`store_sync()`，保证账户、设置与 FAT32 文件已落盘。

## 5. 存储栈与持久化

### 5.1 块设备与分区

- `pci.h` 在整个总线 0..255 扫描 class：`01/06`（AHCI/IDE）、`0C/03/30`（xHCI）、`0C/03/20`（EHCI）、网卡 class `02`。
- AHCI：解析 32/64 位 ABAR，遍历 32 个 SATA 端口，轮询命令完成并等待 `PxCI`/`PxIS`；实现 `READ DMA EXT`/`WRITE DMA EXT`；旧 IDE PIO 作为无 AHCI 时的备用。
- xHCI U 盘：`usb.h` 完成 Bulk-Only 传输（CBW → 数据阶段 → CSW），支持 `INQUIRY`、`READ CAPACITY(10)`、`READ(10)`、`WRITE(10)`；在 `disk.h` 注册最多 4 个 USB 设备。
- GPT 扫描：查找首扇区含 `WCTSTORE2` magic 的分区作为设置分区；FAT32 ESP 由 `fat32.h` 根据 GPT 分区表识别。

### 5.2 `WCTSTORE`

- 分区 1 MiB，首扇区保存 magic `WCTSTORE2`，快照位于后续扇区；`StoreImg` 带版本（当前 `STORE_VER=6`）与 CRC 校验，48 扇区对齐暂存。
- 保存：账户（最多 8 个，含密码与 24×24 自绘头像像素）、`active_user`、主题、壁纸、桌面图标位置（48）、Dock 固定项（12）、`drag_full` 等。
- 修改字段或布局时：更新结构体、递增 `STORE_VER`、同步 CRC 与读写路径，保证旧镜像重建后从默认值开始。

### 5.3 FAT32 与 RAMFS

- `fat32.h` 支持 512B 扇区、簇链、双 FAT、LFN（UTF-16LE ↔ UTF-8）、8.3 短名、目录追加/改写、簇分配/释放。
- 启动时递归将 `/WCTUSER` 加载到 RAMFS；RAMFS 变化由哈希检测，`store_poll()` 调用 `fat32_sync_user()` 重建 `/WCTUSER` 并复用低簇号。
- RAMFS 限制：最多 24 项、单文件 `RAMFS_SIZE=524288` 字节、名称 32 字节；属主权限（root 或属主可写删）。
- 新建/重命名/删除入口：终端 `mkdir/touch/write/rm/cp/nano`、桌面右键、文件应用；新增文件写入路径时必须触发同步。
- 分辨率偏好单独保存在 FAT32 根目录 `WCTRES.CFG`（GRUB 读取），与 `WCTSTORE` 分开。

## 6. USB 子系统

### 6.1 xHCI

- 支持多主板：按 PCI class 扫描所有 xHCI 控制器，识别 Intel/AMD/第三方厂商，处理 BIOS/OS 所有权握手（LEGSUP）、控制器复位、64 个 scratchpad、命令环与事件环。
- 端口枚举支持 FSE/HS/LS 设备，分配设备槽与输入/输出上下文；按接口解析 HID（键盘/鼠标 boot protocol，含复合设备多接口）和 USB 大容量存储（Bulk-Only）。
- 中断不可用或未接管时全部采用同步轮询：提交传输 → 轮询事件环 → 完成回调。新增传输类型需复用事件环完成匹配与超时/错误恢复逻辑。

### 6.2 EHCI 伴生控制器

- 某些主板（含 H410 等 Intel 平台）把 USB 2.0 物理端口路由给 EHCI 而非 xHCI；`ehci_bringup()` 对 class `0C/03/20` 控制器初始化，使用异步调度 QH/qTD 进行控制传输与周期性/异步 HID 轮询。
- 启动顺序：先 xHCI 枚举，若未找到 HID 再尝试 EHCI；PS/2 8042 作为最后回退。修改枚举逻辑时注意不要重复注册同一物理设备导致重复按键。
- 调试串口日志会输出 `xhci reset ok`、`no HID on first scan`、各端口 `psc/ccs` 等，可通过 QEMU `-serial file:test/ser.txt` 查看。

### 6.3 USB 有线网卡

- 位于 `kernel/usb.h`，支持 CDC ECM、RTL8152/8153/8155/8156/8157/8053/8055（bRequest 0x05 厂商寄存器访问，TX/RX 描述符格式按芯片类型区分）、ASIX AX88772/AX88179。
- 帧收发由 `net_poll()` 驱动，xHCI bulk IN/OUT 轮询；初始化后 `net_kind=NIC_USB`。
- 未实现 USB Hub 级联存储/WiFi 固件加载；RTL8192FU 等 WiFi 芯片不在当前支持范围。

## 7. 网络栈与 HTTP

### 7.1 分层

```text
应用：browser.h / shell.h(http,wget,ping,dns,ifconfig,dhcp)
  └─ net_http_get / net_dns / net_ping / net_dhcp
       └─ net_tcp.h：UDP + TCP 客户端（握手/窗口/重传/FIN）
            └─ net.h：IPv4 / ICMP / ARP / 以太网帧
                 ├─ PCI：e1000 / RTL8139 / RTL8168-8111
                 └─ USB：CDC ECM / RTL8152 / ASIX（usb.h）
```

- `net_poll()` 轮询网卡并把收到的帧送入协议栈；所有网络操作依赖主循环或等待循环中持续调用 `net_poll()`。
- DHCP 状态机：DISCOVER → OFFER → REQUEST → ACK，保存 IP/掩码/网关/DNS；`dns <host>` 使用 A 记录查询；`ping` 发送 ICMP Echo。
- HTTP 客户端位于 `net_tcp.h`：解析 `http://host[:port]/path`，建立 TCP 连接，发送 GET/重定向处理，响应写入 `net_web_buf`（约 1.2 MB），超时约 15 秒；HTTPS 返回 `-110`（未实现 TLS）。

### 7.2 调试

- `ifconfig` 显示网卡类型、MAC、IP、网关、DNS；`dhcp` 重新租约；`ping`/`dns`/`http` 可逐层定位故障。
- QEMU 测试用 `-nic user,model=e1000`（或 `WCT_NIC=user,model=rtl8139` 等）；串口日志包含 `NET kind/mac/ip/gw/dns`。
- 本地 HTTP 测试：在仓库根目录 `python -m http.server 8000 -d test/site`，浏览器访问 `http://10.0.2.2:8000/`（QEMU user 网络下 `10.0.2.2` 指向宿主机）。

## 8. 浏览器 HTML/CSS 引擎

`kernel/browser.h` 是自研标准 HTML/CSS 子集引擎，主要结构：

- `BrNode`（DOM 节点，池上限 `BR_DOM_MAX=4096`，根节点从 1 开始编号，0 用作无效值）；
- `BrStyle`（计算样式）、`BrRule`（CSS 规则，上限 `BR_RULE_MAX=512`）；
- `BrDraw`（绘制指令/布局片段，上限 `BR_DRAW_MAX=16000`）；
- `BrHit`（可点击区域，上限 `BR_HIT_MAX=256`）；
- 字符串/链接缓冲区（`BR_STR_MAX=131072`、`BR_HREF_MAX=32768`）。

流程：

1. `br_load(url)`：`net_http_get` 拉取 HTML（及 `<link rel=stylesheet>` 的 CSS）；
2. `br_parse_html`：解析标签、属性、HTML 实体、注释，跳过 `script/title/svg/canvas/iframe`，收集 `<style>`/`<link>` 样式；
3. `br_parse_css`：解析规则与声明；
4. `br_compute_styles`：按选择器（标签、`.class`、`#id`、逗号、后代/子）匹配并计算样式；**注意**祖先回溯必须在根节点停止（`anc > 0`），否则会死循环；
5. `br_layout_all`：块级/行内流、标题字号、段落、列表、表格、表单占位、图片占位；
6. `br_render`：绘制背景/边框/文字/控件占位与滚动条，记录 `BrHit`；
7. 点击命中：链接跳转/按钮点击/表单占位交互/下载。

限制：无 JavaScript、无 HTTPS、无完整 flex/grid/position、无伪类与属性选择器、不解码图片与音视频；新增属性时需同时在 CSS 解析、样式结构体和布局/绘制读取处补齐，避免布局计算读取未初始化字段导致卡死。修改后至少用本地测试站（`test/site/index.html`、`style2.css`、`page2.html`）回归卡片、表格、列表、表单占位与链接跳转。

## 9. 画图与 BMP

- `paint.h` 画布尺寸可调（16-1280 × 16-720），16 色调色板，笔刷 4/8/14 px，橡皮/清空；支持右键拖动/方向键平移和 `+/-` 缩放。
- 导出：`paint_export_bmp()` 生成标准 4bpp（16 色）BMP，写入 RAMFS 并同步到 FAT32 `/WCTUSER`；超 `RAMFS_SIZE` 会报错。修改画布格式时需同步 `bmp_draw_image()` 的 1/4/8/24/32bpp 解析。
- 查看：`wm_ent_files` 对 `.bmp` 调用 `app_bmp_view()`，桌面/文件双击不再按文本打开；查看器支持缩放/平移与错误提示。

## 10. Ring3 用户进程

- `boot.S` 定义 TSS 与 Ring3 中断/系统调用入口；`ring3.h` 初始化 GDT/IDT、每进程独立 PML4（用户区 4 GiB，`R3_VBASE=0x100000000`）、独立代码/数据/栈页，`UPROC_MAX=2`。
- PIT 100Hz 中断触发抢占调度；`int 0x80` 分发系统调用（输出等）；`uprog.S` 为 80 字节测试用户程序 blob。
- 终端 `ring3 [ticks]` 启动测试；注意桌面 GUI 窗口仍为 ring0 协同协程，不要假设 GUI 应用具备用户态隔离。
- 调试：异常处理桩输出向量/错误码/CR2；修改页表或 TSS 后需回归 `ring3 20` 与桌面/终端运行。

## 11. MicroPython 集成

- `third_party/micropython` 为 v1.23.0 源码子集（230 个文件，MIT）；`kernel/mp/Makefile` 使用 MinGW gcc 编译为 COFF 对象到 `build_mpy/`，由 `build-kernel.ps1` 通过 Git Bash 调用后与内核链接。
- `gpio`/浮点/`math`/`io`/`time` 等模块按需裁剪（见 `mpconfigport.h`）；保留 scheduler、Ctrl+C、UTF-8 字符串、f-string、help。
- 内存：静态 GC 堆 `mp_heap` 1 MiB、内核栈约 282 KiB、递归限制 220 KiB；`gc_collect` 扫描内核栈。栈/堆尺寸调整后需确认链接脚本布局与启动栈不重叠。
- 端口胶水 `mp_port.inc`：`mp_hal_stdout_tx_strn` → 控制台输出；`mp_hal_stdin_rx_chr` → PS/2/事件队列（方向键/Home/End/Del 映射为 VT100）；GUI 下调用 `ui_get_event()` 让出协程保持界面刷新；`mpy_vm_hook` 每 64 个分支轮询 Ctrl+C。
- 入口：`shell.h` 的 `mpy` 命令，支持 REPL、脚本文件与 `-c`。

## 12. 终端、nano 与 Shell

- `gterm.h` 维护字符网格（约 128×40）、光标、滚动、闪烁；窗口缩放 `gt_resize()` 按新行列重排并保留内容。
- `shell.h` 包含 `cmd_table`（66 条）与命令分发；解析器支持引号、路径展开（相对 RAMFS 当前目录）、Tab 补全（命令/路径/主题名）、历史、行内建议（首词匹配）。
- 新增命令：在 `cmd_table` 增加描述，并在命令分发链中实现处理；涉及文件修改需调用 `store_poll()`；涉及硬件/网络需处理无设备降级提示。
- `nano.h` 支持在 GUI 终端与原生 framebuffer 终端中全屏编辑：头/正文/状态栏、水平滚动、UTF-8 字符移动、`^S/^O/^X/^G/^K/^U/^W`，保存后调用 `store_poll()`。
- `terminal_gui.h`：Ubuntu 风格 GUI 终端，动态标题 `wct-os@用户: 路径 - WCT 终端`；`native` 进入全屏原生终端，`desk`/`gui` 返回桌面。
- 控制台持久化入口：`store_poll()` 检测 RAMFS 哈希/设置变化，写入 FAT32 与 `WCTSTORE`。

## 12.1 WCT 应用商店与 .wctapp 架构

WCT OS 2.0 的应用下载系统由独立仓库 **WCT-OS-Apps**（<https://github.com/aqtwWCT95/WCT-OS-Apps>，商店页 <https://aqtwWCT95.github.io/WCT-OS-Apps/>）和内核三个模块组成：

- `kernel/wctmeta.h`：`WctMeta` 元数据结构、`wct_parse_meta()` 解析 `WCTAPP 1` 头与 `key=value` 行，`wct_fnv1a()` 计算 32 位 FNV-1a 校验。
- `kernel/appstore.h`：实现 `cmd_app()` 及 `app search/install/list/info/run/remove/update/source`；下载走 `net_http_get()`（仅 HTTP），索引格式为 `WCTSTORE1` + `app|id|name|version|author|desc|file|size|fnv|icon|color|tag` 行；包写入 RAMFS `/apps/<id>.wctapp`，随 `store_poll()` 落盘到 FAT32 `/WCTUSER/apps/`。`source.txt` 保存自定义 HTTP 应用源；未设置时默认 `http://raw.githack.com/aqtwWCT95/WCT-OS-Apps/main/` 并回退 `http://api.allorigins.win/raw?url=...`（因为网络栈没有 TLS）。
- `kernel/wctapp.h`：`app_wctapp(fi)` 在窗口协程中运行 `.wctapp`，由 `WmApp` 的 `APP_WCTAPP` 宿主调度；解释 WCT App Script v1（`clear/text/heading/rect/circle/line/bar/button/变量赋值/if goto/goto/wait/exit`）。`wait` 接收 `EV_CLICK`、按键、`EV_DRAG/EV_RESIZE` 与每秒 `EV_TICK`（`wm_tick()` 对 `APP_WCTAPP` 发送）；`g_text_big()` 已支持 UTF-8 中文缩放标题。运行时提供内置变量 `rand`（xorshift32 伪随机 0~32767，种子来自 CMOS 时间与 uptime）和 `clicked`（点击事件为 1，其余事件为 0），便于实现游戏逻辑。
- `wm.h` / `apps.h` / `desktop.h`：桌面图标、文件管理器、Dock 固定项打开 `.wctapp` 时走 `APP_WCTAPP`；`app run` 设置 `pending_app_run`，桌面循环顶部消费后 `wm_open(APP_WCTAPP, fi)`。
- `kernel/ramfs.h` 提供 `ramfs_is_wctapp_name()` / `ramfs_is_wctapp()`。

### 自定义 .wctapp 包

```text
WCTAPP 1
id=myapp
name=我的应用
version=1.0.0
author=aqtwWCT95
desc=示例
icon=M
color=38BDF8
bg=0B1220
---
count = 0
draw:
clear 0B1220
heading 28 24 "我的应用" 7DD3FC 2
button 28 100 180 44 "点我 +1" inc accent
text 28 170 "计数: {count}" FBBF24
wait
goto draw
inc:
count += 1
goto draw
```

在 `WCT-OS-Apps` 仓库添加 `packages/<id>.wctapp`，并在 `index.wct` 填写实际字节数与 FNV-1a 即可；本地测试可用 `python tools/appserver.py 8080` 启动 HTTP 镜像，在 WCT OS 终端执行 `app source http://10.0.2.2:8080/`（QEMU 用户网络）或 `http://<宿主机IP>:8080/`（实体机局域网）。

## 13. 构建系统

### 13.1 编译内核：`build-kernel.ps1`

依赖与自动查找顺序：

- MinGW：`WCT_MINGW` → `C:\mingw64\bin` → PATH 中的 `gcc/ld/objcopy`；
- Python：`WCT_PYTHON` → 本机运行时路径 → PATH 中的 `python/python3`；
- Bash：`WCT_BASH` → `C:\Program Files\Git\bin\bash.exe` → `C:\Program Files\Git\usr\bin\bash.exe` → PATH 中 `bash`。

步骤：

1. 若 `third_party\micropython\py\mpconfig.h` 存在，则在 Git Bash 中执行 `kernel/mp/Makefile`（`make -j4`）生成 `build_mpy/*.o`；缺失时运行 `python tools/fetch_micropython.py` 重新拉取；
2. MinGW gcc 以 freestanding 参数编译 `kernel/boot.S` 与 `kernel/kernel.c`（单编译单元包含所有头文件）；
3. MinGW ld 以 `kernel/linker-pe.ld` 生成 `build_kernel/kernel.pe`，链接 MicroPython 对象与 libgcc；
4. `tools/pe2elf.py` 将 PE 转为 Multiboot2 ELF64 `dist/WCT-OS-kernel.elf`。

编译参数固定为 `-ffreestanding -fno-stack-protector -fno-builtin -mno-red-zone -mno-sse -mno-mmx -mno-80387 -O2 -Wall -Wextra ...`，因此内核代码不能使用浮点、SSE、标准库或宿主头文件。

### 13.2 生成镜像：`build-usb.ps1`

参数：`-SizeMB`（默认 128）、`-Output`（默认 `dist\WCT-OS-2.0-USB.img`）。依赖环境变量 `WCT_GRUB_DIR`（默认 `C:\grub`，需含 `grub-mkstandalone.exe` 与 `x86_64-efi/`）。

步骤：

1. 调用 `build-kernel.ps1`；
2. `tools/mkvideo.py dist\WCT-OS-kernel.elf build_kernel\video` 生成六个分辨率专用 ELF（修改 Multiboot2 首选视频模式与内核内默认分辨率常量）；
3. `grub-mkstandalone -O x86_64-efi` 打包 `BOOTX64.EFI`，内置：
   - `boot_k/grub.cfg`（启动菜单，读取 `/WCTRES.CFG`）；
   - `boot_k/grub_font.pf2`（GRUB 中文字体）；
   - `linux/esp/compat/bin/busybox`；
   - `linux/esp/compat/bin/lxgui`（`linux\build-lxgui.ps1` 构建的静态 Linux ELF64 GUI 演示）；
   - 六个 `WCT-720/768/900/1080/1440/1024.elf`；
   - 模块：`part_gpt part_msdos fat normal multiboot2 search search_fs_file configfile all_video gfxterm font`；
4. 写入 `boot_k/esp/WCTRES.CFG`：`set wct_default=0`（720p）；
5. `python linux/make_wct_image.py boot_k/esp <output> <SizeMB>` 生成镜像。

### 13.3 镜像布局

```text
LBA 0                 保护性 MBR
LBA 1                 GPT 头
LBA 2..33             GPT 分区表
分区 1（ESP，FAT32）   /EFI/BOOT/BOOTX64.EFI、/WCTUSER/…、/WCTRES.CFG
分区 2（WCTSTORE，1MiB）首扇区 "WCTSTORE2" magic + StoreImg 快照 + 备份
```

- FAT32 簇大小按镜像容量自动选择（≤64MiB 为 1 扇区/簇，≤128MiB 为 2 扇区/簇，≤256MiB 为 4 扇区/簇，更大为 8 扇区/簇）。
- 128 MiB 为推荐容量（BOOTX64.EFI 约 58 MB）；64 MiB 也可构建但剩余用户空间很小。
- 镜像不包含测试产物；`dist/`、`test/`、`build*/`、`third_party/*`（除 micropython 外）均被 `.gitignore` 忽略。

### 13.4 QEMU 运行与自动化测试

`run.ps1` 使用 OVMF（UEFI）、q35、e1000、xHCI USB 键鼠、gtk 显示启动 `dist\WCT-OS-2.0-USB.img`。

自动化测试脚本 `tools/mousetest.py`（依赖 Python Pillow 与 QEMU）：

```powershell
python tools\mousetest.py boot wait:11 shot:desktop
python tools\mousetest.py pos:392,254 click click wait:1 shot:browser
python tools\mousetest.py text:http://10.0.2.2:8000/ key:ret
```

- 命令：`boot`、`wait:<秒>`、`moveto:X,Y`、`pos:X,Y`、`move:dx,dy`、`click`、`rclick`、`down`/`up`、`wheelup`/`wheeldown`、`key:<QEMU 键名>`、`text:<文本>`、`shot:<名称>`；
- 默认连接 HMP 45455 / QMP 45456，启动 q35+OVMF，使用 `test/wctk.img`，串口日志写入 `test/ser.txt`，截图写入 `test/<名称>.png`；
- 环境变量：`WCT_NIC`（默认 `user,model=e1000`）、`WCT_NO_IDE`、`WCT_VGA`（默认 `-vga std`）、`WCT_QEMU_EXTRA`、`WCT_QEMU_DBG`；
- 鼠标坐标缓存于 `test/mouse_pos.json`，桌面图标中心约 `(56+112*col, 46+104*row)`。

本地浏览器测试：`python -m http.server 8000 -d test/site`，QEMU 内访问 `http://10.0.2.2:8000/`。

## 14. 扩展指南

### 14.1 新增桌面应用

1. 在 `wm.h` 的 `APP_*` 枚举中添加应用 ID，并在 `wm_ent_*` 表/分发中增加入口；如支持双击文件打开，在 `wm.h`/`desktop.h` 的文件打开逻辑中分派。
2. 在 `apps.h`（或独立头文件）实现 `static void app_xxx(void)`：调用 `proc_app_start()` 记账，进入窗口事件循环（`ui_get_event`）、处理 `EV_RESIZE`/`EV_TICK`/`WM_CLOSE`，退出时 `proc_app_end()`。
3. 在 `icons.h` 添加图标/名称，`desktop.h` 加入默认桌面项，`wm.h` 决定是否默认固定到 Dock。
4. 如需持久化状态，扩展 `store.h` 的 `StoreImg` 并递增 `STORE_VER`，同步 CRC 与 `store_poll()`；文件持久化统一走 RAMFS + `store_poll()`。

### 14.2 新增 Shell 命令

在 `shell.h` 的 `cmd_table` 增加 `{name, args, desc}`，并在命令分发处实现；文件类命令使用 RAMFS API，硬件/网络命令先判断设备是否存在；长耗时操作应继续调用 `net_poll()`/`ui_get_event()` 保持响应。

### 14.3 新增网卡驱动

- PCI 网卡：在 `net.h` 增加枚举与初始化、注册 MAC/收发回调，并接入 `net_init()` 与 `net_poll()`；
- USB 网卡：在 `usb.h` 识别 VID/PID、增加收发描述符格式与初始化，注册为 `NIC_USB`；
- 验证：`ifconfig` 能看到 MAC/IP，`ping 10.0.2.2`、`dns`、`http` 逐层通过。

### 14.4 扩展浏览器

- 新标签：在 `br_parse_html` 的标签分支中创建节点/设置样式，必要时在布局与绘制阶段处理；
- 新 CSS 属性：在 `BrStyle` 添加字段，`br_parse_css`/`br_compute_styles` 赋值，布局/绘制读取；注意未初始化字段（`memset` 清零）；
- 新控件/交互：绘制时登记 `BrHit`，点击分派处理链接/按钮/下载；保持祖先回溯在 root 停止，避免无限循环。

### 14.5 发布新 .wctapp 应用到应用商店

1. 在独立仓库 `WCT-OS-Apps` 的 `packages/` 新建 `<id>.wctapp`（`WCTAPP 1` 元数据 + `---` + WCT App Script v1）；
2. 计算字节数与 FNV-1a，在 `index.wct` 追加 `app|...` 行，并更新 `index.html` 的应用卡片（可选）；
3. 提交推送后，WCT OS 中执行 `app update` 即可更新已安装应用；若默认 HTTP 镜像缓存未刷新，可用 `app source` 切换到自建 HTTP 镜像。

## 15. 编码约束与排查建议

- **单编译单元**：所有 `kernel/*.h` 被 `kernel.c` 包含，内部函数使用 `static` 防止重名；新增头文件按依赖顺序包含，避免相互循环包含。
- **无标准库**：不能使用 `malloc/printf/memcpy` 等宿主库；使用内核已有 `memcpy` 风格函数与固定数组；不要引入浮点/SSE（编译参数禁用）。
- **栈空间有限**：MicroPython 栈约 282 KiB，窗口协程栈 112 KiB；大数组放全局/静态区，避免局部大数组导致栈溢出。
- **持久化一致性**：修改 RAMFS 或设置后调用 `store_poll()`；关机前已同步，但直接掉电仍可能丢失最近一次未轮询的改动。
- **分辨率联动**：新增/修改分辨率需同时更新 `boot_k/grub.cfg` 菜单、`build-usb.ps1` 的 `mkvideo.py` 模式列表、`settings.h` 的分辨率设置项、GRUB 的 `wct_default` 映射。
- **输入兼容性**：改动 USB 枚举后需分别验证 xHCI、EHCI 与 PS/2 路径，至少确认实体机 USB2.0 键鼠与 QEMU 自动化测试均能工作。
- **串口日志**：`screen`/`ser.txt` 中的 `xhci`、`EHCI`、`NET`、`FAT` 日志是实体机排查第一手信息；启动黑屏时先确认 GRUB 菜单与帧缓冲 tag。

## 16. 已知限制与路线图

- WiFi/RTL8192FU 及 WPA/WPA2 未实现；HTTPS/TLS 未实现（`app` 应用商店因此使用纯 HTTP 镜像/网关回退，并支持切换任意 HTTP 源）。
- 浏览器不支持 JavaScript、完整 CSS 布局、图片与音视频。
- 桌面 GUI 应用运行于 ring0 协同协程，尚未迁入 Ring3 抢占式用户态；Linux ABI 兼容层支持静态 ELF64 与 fbdev+evdev GUI（内置 `lxgui`），不支持 Ubuntu 动态链接 GTK/X11 程序；Windows PE 兼容层未实现。
- 无 NVMe 驱动；USB 存储未完整支持 Hub 级联；UEFI only。
- 后续可扩展方向：USB WiFi 固件与 802.11 管理、TLS、更多浏览器 CSS、AHCI/USB 热插拔、Ring3 GUI、持久化文件系统扩容。

## 17. 许可证

WCT OS 2.0 以 **AGPLv3** 发布，详见仓库根目录 [`LICENSE`](../LICENSE)。内嵌的 MicroPython 源码遵循其 MIT 许可证（见 `third_party/micropython/LICENSE`）；busybox 等第三方文件遵循各自许可证。