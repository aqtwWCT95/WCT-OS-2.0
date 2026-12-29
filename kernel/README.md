# WCT OS 2.0 内核速查（Kernel 1.0，Multiboot2）

本目录是 WCT OS 2.0 的全部内核源码。完整功能说明见 [`../README.md`](../README.md)，完整开发手册见 [`../docs/DEVELOPER.md`](../docs/DEVELOPER.md)。

## 源码模块

| 文件 | 职责 |
| --- | --- |
| `boot.S` | Multiboot2 头、32→64 位长模式引导、页表、GDT/IDT/TSS、SYSCALL、Ring3 入口、协程切换 |
| `kernel.c` | 内核入口与全局核心：帧缓冲、PS/2/USB 输入、Multiboot2 解析、PCI/USB/网络/存储初始化、桌面/终端主循环 |
| `gfx.h` / `font8x16_aa.h` / `zhfont.h` | 真彩图形库、抗锯齿 ASCII 字体、GB2312 16×16 点阵中文字库 |
| `wm.h` / `widgets.h` | 多窗口协程管理器、离屏画布、窗口缩放/最大化、幽灵框/完整拖动、打开关闭动画、脏矩形局部渲染、悬浮 Dock、右键菜单 |
| `desktop.h` | 壁纸、4 列桌面图标网格、图标拖动/右键、桌面主循环、设置与文件持久化粘合层 |
| `mouse.h` | 指针状态、事件队列、屏幕边界处理、窗口拖动区寄存器 |
| `icons.h` / `palette.h` / `wallpaper.h` | 应用与文件图标、11 套主题调色板（含 XP Luna 怀旧主题）、4 种壁纸 |
| `auth.h` / `avatar_edit.h` | 多用户头像横向轮播登录页、注册页、24×24 自绘头像编辑器 |
| `settings.h` | 设置 App：账户/密码/头像、主题/壁纸、窗口拖动方式、分辨率、锁屏注销 |
| `proc.h` | 用户账户、uid/root、`sudo`、真实任务表（最多 16 项） |
| `ramfs.h` | 内存文件缓存（24 项、单文件 512 KiB）、属主权限、FAT32 同步接口 |
| `fat32.h` | 真实 FAT32 文件系统驱动：BPB、簇链、LFN 中文长文件名、`/WCTUSER` 读写 |
| `store.h` | `WCTSTORE` 分区设置快照（版本/CRC），保存账户、头像、主题、壁纸、图标位置、Dock 固定项、拖动模式 |
| `pci.h` | PCI/PCIe 配置空间、32/64 位 BAR、全总线设备扫描 |
| `disk.h` | AHCI SATA、IDE PIO 备用、xHCI USB BOT 大容量存储、GPT 分区与 WCTSTORE 查找 |
| `usb.h` | xHCI（多主板扫描、BIOS/OS 握手、HID 键鼠、BOT 存储）、EHCI 伴生控制器 HID、USB 有线网卡（CDC ECM / RTL8152 系列 / ASIX） |
| `net.h` / `net_tcp.h` | e1000、RTL8139、RTL8168/8111 PCIe 驱动；ARP、IPv4、ICMP、DHCP、DNS、UDP、TCP、HTTP 客户端 |
| `browser.h` | HTML DOM 解析、CSS 解析/选择器、布局绘制、链接/按钮点击、滚动、下载、浏览器 App |
| `apps.h` / `games.h` / `paint.h` | 终端/GUI 应用集合；贪吃蛇/2048/扫雷；画图（自定义画布、缩放、保存 BMP）与 BMP 查看器 |
| `terminal_gui.h` / `gterm.h` / `shell.h` | Ubuntu 风格 GUI 终端、字符网格仿真器、wctsh 65 条命令、Tab 补全/历史/行内建议 |
| `nano.h` | 全屏 nano 风格终端编辑器（`edit`/`nano`） |
| `ime.h` / `pinyin.h` | 英文/中文拼音输入法（`Ctrl+Space` 切换）、413 音节与约 7470 候选字 |
| `power.h` | ACPI RSDP→FADT→DSDT `_S5_` 解析、ACPI S5 软关机与 reset 重启 |
| `ring3.h` / `uprog.S` | Ring3 CPL3 用户进程、独立 CR3 页表、4 GiB 用户地址空间、PIT 100Hz 抢占调度、int 0x80 |
| `lxabi.h` | Linux x86-64 ELF64 加载与 SYSCALL 兼容层（实验） |
| `mp/` | 内嵌 MicroPython v1.23.0 移植层：Makefile、`mpconfigport.h`、`mphalport.h`、`qstrdefsport.h`、`mp_port.inc` |
| `linker-pe.ld` / `linker.ld` | MinGW PE 链接脚本（经 `tools/pe2elf.py` 转 Multiboot2 ELF64） |

## 启动与主循环

1. GRUB2 standalone 显示 6 档分辨率菜单，读取 FAT32 根目录 `WCTRES.CFG`，默认 720p；
2. 加载对应 `WCT-<mode>.elf`（Multiboot2），`boot.S` 进入 64 位长模式；
3. `kernel_main` 解析帧缓冲/内存/ACPI tag，初始化显示、PCI、USB、网络；
4. `store_boot_load()` 挂载 FAT32 与 `WCTSTORE`，加载 `/WCTUSER`、账户与设置；
5. 默认账户 `user` 无密码时进入桌面，否则进入头像轮播登录页；
6. 桌面协程循环调度最多 6 个窗口；注销返回登录页，关机走 `power.h` 并先同步数据。

## 终端命令（65 条）

```text
help clear echo banner ver neofetch about date time uptime hw mem cpu font
ls cd pwd cat write new touch cp rm mkdir edit nano run
theme calc history log ps pid kill pkg api apps
whoami id users passwd rename lock logout sudo su uname gui desk exit
beep sleep rand ping ifconfig dhcp dns http wget
mpy ring3 linux native lxrun reboot poweroff
```

## 构建

```powershell
# 只编译内核 -> dist\WCT-OS-kernel.elf
powershell -NoProfile -ExecutionPolicy Bypass -File ..\build-kernel.ps1

# 编译内核 + GRUB standalone + 128 MiB U 盘镜像
powershell -NoProfile -ExecutionPolicy Bypass -File ..\build-usb.ps1 -SizeMB 128 -Output '..\dist\WCT-OS-2.0-USB.img'
```

依赖 MinGW-w64 gcc/ld/objcopy、Python 3、Git Bash、GRUB x86-64-EFI 工具；可用 `WCT_MINGW`、`WCT_PYTHON`、`WCT_BASH`、`WCT_GRUB_DIR` 指定路径。

## 主要限制

- 仅 UEFI 启动（关闭 Secure Boot）；无 NVMe 驱动；
- 不支持 WiFi/RTL8192FU、HTTPS/TLS；浏览器不支持 JavaScript 与完整 CSS 布局；
- 桌面 GUI 应用运行于 ring0 协同协程；Ring3 抢占式调度目前用于独立用户进程子系统；
- Linux ABI 兼容层为实验状态，Windows PE 兼容层未实现。

许可证：AGPLv3，见 [`../LICENSE`](../LICENSE)。