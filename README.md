# WCT OS 2.0

WCT OS 2.0 是一个从零编写的 **x86-64 原生操作系统**（内核 1.0）：由 GRUB2 以 Multiboot2 方式加载，进入 64 位长模式后完全使用自研内核、驱动与图形界面，不再调用 UEFI Boot/Runtime Services。它由 WCT-OS LTS 1.0 升级而来，但已重构为**可实体机 U 盘启动的完整系统**，并与原版 1.0 分为独立仓库维护。

- 项目仓库：<https://github.com/aqtwWCT95/WCT-OS-2.0>
- 官方网站：<https://aqtwWCT95.github.io/WCT-OS-2.0/>（源码位于本文档的 [`docs/`](docs/) 目录）
- 应用商店仓库：<https://github.com/aqtwWCT95/WCT-OS-Apps>（商店页：<https://aqtwWCT95.github.io/WCT-OS-Apps/>）
- 作者：aqtwWCT95（哔哩哔哩 aqtwWCT95）
- 许可证：**GNU Affero General Public License v3.0（AGPLv3）**，见 [`LICENSE`](LICENSE)
- 内核：WCT OS Kernel 1.0（C + x86-64 汇编，Multiboot2 / UEFI 启动）
- 默认分辨率：**1280×720（720p）**，开机可选 6 种分辨率
- 推荐镜像：128 MiB U 盘镜像 `dist/WCT-OS-2.0-USB.img`

![桌面与悬浮 Dock](docs/screenshots/desktop.png)

## 目录

- [快速开始](#快速开始)
- [功能总览](#功能总览)
- [桌面与交互](#桌面与交互)
- [内置应用](#内置应用)
- [终端与命令](#终端与命令)
- [WCT 应用商店与 .wctapp 架构](#wct-应用商店与-wctapp-架构)
- [多用户系统](#多用户系统)
- [文件系统与持久化](#文件系统与持久化)
- [硬件驱动](#硬件驱动)
- [网络与浏览器](#网络与浏览器)
- [用户态与兼容层](#用户态与兼容层)
- [源码结构](#源码结构)
- [构建](#构建)
- [开发文档](#开发文档)
- [已知限制](#已知限制)

## 快速开始

### 启动要求

- x86-64 UEFI 电脑，**关闭 Secure Boot**，开启 CSM 兼容与否均可（仅提供 UEFI 引导）；
- 显卡支持 GOP 帧缓冲，建议 1280×720 及以上；
- U 盘建议 **2 GB 及以上**（推荐直接使用 128 MiB 镜像）；
- 首次启动默认账户 `user`（无密码）会直接进入桌面；管理员 `root` 密码为 `root`。

### 烧录到 U 盘

先确认物理磁盘编号，不要选错系统盘：

```powershell
Get-Disk
# 管理员 PowerShell；N 为 U 盘 PhysicalDrive 编号
dd if=dist\WCT-OS-2.0-USB.img of=\\.\PhysicalDriveN bs=4M
```

也可以使用 Rufus 等工具以 **DD 镜像模式**写入。镜像采用 GPT 分区表：FAT32 ESP 分区（含 GRUB、多分辨率内核、`/WCTUSER` 用户文件）+ 尾部 1 MiB `WCTSTORE` 设置分区。

### QEMU 快速体验

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\run.ps1
```

`run.ps1` 默认启动 `dist\WCT-OS-2.0-USB.img`，使用 OVMF（UEFI）、q35、e1000 网卡与 xHCI USB 键鼠。

## 功能总览

| 模块 | 已实现能力 |
| --- | --- |
| 启动与内核 | Multiboot2、GOP 帧缓冲、32→64 位长模式、自建 GDT/IDT/TSS/页表、动态 MMIO 映射、ACPI S5 关机与重启 |
| 显示 | 16/24/32bpp GOP 帧缓冲、720p/768p/900p/1080p/1440p/1024×768 六档分辨率、720p 默认、设置中修改并持久化 |
| 桌面 | 11 套主题、4 种壁纸、4 列图标网格、桌面右键菜单、图标拖拽、半透明悬浮 Dock、Dock 固定、红点运行指示/红线隐藏指示、独立电源按钮 |
| 窗口 | 最多 6 个多窗口、四边/四角自由缩放、最大化/还原、幽灵框/完整拖动切换、打开关闭动画、脏矩形局部渲染 |
| 应用 | 终端、文件、编辑器、计算器、主题、监视器、时钟、系统信息、设置、帮助、小游戏、画图/BMP 查看器、浏览器、WCT 应用宿主 |
| 终端 | 66 条命令、Tab 补全、历史、行内建议、块光标闪烁、nano 风格全屏编辑器、脚本执行、包/API 演示、app 应用商店 |
| 多用户 | 最多 8 个账户、头像横向轮播登录、密码登录、用户注册、6 种预设头像 + 24×24 自绘头像、root/sudo 权限 |
| 输入法 | 内置离线拼音词库，中文/英文输入切换（`Ctrl+Space`），候选栏选择 |
| 文件系统 | 真实 FAT32 驱动（LFN 中文长文件名）、RAMFS 缓存 + `/WCTUSER` 落盘、`WCTSTORE` 设置快照（CRC 校验） |
| MicroPython | 直接链接 MicroPython v1.23.0 内核，`mpy` 交互式 REPL/脚本执行，离线可用 |
| 用户态 | Ring3 CPL3 用户进程、独立 CR3 页表、4 GiB 用户地址空间、PIT 100 Hz 抢占调度、`int 0x80` 系统调用 |
| 存储驱动 | PCI/PCIe、AHCI（SATA，含 64 位 ABAR）、IDE PIO 备用、xHCI U 盘 Bulk-Only 存储 |
| USB | xHCI（多主板 PCI 路由扫描、BIOS/OS 握手、复杂枚举）、EHCI 伴生控制器、USB HID 键鼠、PS/2 回退 |
| 网络 | e1000、RTL8139、RTL8168/8111 PCIe、USB 有线网卡（CDC ECM / RTL8152 系列 / ASIX）；ARP、IPv4、ICMP、DHCP、DNS、TCP/UDP、HTTP 客户端 |
| 应用商店 | 自研 `.wctapp` 应用包与 WCT App Runtime v1；HTTP 下载/校验/安装/搜索/更新/卸载，`/apps` 落盘到 FAT32 |
| 浏览器 | 自研 HTML/CSS 子集渲染器：DOM、选择器、常见 CSS、块/行内布局、表格、列表、表单占位、链接/按钮点击、页面跳转、下载 |
| 电源 | ACPI `_S5_` 解析实现真实软关机，ACPI reset 重启，QEMU/Bochs 端口回退 |

## 桌面与交互

### 开机与分辨率

- GRUB 开机菜单提供 6 个分辨率入口：**1280×720（默认）**、1366×768、1600×900、1920×1080、2560×1440、1024×768。
- 设置 App 中可修改分辨率：选择后写入 FAT32 根目录 `WCTRES.CFG`，下次开机自动选中该项（重启后生效）。
- 6 个分辨率对应 6 份分别预编译的多重引导内核，由 `tools/mkvideo.py` 注入 Multiboot2 首选视频模式参数。

### 桌面

- 32 位真彩色现代极简界面，窗口、终端、Dock、壁纸随分辨率自适应。
- 桌面图标 4 列网格：双击打开应用/文件夹/文件；单击选中；长按约 0.42 秒可拖动图标并持久化位置。
- 桌面右键菜单：新建文件夹、新建文件、刷新桌面、切换主题、切换壁纸、打开终端、系统设置、显示桌面、帮助。
- 文件图标右键：打开、重命名、删除、刷新、固定到 Dock；系统应用图标不可重命名或删除。
- 快捷键：`T` 切换主题、`W` 切换壁纸，方向键/Tab 移动图标选择，Enter/空格/数字键 1-9 打开应用。

### 主题与壁纸

- **11 套主题**：现代浅色/深色、海洋、森林、日落、糖果、霓虹、极光、Ubuntu 风、怀旧主题（Windows XP Luna 风格）等。
- **4 种壁纸**：星空、霓虹网格、柔和渐变、怀旧蓝天（Bliss 风格）；怀旧主题下锁定怀旧蓝天。
- 主题与壁纸可在设置 App、顶栏、桌面右键菜单或终端 `theme` 命令中切换。

### 字体与中文输入

- 英文使用抗锯齿 8×16 向量灰度字体（`font8x16_aa.h`），中文使用 16×16 点阵字库，覆盖完整 GB2312（6763 汉字 + 符号，`zhfont.h`）。
- 内置离线拼音输入法（`ime.h` + `pinyin.h`）：413 个音节、约 7470 个候选汉字。
- 在输入状态按 `Ctrl+Space` 在中文/英文之间切换；中文状态输入拼音显示候选栏，可用数字键/方向键选择，`Esc` 取消，状态指示显示“中/EN”。

### 悬浮 Dock

- 底部居中半透明玻璃质感 Dock，带渐显/缩放过渡动画，窗口可以经过并覆盖 Dock。
- 默认固定：终端、文件、设置、帮助、游戏、画图；右键桌面应用或文件可**固定/取消固定**，固定项写入 `WCTSTORE` 持久化。
- 应用运行中图标显示**红点**；应用窗口全部隐藏/最小化时显示**红线**；点击图标打开、切换或最小化应用。
- 开始菜单已移除；**红色关机按钮**独立悬浮在 Dock 正下方，点击先同步设置/文件再执行 ACPI 关机。

### 窗口管理

- 协同式多窗口管理器，最多同时 6 个窗口（终端单实例），支持 z 序、焦点、最小化、恢复与独立离屏画布。
- **拖动**：设置 → 外观与主题 → 窗口拖动，可在“幽灵框（2px 极简边框）”与“完整拖动（实时跟随）”之间切换，立即生效并持久化。
- **缩放**：按住窗口四边或四角自由缩放（幽灵框预览），松手后应用按新尺寸重排；支持各应用最小宽高与屏幕/Dock 边界约束。
- **最大化/还原**：标题栏绿色圆点（怀旧主题为蓝方块）、双击标题栏或右键菜单；最大化后拖边自动退出最大化。
- **动画与局部渲染**：窗口打开/关闭有缩放淡入动画；采用脏矩形局部合成，只重绘变化区域，避免整屏闪烁与 Dock 黑框。
- 关闭窗口：左上红色圆点、右上角关闭区域或 `Esc`；窗口等待输入时拖动不会留下残影。

## 内置应用

| 应用 | 说明 |
| --- | --- |
| 终端 | Ubuntu GNOME 风格 GUI 终端，可拖动/缩放，支持 `native` 进入全屏原生文本终端 |
| 文件 | 浏览 RAMFS/FAT32 用户目录，查看文本文件；双击 `.bmp` 自动进入图片查看器 |
| 编辑器 | 图形文本编辑器 |
| 计算器 | 四则运算与括号表达式计算 |
| 主题 | 预览并切换 11 套主题 |
| 监视器 | 系统状态监视 |
| 时钟 | 实时时钟窗口 |
| 系统 | 内核、CPU、内存、显示、存储、网络摘要 |
| 设置 | 用户名、密码、头像/自绘头像、主题、壁纸、窗口拖动方式、分辨率、锁屏与注销 |
| 帮助 | 按键与功能说明 |
| 游戏 | 贪吃蛇、2048、扫雷（标签或 1/2/3 切换；扫雷右键插旗） |
| 画图 | 16 色、3 档笔刷、橡皮、清空、自定义画布尺寸、缩放平移、保存 BMP、BMP 查看器 |
| 浏览器 | 地址栏、HTML/CSS 渲染、滚动、链接/按钮点击、页面跳转、页面/文件下载 |

### 画图与 BMP 图片

- 画布默认 16 色调色板，支持细/中/粗笔刷、橡皮、清空与按住拖动连续绘制。
- **自定义画布**：可设置 `16-1280 × 16-720` 像素的画布尺寸。
- **缩放平移**：`+`/`-` 缩放，右键拖动或方向键平移。
- **保存图片**：保存为标准 4bpp BMP 到 FAT32 `/WCTUSER`（默认 `paint.bmp`，可自定义文件名），电脑端可直接打开。
- **BMP 查看器**：桌面或文件应用双击 `.bmp` 打开图片查看器，支持缩放与平移，不再按文本打开。

### 浏览器

![浏览器加载标准 HTML/CSS 测试页](docs/screenshots/browser-html.png)

- 自研标准 HTML/CSS 子集渲染引擎（`kernel/browser.h`），用于替代早期只能抽取语义文本块的版本。
- **HTML**：DOM 树解析、标签/属性、HTML 实体、注释；跳过 `script`、`title`、`svg`、`canvas`、`iframe`；支持 `<style>` 内联样式表和 `<link rel="stylesheet">` 外链 CSS。
- **CSS**：标签、`.class`、`#id`、逗号选择器、后代/子选择器；颜色、背景、边框（含单边）、圆角、内外边距、百分比宽高、字体大小、行高、加粗、下划线、对齐、`display`、`white-space` 等。
- **布局与控件**：块级/行内流、标题字号层级、段落、链接、按钮、输入框/下拉框/多行文本占位、图片占位（alt 或“图片”）、表格、`ul/ol` 列表、滚动条、点击跳转链接/按钮。
- **下载**：可把当前页面或文件链接下载到 RAMFS/FAT32。
- **网络**：通过内置 HTTP 客户端加载 `http://` 页面，DHCP + DNS 自动解析域名；可加载本地站点、百度等 HTTP 站点。
- **限制**：不支持 JavaScript、HTTPS/TLS、完整 flex/grid/position、伪类、属性选择器、图片解码和音视频；复杂现代网页只能按基础结构渲染。

![浏览器点击链接跳转到第二页](docs/screenshots/browser-page2.png)

## 终端与命令

WCT OS 2.0 同时提供 GUI 终端（`terminal_gui.h`）、全屏原生终端（`native`）与 nano 风格编辑器（`nano.h`）。

### 终端特性

- 提示符 `wct-os@用户名: 路径`，支持动态用户名与路径显示；
- Tab 补全（命令/路径/主题名）、↑↓ 历史、←→/Home/End/Delete、`Ctrl+L` 清屏；
- 行内淡蓝色命令建议（→/End 接受）、块状光标闪烁；
- 窗口缩放时重排行列并保留已有内容；
- 支持中英文输入法（`Ctrl+Space` 切换）。

### 命令列表（68 条）

```text
help clear echo banner ver neofetch about date time uptime hw mem cpu font
ls cd pwd cat write new touch cp rm mkdir edit nano run
theme calc history log ps pid kill pkg app api apps
whoami id users passwd rename lock logout sudo su uname gui desk exit
beep sleep rand ping ifconfig dhcp dns http wget
mpy ring3 linux lxgui native lxrun gguf reboot poweroff
```

常用示例：

```text
help
ver
ls
nano hello.txt
mpy
mpy hello.py
mpy -c "print(1+2)"
app search
app install hello
app run hello
app list
app update
ring3 20
ping baidu.com
http http://example.com
wget http://example.com/index.html index.html
sudo su
poweroff
```

### nano 风格编辑器

- 命令 `edit [file]` / `nano [file]` 打开全屏终端编辑器，兼容 GUI 终端与原生终端。
- 快捷键：`^S`/F2 保存、`^O` 另存为、`^X` 退出（未保存时 Y/N/C 确认）、`^G`/F1 帮助、`^K`/`^U` 剪切/粘贴行、`^W` 循环搜索、`^C` 取消。
- 支持 UTF-8 中文、按字符移动光标、上下行按视觉列对齐；保存后自动同步到 FAT32 `/WCTUSER`。
- 支持属主权限检查：root 属主的 `readme.txt` 等文件普通用户只读。

## WCT 应用商店与 .wctapp 架构

WCT OS 2.0 内置自研应用下载系统：独立应用仓库 **WCT-OS-Apps**（<https://github.com/aqtwWCT95/WCT-OS-Apps>，商店页 <https://aqtwWCT95.github.io/WCT-OS-Apps/>）提供应用目录 `index.wct` 与 `packages/*.wctapp` 包，内核通过 `app` 命令在线下载、校验、安装并在窗口内运行。

### app 命令

- `app search [关键词]`：读取在线 `index.wct` 并列出应用；
- `app install <id|http://...>`：从应用源下载 `packages/<id>.wctapp`（或直接给 HTTP URL），校验索引中的字节数与 FNV-1a 后写入 `/apps/<id>.wctapp`；
- `app list` / `app info <id>`：查看已安装应用、元数据、大小与校验值；
- `app run <id>`：在 WCT App Runtime v1 窗口运行应用；桌面 / 文件管理器中双击 `.wctapp` 也可启动；
- `app update`：按在线索引更新全部已安装应用；
- `app remove <id>`：卸载；
- `app source [url|default]`：查看或设置应用源（仅 HTTP，可指向任意局域网/自有 HTTP 镜像），恢复默认用 `app source default`。

已安装应用和 `source.txt` 位于 RAMFS `/apps/`，随 `store_poll()` 同步到 FAT32 `/WCTUSER`，重启后保留。

### 自研 .wctapp 包格式

`.wctapp` 是 UTF-8 纯文本，由 `WCTAPP 1` 元数据（`id/name/version/author/desc/icon/color/bg` 的 `key=value` 行）、`---` 分隔行与 **WCT App Script v1** 脚本组成。索引 `index.wct` 以 `WCTSTORE1` 开头，每行格式：

```text
app|id|name|version|author|desc|file|size|fnv|icon|color|tag
```

WCT App Script v1 是声明式绘图指令 + 轻量整数 VM：`clear/text/heading/rect/circle/line/bar/button`、变量赋值与四则表达式、`if expr op expr goto label`、`goto`、`wait`、`exit`；文本支持 `{var}`、`{time}`、`{date}`、`{user}`、`{app}`，内置 `width/height/key/clicked/clickx/clicky/rand/sec/min/hour/day/month/year/uptime`（`rand` 为运行时 xorshift32 伪随机数，`clicked` 为点击事件标记）；`wait` 接收点击、按键、窗口缩放/拖动与每秒 `EV_TICK`。

示例与游戏应用：`hello`（Hello WCT）、`counter`（计数器）、`colorlab`（配色实验室）、`clock`（桌面时钟，每秒刷新）、`calc`（迷你计算器）；游戏类有 `guess`（猜数字）、`rps`（石头剪刀布）、`slots`（幸运老虎机）、`dice`（骰子比大小）、`mole`（打地鼠）。

内核实现：`kernel/wctmeta.h`（元数据/FNV）、`kernel/appstore.h`（HTTP 下载与 `app` 命令）、`kernel/wctapp.h`（WCT App Runtime 1 窗口宿主与脚本解释器）、`wm.h`（`APP_WCTAPP` 窗口、菜单与 `EV_TICK`）、`ramfs.h`（`.wctapp` 识别）。

### 应用源说明

当前网络栈为纯 HTTP，不能直接访问 GitHub Pages 的 HTTPS。默认应用源使用纯 HTTP 的 GitHub raw 镜像 `http://raw.githack.com/aqtwWCT95/WCT-OS-Apps/main/`，失败时回退到 `http://api.allorigins.win/raw?url=https%3A%2F%2FaqtwWCT95.github.io%2FWCT-OS-Apps%2F`。如网络受限，可把仓库部署到任意 HTTP 服务器（本地测试可用 `python tools/appserver.py 8080`，QEMU 内 `app source http://10.0.2.2:8080/`）。

## 多用户系统

- 最多 8 个账户；默认账户 `user`（uid 1000，无密码，首次开机直接进入桌面），管理员 `root`（密码 `root`）。
- **横向头像轮播登录页**：选中头像居中前凸，其余头像缩小变暗并挤在两侧、与选中头像部分重叠；点击两侧头像、箭头或 `←/→/Tab/↑↓` 切换用户，下方为密码框、登录按钮和注册入口。
- **注册新用户**：填写 2-20 位用户名与 1-20 位密码，可选 6 种预设头像或第 7 个“自绘头像”。
- **自绘头像**：24×24 像素画布、16 色调色板、点击/拖动上色、实时圆形预览，保存后写入 `WCTSTORE`，登录页、桌面与设置页同步显示。
- **设置 App**：修改用户名、修改密码（当前/新/确认）、更换头像、自绘头像、切换主题/壁纸、切换窗口拖动方式、选择分辨率、锁屏、注销。
- 终端同步提供 `whoami`、`id`、`users`、`passwd`、`rename`、`lock`、`logout`、`sudo`、`su`。
- 权限模型：普通用户 uid 1000+；root 为 0；`sudo <命令>` 单条提权，`sudo su`/`sudo -i` 进入 root shell，`exit` 降回普通用户。

## 文件系统与持久化

### FAT32 用户文件

- 自研真实 FAT32 驱动（`kernel/fat32.h`）：解析 BPB、FAT 双份、簇链、LFN UTF-16LE 中文长文件名、8.3 短名、目录枚举/追加/改写、簇分配与释放。
- 用户文件统一存放在 FAT32 分区 `/WCTUSER` 目录；桌面新建、重命名、删除，终端 `write`/`mkdir`/`nano`/画图保存都会自动同步回 FAT32，重启后重新加载。
- RAMFS 作为内存缓存：最多 24 项、单文件最大 512 KiB（`RAMFS_MAX=24`、`RAMFS_SIZE=524288`），支持层级目录、相对/绝对路径和属主权限。
- 从 SATA 或 U 盘启动时都会扫描 GPT 找到本系统的 FAT32 分区。

### WCTSTORE 设置分区

- GPT 第二个分区，1 MiB，首扇区 magic `WCTSTORE2`；保存 `StoreImg` 快照并带 CRC 校验。
- 持久化内容：多用户账户（用户名、密码、头像与 24×24 自绘像素）、最后登录用户、主题、壁纸、桌面图标位置、Dock 固定项、窗口拖动方式等。
- 未检测到 `WCTSTORE` 时设置退回内存默认值；文件系统不可用时用户文件退回内存示例。

### 分辨率配置

- FAT32 根目录 `WCTRES.CFG` 保存 `set wct_default=<0-5>`，GRUB 开机时读取并默认选中；重新构建镜像时重置为 720p（索引 0）。

## 硬件驱动

### 显示与输入

- GOP 帧缓冲支持 32/24/16bpp 与任意 RGB 位域；≥1024×768 时使用原生 1:1 逻辑分辨率，小面板按比例缩放。
- 支持 1920×1080、2560×1440 等高分屏；MMIO/VRAM 位于 4 GiB 以上时通过动态 2 MiB 页映射访问。
- **USB 键鼠**：xHCI 控制器（PCI class 0C/03/30 全总线扫描、多主板 PCI 路由、LEGSUP BIOS/OS 握手、scratchpad、命令/事件环、任意端口数、FSE/HS/LS 枚举）驱动 USB HID boot 键盘/鼠标，支持复合接收器与接口收集报告。
- **EHCI**：为把 USB 2.0 端口路由到 EHCI 伴生控制器的主板提供高速 HID 回退（QH/qTD 调度、控制传输、端口复位与枚举）。
- **PS/2**：8042 键盘/鼠标驱动作为传统回退；PS/2 与 USB 鼠标共享指针状态。
- 指针可移动到屏幕最外圈像素，贴边窗口边框仍可抓取；修复了屏幕最上方不可点击、窗口无法越过顶部的问题。

### 存储

- `pci.h`：PCI/PCIe CF8/CFC 配置空间读写、MEM+BUSMASTER 使能、32/64 位 BAR 解析、全总线 class 扫描。
- `disk.h`：AHCI（PCI/PCIe 全总线 class 01/06 → ABAR → SATA 端口 0..31、命令表/PRDT、READ/WRITE DMA EXT）；旧 IDE PIO 备用；xHCI USB 大容量存储 Bulk-Only Transport（最多 4 个设备，SCSI INQUIRY / READ CAPACITY / READ(10) / WRITE(10)）。
- 无 NVMe 驱动；USB 大容量存储基于 xHCI 根端口设备。

### 电源

- `power.h`：通过 Multiboot2 ACPI tag/RSDP 查找 RSDT/XSDT → FADT → DSDT，解析 `_S5_` 包并向 PM1a_CNT/PM1b_CNT 写入 `SLP_TYP | SLP_EN` 实现真实 ACPI S5 软关机；ACPI reset 重启；无 ACPI 时回退 QEMU/Bochs 端口。
- 关机前会同步文件与设置，Dock 下方电源按钮与终端 `poweroff`/`reboot` 均走该路径。

## 网络与浏览器

### 网卡驱动

- **PCI 有线网卡**：Intel e1000 系列（82540EM/82541/82545/82574L/82583/I217/I219）、Realtek RTL8139（IO 端口）、Realtek RTL8168/8111/8101/8102/8105/8169 PCIe（MMIO）。
- **USB 有线网卡**：CDC ECM（QEMU `usb-net`）、Realtek RTL8152/8153/8155/8156/8157/8053/8055、ASIX AX88772/AX88778/AX88179。驱动位于 `kernel/usb.h`，通过 xHCI Bulk IN/OUT 轮询收发帧。
- **不支持 WiFi**：RTL8192FU 等 USB WiFi 需要固件加载、802.11 管理与 WPA 认证，当前版本尚未实现；`ifconfig` 会明确提示 WiFi 未启用。

### 协议栈

`kernel/net.h` + `kernel/net_tcp.h` 实现：

- 以太网帧收发、ARP 请求/应答/缓存；
- IPv4 收发与校验、ICMP Echo（`ping`）；
- DHCP 客户端（DISCOVER/OFFER/REQUEST/ACK，获取 IP/掩码/网关/DNS）；
- DNS 解析（A 记录）；
- UDP 收发与 TCP 客户端（三次握手、滑动窗口收发、重传、FIN/RST 处理）；
- HTTP 客户端：`net_http_get(url, out, cap, &len, &err, errcap)`，支持重定向与超时（约 15 秒），网页缓冲区约 1.2 MB。
- 终端命令：`ifconfig`、`dhcp`、`dns <host>`、`ping <host>`、`http <url>`、`wget <url> [file]`。

### 已知网络限制

- **仅支持 HTTP 明文**；HTTPS/TLS 未实现（请求返回错误码 `-110`）。
- 无 WiFi/802.11/WPA/WPA2 支持。
- 无 PPPoE、IPv6、DHCP 服务端、代理与 VPN。

## 用户态与兼容层

### Ring3 抢占式用户进程

- `ring3.h` + `uprog.S`：GDT/TSS/IDT 初始化、每进程独立页表（用户区 4 GiB，代码/数据/栈独立页，最多 2 个用户进程）、PIT 100 Hz 抢占调度、`int 0x80` 系统调用、异常诊断桩。
- 终端执行 `ring3 20` 可启动 2 个 CPL3 用户进程，输出 `Hello from RING 3!` 并打印抢占切换次数，结束后返回桌面。
- 账户、权限与真实进程表（`proc.h`，最多 16 个任务）贯穿终端与桌面应用；`ps`、`pid`、`kill` 读取真实任务表。
- **边界**：桌面 GUI 应用本身仍运行在 ring0 协同式协程中；Ring3 目前作为独立用户进程子系统验证抢占调度与地址空间隔离。

### MicroPython

- 内核直接链接 **MicroPython v1.23.0**（`third_party/micropython/`，MIT 许可，随仓库提供完整源码），不依赖 Linux 兼容层或外部解释器，离线可用。
- `mpy` 进入交互式 REPL；`mpy file.py` 运行 RAMFS 中的脚本；`mpy -c "..."` 直接执行代码。
- 支持表达式、变量、循环、函数、列表推导式、f-string、UTF-8 中文输出；REPL 支持 ↑↓ 历史、左右/Home/End 行编辑；`Ctrl+C` 中断、`Ctrl+D` 退出。
- 资源：1 MiB 静态 GC 堆、282 KiB 内核栈、递归限制 220 KiB；每次运行重置 GC 与运行时状态。

### Linux ABI 兼容层（实验）

- `lxabi.h`：ELF64 加载器 + SYSCALL 分发，`linux`/`lxrun` 命令可尝试运行随 ESP 打包的 busybox 静态程序与内置 applet。
- **Linux GUI 兼容层（fbdev + evdev）**：
  - 内核提供 Linux 兼容的 `/dev/fb0`（`mmap` 线性 XRGB8888 帧缓冲、`FBIOGET_VSCREENINFO`/`FBIOGET_FSCREENINFO`）与 `/dev/input/event0`（键盘）、`/dev/input/event1`（鼠标，`REL_X/Y`、`BTN_LEFT/RIGHT/MIDDLE`、滚轮、`EV_SYN`），标准 `struct input_event` 与 `O_NONBLOCK` 语义。
  - 内置静态 Linux ELF64 GUI 演示/运行时：终端执行 `lxgui`（或 `linux gui`）即可进入 Ubuntu 风格窗口界面，包含 About / Paint / Motion 页面，可鼠标点击按钮、拖动窗口、选择调色板与笔刷、拖动画线、查看 60 FPS 局部刷新动画，`ESC` 或 Dock 的 `X` 退出回 WCT 桌面。
  - 支持从 FAT32/桌面加载外部静态 ELF64 GUI 程序：`lxgui app.elf`（限 RAMFS 可读、≤512 KiB）。应用通过自定义 ioctl `0x40105701`（`WCTFB_FLUSH_RECT`，参数 `int[4]={x,y,w,h}`）只刷新脏矩形，降低整屏拷贝抖动。
  - 键盘 `1/2/3/Tab/C/ESC` 与鼠标均可操作；鼠标事件按 `EV_SYN` 聚合后交给应用，绘制线条平滑。
  - **边界**：目前仅支持静态链接的 Linux ELF64（ET_EXEC），无动态链接器/glibc/Ubuntu rootfs/X11/Wayland，因此不能直接运行 Ubuntu 动态链接的 GTK/GNOME 程序；后续可补动态加载器与图形库栈。
- 该层为实验性兼容层，并非完整 Linux 用户态；部分 busybox 程序收尾阶段仍可能崩溃。
- Windows PE 软件兼容层尚未实现。

### 内嵌 AI：GGUF 模型兼容层

- `kernel/gguf.h`：GGUF v2/v3 容器解析与张量目录层，支持从 FAT32 直接流式读取（绕过 RAMFS 单文件 512 KiB 限制），可直接读取 `/WCTUSER` 或 ESP 根目录中的大型 `.gguf` 文件。
- 终端命令：
  - `gguf info [model.gguf]`：显示模型名称、架构、上下文长度、嵌入维度、层数、头数、词表、量化类型及张量统计；不填文件名时自动查找 `/WCTUSER` 或 ESP 根目录第一个 `*.gguf`。
  - `gguf list [model.gguf]`：列出全部张量名称、维度、GGML 类型、偏移与字节数。
  - `gguf check [model.gguf]`：校验张量边界并采样读取张量数据，验证 FAT32 集群链流式读取正常。
- 量化类型表覆盖 F32/F16/BF16、Q4_0/Q4_1/Q5_0/Q5_1/Q8_0/Q8_1、Q2_K/Q3_K/Q4_K/Q5_K/Q6_K/Q8_K 及常见 IQ 系列；提供 `gguf_read_tensor_raw` 按需读取张量原始字节。
- 当前状态：**GGUF 容器/元数据/张量目录/数据读取层已完成**；分词器与 Transformer 推理内核将在拿到具体模型文件后按模型架构接入。

## 源码结构

```text
wctos-multicolor-lcs/
├─ build-kernel.ps1        # 编译 Multiboot2 内核（含 MicroPython）
├─ build-usb.ps1           # 生成 GRUB standalone 与可启动 U 盘镜像
├─ run.ps1                 # QEMU/OVMF 启动脚本
├─ boot_k/
│  ├─ grub.cfg             # 开机分辨率菜单与 WCTRES.CFG 读取
│  └─ grub_font.pf2        # GRUB 中文字体
├─ kernel/
│  ├─ boot.S               # Multiboot2 头、64 位引导、GDT/IDT/TSS、SYSCALL、Ring3 入口
│  ├─ kernel.c             # 内核核心：帧缓冲/内存/PCI/USB/网络/存储/桌面主循环
│  ├─ gfx.h / font8x16_aa.h / zhfont.h
│  ├─ wm.h / desktop.h / widgets.h / mouse.h / icons.h / palette.h / wallpaper.h
│  ├─ auth.h / avatar_edit.h / settings.h / proc.h / ramfs.h
│  ├─ pci.h / usb.h / disk.h / fat32.h / store.h
│  ├─ net.h / net_tcp.h / browser.h
│  ├─ apps.h / games.h / paint.h / terminal_gui.h / gterm.h / shell.h / nano.h
│  ├─ wctmeta.h / appstore.h / wctapp.h  （.wctapp 元数据、应用商店与 WCT App Runtime）
│  ├─ ime.h / pinyin.h / power.h / ring3.h / uprog.S / lxabi.h
│  ├─ mp/                  # MicroPython 移植层（Makefile、mpconfigport.h 等）
│  ├─ linker-pe.ld / linker.ld
│  └─ README.md            # 内核模块速查
├─ third_party/micropython/ # 内嵌 MicroPython 源码（MIT）
├─ linux/
│  ├─ make_wct_image.py    # GPT + FAT32 ESP + WCTSTORE 镜像生成
│  └─ esp/                 # busybox 等随 ESP 打包的文件
├─ tools/
│  ├─ pe2elf.py            # MinGW PE → Multiboot2 ELF64
│  ├─ mkvideo.py           # 生成 6 种分辨率的视频模式内核
│  ├─ gen_aa_fonts.py      # 生成抗锯齿 ASCII 字体
│  └─ mousetest.py         # QMP 驱动的 QEMU 自动化测试/截图
├─ docs/
│  ├─ DEVELOPER.md         # 完整开发手册
│  └─ screenshots/         # 桌面与浏览器截图
├─ README.md
└─ LICENSE                # AGPLv3
```

## 构建

### 环境要求

- Windows 10/11 + PowerShell 5.1 或 7；
- **MinGW-w64 x86-64**：`gcc`、`ld`、`objcopy`（需支持 `-m i386pep`）；
- **Python 3**；
- **Git Bash**：用于调用 `kernel/mp/Makefile` 编译 MicroPython 核心；
- **GRUB x86-64-EFI 工具**：`grub-mkstandalone` 及 `x86_64-efi/` 模块目录。

可选环境变量：

| 变量 | 作用 |
| --- | --- |
| `WCT_MINGW` | MinGW `bin` 目录（默认自动查找 `C:\mingw64\bin` 或 PATH） |
| `WCT_PYTHON` | 指定 `python.exe` |
| `WCT_BASH` | 指定 Git Bash `bash.exe` |
| `WCT_GRUB_DIR` | 含 `grub-mkstandalone.exe` 与 `x86_64-efi/` 的目录（默认 `C:\grub`） |
| `WCT_QUIET` | 非空时减少构建日志 |

### 编译内核

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-kernel.ps1
```

流程：Git Bash 调用 `kernel/mp/Makefile` 编译 MicroPython → MinGW 编译 `boot.S` 与 `kernel.c` → PE 链接 → `tools/pe2elf.py` 转为 Multiboot2 ELF64，输出 `dist\WCT-OS-kernel.elf`。

### 生成 U 盘镜像

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build-usb.ps1 -SizeMB 128 -Output 'dist\WCT-OS-2.0-USB.img'
```

脚本会：

1. 调用 `build-kernel.ps1` 编译内核；
2. 用 `tools/mkvideo.py` 生成 720/768/900/1080/1440/1024 六份 ELF；
3. 用 `grub-mkstandalone` 打包 `BOOTX64.EFI`，内置 `grub.cfg`、busybox、GRUB 字体与六份内核；
4. 写入 `WCTRES.CFG` 默认 720p；
5. 用 `linux/make_wct_image.py` 生成 GPT + FAT32 ESP + 1 MiB `WCTSTORE` 镜像。

### 烧录到 U 盘

见[快速开始](#烧录到-u-盘)。注意 `dd` 会直接覆写物理磁盘，务必先确认 `PhysicalDriveN` 对应 U 盘。

## 开发文档

完整开发手册见 [`docs/DEVELOPER.md`](docs/DEVELOPER.md)，包含：

- 源码架构与启动流程；
- 内核各子系统（显示、窗口、输入法、存储、USB、网络、浏览器、Ring3、MicroPython）的实现说明；
- 构建链、镜像布局、QEMU 自动化测试方法；
- 新增应用/驱动/HTML 标签或 CSS 属性的扩展指南；
- 已知限制与路线图。

内核模块速查见 [`kernel/README.md`](kernel/README.md)。

## 已知限制

- **仅支持 UEFI 启动**，需关闭 Secure Boot；不提供 Legacy BIOS 引导。
- **WiFi/RTL8192FU 未实现**；仅支持有线 PCI/USB 网卡。
- **HTTPS/TLS 未实现**；浏览器与 `http`/`wget` 仅支持 HTTP。
- 浏览器不支持 JavaScript、完整 flex/grid/position、伪类/属性选择器、图片解码与音视频。
- 桌面 GUI 应用运行在 ring0 协同式协程中；Ring3 抢占式调度目前用于独立用户进程子系统。
- Linux ABI 兼容层为实验状态，部分 busybox 程序收尾可能崩溃；已支持静态 ELF64 的 fbdev+evdev GUI 程序（内核内置 `lxgui` 演示），但不支持 Ubuntu 动态链接 GTK/X11 程序；Windows PE 兼容层未实现。
- 内嵌 AI 目前完成了 GGUF 容器与张量读取基础层，尚未接入分词器/推理内核；需提供目标 GGUF 模型后完成推理适配。
- 无 NVMe 驱动；USB 大容量存储基于 xHCI 根端口，未完整支持 USB Hub 级联存储设备。
- FAT32 用户空间受镜像容量与 RAMFS 缓存限制（最多 24 项、单文件 512 KiB）。
- 开源协议为 **AGPLv3**，修改与分发需遵守 AGPLv3 条款。