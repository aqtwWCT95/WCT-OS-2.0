# WCT OS 2.0（原版 WCT-OS LTS 1.0 的 2.0 大版本，仅在 wctos-multicolor-lcs 子目录内构建）

> 2.0 版已改为自带内核的原生 Multiboot2 操作系统（Kernel 1.0），源码拆分在 `kernel/` 下十余个头文件，
> 详见 `kernel/README.md` 与下文保留的 LTS 1.0 原始说明（旧版说明仅作参考，2.0 的功能与差异以 kernel/README.md 为准）。
> 最终可启动镜像：`dist/WCT-OS-2.0-USB.img`（128 MiB，GPT + FAT32 ESP + 1 MiB WCTSTORE 设置分区，UEFI 启动，dd 写入 2GB U 盘即可）。
>
> **MicroPython 用法**：终端输入 `mpy` 进入 REPL（Ctrl+D 退出、Ctrl+C 中断）；`mpy hello.py` 运行根目录自带示例脚本（含中文输出与斐波那契）；`mpy -c "print(1+2)"` 直接执行代码。MicroPython v1.23.0 源码随仓库放在 `third_party/micropython/`（MIT，许可证保留），`build-kernel.ps1` 会自动用 Git Bash + MinGW 编译并链接进内核，无需额外安装。
>
> 当前 2.0 已包含：**内嵌 MicroPython v1.23.0 运行时**（直接链接进原生内核，`mpy` 进入 REPL、`mpy hello.py` 运行 ramfs 中的 Python 脚本、`mpy -c "print(1+2)"` 直接执行代码；支持中文输出、列表/字典/推导式、Ctrl+C 中断、Ctrl+D 退出，GUI 终端与原生终端都能用；源码在 `third_party/micropython/`（MIT），移植层在 `kernel/mp/`）、**多用户头像登录 + 注册**（登录页为横向头像轮播：选中大头像居中前凸、外圈高亮，其余头像挤在两侧并被部分遮挡；点击两侧头像或左右箭头切换，下方居中密码登录卡片；支持 `+ 注册新用户` 选择 6 种预设头像或第 7 个 **自绘像素头像（24x24 调色板，点击/拖动绘制）** 并创建最多 8 个本地账户；默认仅 `user` 未设密码时开机不拦截直达桌面；密码只在登录后的设置/终端修改；root 密码 root；设置 App 可更换预设头像、**自绘头像**/改用户名/改密码）、**真实 FAT32 文件系统**（自研 FAT32 驱动挂载 GPT 的 FAT32 分区，用户文件/文件夹递归保存在 `/WCTUSER` 目录，支持 LFN 中文名、簇链分配/释放、FAT 双份写；`mkdir`/`write`/`nano` 保存后自动同步到真实 FAT32 并从桌面消失/出现即时可见，重启后直接从 FAT32 加载）、**WCTSTORE 设置持久化**（GPT 尾部 1 MiB `WCTSTORE` 分区只保存账户/头像/主题/壁纸/桌面图标位置/Dock 固定项/窗口拖动方式快照，带 CRC 校验；用户文件不再塞进内存快照）、**RING 3 抢占式用户进程子系统**（GDT/TSS/IDT、PIT 100Hz 抢占调度、每进程独立 CR3 页表与用户/内核页隔离、int 0x80 系统调用、异常处理；终端 `ring3 20` 可实测 2 个 CPL3 用户进程并发执行与页表切换；桌面 GUI 窗口仍为 ring0 协作式协程，二者独立）、**实体机硬件驱动**（PCI/PCIe 配置空间与 64 位 BAR、AHCI、xHCI + USB HID 键鼠与 USB BOT 存储、PS/2 键鼠回退、帧缓冲 16/24/32bpp 与物理分辨率自适应缩放）、**桌面底部悬浮 Dock**（图标化无文字，可把桌面应用/文件右键固定到 Dock 并随 WCTSTORE 掉电保留，点击打开/切换/最小化；**红点=应用正在使用，红线=已隐藏**；开始菜单已移除，红色**关机按钮**独立悬浮在 Dock 正下方）、**多窗口并行**（协同式协程最多 6 窗，终端单实例）、32 位真彩多主题桌面（11 套主题，含 Windows XP 风格的 **怀旧主题**：蓝色渐变标题栏、绿色开始按钮、米色窗口、红色关闭按钮，配套专属「怀旧蓝天」绿色山坡壁纸 / 4 种壁纸 / 11 个桌面应用，含新增 **经典小游戏（贪吃蛇/2048/扫雷）** 与 **画图（16 色/3 档笔刷/拖动实时绘制）**）、Ubuntu 风格 GUI 终端、**62 条命令** + Tab 补全/历史 + **淡蓝色行内命令建议（→/End 接受）+ 光标闪烁**（GUI 与原生终端都有）、**类 nano 全屏终端编辑器**（`edit`/`nano` 命令：`^S` 保存、`^O` 另存、`^X` 退出、`^G` 帮助、`^K`/`^U` 剪切粘贴、`^W` 搜索，GUI 与原生终端通用）、**PS/2 鼠标指针与点击操作**、**完整中文界面与 GB2312 16x16 点阵显示**（UTF-8）、**桌面图标双击打开 / 长按幽灵框拖动改位置 / 紧凑右键菜单**（桌面新建文件夹/文件，用户图标可重命名/删除，系统应用图标不含改名删除；窗口标题区可最小化/关闭；桌面图标区按屏幕高度自适应 6–8 行，1080p 最多显示 24 个图标）、**窗口拖动两种模式（设置 App 可切换并持久化：幽灵框 2px 极简边框 / 完整拖动实时跟随鼠标），四边/四角自由缩放（2px 幽灵框预览，含最小尺寸约束，最大化后拖边可直接恢复为自由尺寸）、最大化/还原（绿色圆点 / 怀旧主题蓝色方块 / 双击标题栏 / 窗口右键菜单）**、**用户态与真实进程表**（多账户 `user`/`alice`... + root、uid=1000+序号、`sudo su` 提权、提示符 `wct-os@user:~$` → `wct-os@root:~#`、`ps`/`users`/`passwd`/`rename`/`su`/`lock`/`logout`）、**层级 ramfs 内存缓存 + 真实 FAT32 后端（目录/属主/权限）与桌面实时显示新建文件夹/文件**、全屏原生文本终端（`native` 进入 / `desk` 返回）。界面署名统一显示为 **aqtwWCT95 个人开发者**。源码已按模块拆分：`kernel/` 下 `proc.h`/`ramfs.h`/`fat32.h`/`disk.h`/`store.h`/`ring3.h`/`uprog.S`/`gfx.h`/`gterm.h`/`mouse.h`/`zhfont.h`/`palette.h`/`wallpaper.h`/`icons.h`/`avatar_edit.h`/`widgets.h`/`terminal_gui.h`/`apps.h`/`settings.h`/`auth.h`/`wm.h`/`shell.h`/`nano.h`/`desktop.h`/`lxabi.h`，`games.h`/`paint.h`/多用户账户，以及内嵌 MicroPython 移植层 `kernel/mp/`（`mpconfigport.h`/`mphalport.h`/`qstrdefsport.h`/`Makefile`/`mp_port.inc`）。中文字库由 `tools/zhfont_extend.py` 维护，QEMU 键鼠自动化测试脚本在 `tools/mousetest.py`、`tools/uitest.py`。

---
# WCT-OS LTS 1.0

一个 **GPT + FAT32 UEFI 镜像**里包含两套系统：

1. **WCT-OS Native**：自研的纯 C UEFI 原生终端，开机默认进入。
2. **WCT-OS Linux**：内嵌的 Linux 兼容子系统，提供 CPython、nano、中文输入和完整 POSIX 环境。

原生终端执行 `linux` 会直接启动内嵌的 Linux 子系统；Linux 里执行 `native` 会重启回到原生终端。两套系统共享同一块 FAT32 文件系统。

![WCT-OS 启动画面](screenshots/wct-boot.png)

![WCT-OS Native](screenshots/wct-native.png)

![WCT-OS 主题切换](screenshots/wct-theme-matrix.png)

![WCT-OS Linux 兼容子系统](screenshots/wct-linux.png)

## 启动

原生启动会先通过 GOP 清除主板 BIOS 遗留的开机 Logo，再显示蓝色 WCT-OS 方块 Logo，下方依次检测 CPU、主板平台、固件、最大内存，并按 60% 主内存 / 40% 防溢出预留显示结果；日志结束后等待 3 秒进入原生终端。

- **QEMU 完整版**：双击 `start.cmd`，或运行 `run.ps1`。\n- **QEMU 无 Linux 版**：双击 `start-no-linux.bat`。
- **实体机**：用 Rufus DD 模式或 `dd` 将 `dist/WCT-OS-LTS-1.0.img` 写入 U 盘，使用 **UEFI 启动**并关闭 **Secure Boot**。
- 当前为 UEFI 启动；传统 Legacy/CSM 不支持。

开机流程：

```text
UEFI firmware
  -> EFI\BOOT\BOOTX64.EFI          (自研 C 原生终端)
       ├─ 普通命令：文件操作、查看 FAT32
       └─ linux 命令
            -> wct\bootx64.efi     (systemd-boot)
            -> wct\vmlinuz + initrd.img
            -> WCT-OS Linux 兼容子系统
                 └─ native 命令 -> reboot -> 回到自研原生终端
```

## 原生终端命令

```text
help              ls [PATH]       cat FILE
cd [DIR]          pwd             run FILE.wct
write FILE TEXT   rm FILE         cp SRC DST
mkdir DIR         edit FILE       new FILE
sleep N           theme [NAME]    font [N|next]
theme [NAME]      font [N|next]   banner
date              hw              mem 128
mem free          ver             clear
log               ps              pid
kill PID          poweroff        reboot
linux             native

默认主题：wct；可切换 ubuntu / wct / matrix / amber / ice。字体/控制台模式：font 或 font next。
日志：log 查看开机和操作日志，log clear 清空。
```

原生终端直接通过 UEFI Simple File System 读写同一块 FAT32，因此 `ls \home\wct`、`cat \home\wct\WELCOME.TXT` 都可使用。

### 包系统与 API

```text
pkg list                 列出已安装包
pkg install FILE         安装 .wct / .wctpkg 脚本包
pkg run NAME             运行包
pkg remove NAME          删除包
pkg info NAME            查看包内容

api list                 列出系统 API
api call METHOD ARGS     调用 API
```

包是放在 FAT32 `\\packages` 目录中的 `.wct`/`.wctpkg` 脚本。`.wctpkg` 可以在文件头声明元数据，安装后会自动加入 `help` / `pkg list` / `api call cmd.list`。包可以通过 `api call` 控制终端、任务和文件：

```text
api call term.write Hello
api call term.clear
api call task.list
api call task.kill 3
api call fs.ls \\home\\wct
api call pkg.list
api call cmd.list
api call cmd.ps
```

安装后的包文件名（去掉扩展名）会自动成为一个命令。例如安装 `hello.wct` 后直接输入 `hello` 即可执行。`api call cmd.NAME` 可以调用任意原生命令，`term.exec` 可以执行整条命令。

安装后的命令会出现在：

```text
pkg list
help                 底部的 Package commands
api call cmd.list    底部的 package commands
```

如果命令没有出现，先检查：

```text
pkg list
cat \packages\hello.wct
pkg run hello
```

| API | 作用 |
| --- | --- |
| `term.write TEXT` | 在终端打印一行文字 |\n| `term.color NAME` | 设置终端文字颜色 |
| `term.clear` | 清屏并重绘标题 |
| `term.banner` | 重绘 WCT-OS 标题 |
| `term.exec CMD` | 执行一整条终端命令 |
| `task.list` | 显示原生进程表 |
| `task.kill PID` | 结束进程，PID 1/2 受保护 |
| `task.poweroff` | 保存日志、显示 Logo 并关机 |
| `fs.ls [PATH]` | 列出 FAT32 目录 |
| `fs.cat FILE` | 显示文件内容 |
| `fs.write FILE TEXT` | 覆盖写入一行 |
| `fs.cp SRC DST` | 复制文件 |
| `fs.rm FILE` | 删除文件 |
| `fs.mkdir DIR` | 创建目录 |
| `pkg.list` | 列出已安装包 |
| `pkg.run NAME` | 运行包 |
| `sys.hw` | 显示 CPU、固件、内存信息 |
| `sys.log [ARGS]` | 查看/写入/清空/保存日志 |
| `cmd.list` | 列出全部原生命令 |
| `cmd.NAME ARGS` | 调用指定原生命令 |

### 桌面 GUI

```text
gui       进入 WCT-OS 桌面
exitgui   在桌面命令行输入，返回终端
```

桌面运行在 UEFI GOP framebuffer 上，使用内嵌 8x16 字体绘制，不依赖文本模式；鼠标通过 UEFI Simple Pointer / Absolute Pointer 协议读取。桌面使用后缓冲 + 一次性 Blit，避免整屏重绘闪烁；`run.ps1` 会添加 USB tablet 以便 QEMU 鼠标事件进入固件。

- 鼠标点击 Files / Terminal / Theme / Exit
- 键盘方向键选择，Enter 打开
- Files：点击目录进入，点击 Back 返回上级
- Terminal：点击 Terminal 打开，输入 `exitgui` 关闭桌面
- Theme：点击切换主题（也支持 F3）
- Exit：点击退出（也支持 F10）
- 键盘 `exitgui` + Enter 也可退出桌面

鼠标不可用时仍可用方向键和 Enter 操作桌面。

### USB 存储

```text
ls \                根目录会显示 usb0/、usb1/ 等挂载目录
cd \usb0            进入第一块 USB 存储
cd \usb1            进入第二块 USB 存储
usb                 列出 UEFI 可见的 USB 挂载
usb N               直接进入 usbN
usb boot            返回启动根目录
usb rescan          重新扫描（插入 U 盘后使用）
```

USB 存储通过主板 UEFI 固件驱动访问，需要 FAT32 文件系统。挂载后它只是根目录下的 `usb0/`、`usb1/` 虚拟目录；对该目录执行 `ls`、`cat`、`cp`、`pkg` 等操作就是操作 U 盘。

### 关于

```text
about
```

显示作者 `aqtwWCT95` 和 WCT 内核版本 `4.0.441`。

### .wctpkg 元数据

```text
#!wctpkg
# name: Hello
# version: 1.0.0
# author: aqtwWCT95
# command: hello
# description: print a green greeting
# color: green

api call term.write Hello from a .wctpkg package
```

- `command`：安装后生成的命令名
- `version`：显示在包列表和 `pkg info`
- `author`：作者
- `description`：帮助列表中的说明
- `color`：包运行时自动切换文字颜色
- 元数据行都是注释，不会被执行

终端颜色 API：

```text
color green
color cyan
color reset
api call term.color purple
```

支持：black、blue、green、cyan、red、magenta、brown、gray、darkgray、lightblue、lightgreen、lightcyan、lightred、purple、yellow、white。

### 日志

```text
log                     查看开机日志和本次终端操作日志
log info|warn|error TEXT 写入一条指定级别日志
log save                保存到 WCT-年-月-日.LOG
log clear               清空日志
```

日志带 `HH:MM:SS` 时间戳，级别为 `[INFO]`、`[WARN]`、`[ERROR]`。日志会自动保存到 FAT32 根目录，格式为 `WCT-YYYY-MM-DD-N.log`。每次启动 N 从 1 开始递增：当天第一次启动是 `-1.log`，下一次启动是 `-2.log`，同一次启动内持续更新同一个文件。开机日志包含 CPU、主板平台、固件、最大内存、60/40 内存划分和 FAT32 初始化；之后执行过的命令也会记录在 `[cmd]` 条目里。

### 进程管理

```text
ps           列出原生进程表
pid          当前 shell 的 PID
kill PID     结束指定进程（1/2 受保护）
sudo kill PID 强制结束受保护进程
poweroff     保存日志、显示 Logo 后关机
```

原生层没有内核调度器，`ps` 显示的是 WCT 原生终端维护的进程表（wct-init / wct-shell），没有 wct-bg 占位进程。

### 硬件信息与内存占用

```text
hw               显示 CPU、固件、内存和终端信息
mem              查看内存
mem 128          占用 128 MiB 内存
mem free         释放占用
```

`mem` 按 MiB 计算，范围 1–4096。占用的内存会一直保留到 `mem free` 或重启。`hw` 和 `mem` 都可以直接写进 `.wct` 脚本。

## Linux 兼容子系统

输入 `linux` 后进入。包含：

- CPython 3.11.2（`python`）
- GNU nano 7.2（`nano`）
- Bash、coreutils、BusyBox
- UTF-8 中文环境 + zhcon 拼音输入法
- Linux 6.1 内核
- FAT32 挂载于 `/fat`，用户目录 `/home/wct`
- `native` 命令：重启回原生 WCT-OS

常用命令：

```bash
python --version
python
nano notes.txt
ls /fat
cn
native
```

### 中文输入

```bash
cn
```

zhcon 热键：

| 热键 | 功能 |
| --- | --- |
| `Alt+Space` | 开/关 CJK 模式 |
| `Ctrl+Space` | 开/关输入法 |
| `Ctrl+Alt+1` … `9` | 切换输入法（第 1 个为全拼） |
| `Ctrl+Alt+0` | 英文模式 |
| `Ctrl+D` | 退出 zhcon |

## 文件系统

镜像使用真实的 **GPT + FAT32**：

- 裸机固件和两套系统都从同一 FAT32 分区启动。
- 原生终端看到的是 FAT32 根目录（`\`）。
- Linux 子系统把该分区挂载为 `/fat`。
- `/home/wct` 是 `/fat/home/wct` 的链接；文件由 nano/Python 写入后重启仍然存在。
- 分区里同时有 `EFI/`、`loader/`、`wct/`、`home/`、`data/`。

## 构建

需要：

- MinGW-w64 GCC（编译自研原生 UEFI 应用）
- Python 3
- QEMU + OVMF（运行）
- 可访问 `http://deb.debian.org/debian/`
- Windows `curl.exe`

运行 `build.cmd`：

1. 编译 `native/main.c` 为 `native/build/native.efi`；
2. 下载并裁剪 Debian 软件包，生成 initramfs；
3. 生成 GPT + FAT32 镜像，写入原生 EFI、Linux 内核、initramfs 和启动配置。

```text
dist/WCT-OS-LTS-1.0.img   256 MiB，UEFI 可启动（含 Linux 子系统）
no-linux/WCT-OS-Native-Only-1.0.img   64 MiB 纯原生版，无 Linux
native/                         自研 C 原生终端
linux/                          Linux 兼容子系统构建脚本与根文件系统
start.cmd / run.ps1             QEMU + OVMF 启动
build.cmd / build.ps1           完整构建
build-native-only.cmd / .ps1    只构建 64 MiB 纯原生镜像
```

## 边界

原生 WCT-OS 目前是一个 **freestanding C / UEFI 原生用户环境**：它有自己的终端、FAT32 文件操作和 Linux 子系统加载器，但还不是带进程调度、虚拟内存和驱动的完整内核。

内嵌的 Linux 子系统用于提供当前真正可用的 CPython、nano、中文输入和 POSIX 工具链。两者在一个镜像里，但边界清晰。


## 光标、cd 与 WCT 脚本

原生终端启用了闪烁的硬件文本光标，提示符会显示当前目录：

```text
wct@wct-os:\home\wct> _
```

`cd` 支持相对路径、绝对路径、`.` 和 `..`：

```text
cd \home\wct
cd script-demo
cd ..
pwd
```

提示符下按 **↑ / ↓** 浏览最近 16 条命令。

输入命令或路径时，右侧蓝色文字是自动联想结果；按 **Tab** 接受补全，命令名、文件名和目录名都支持。

### 终端编辑器（nano 风格）

```text
edit note.txt     # 文件不存在时自动创建，然后进入全屏终端编辑器
nano note.txt     # 同 edit（别名）
```

`edit` 已从旧的图形编辑器改为 **WCT nano 2.0**：全屏终端界面，在 GUI 终端和 `native` 原生终端里都能用；屏幕顶部显示文件名与状态，底部有状态栏和快捷键提示。编辑区支持方向键 / Home / End / Del / Backspace / Enter / Tab，UTF-8 中文文件可正常显示，超长行自动横向滚动，多行自动纵向滚动。

快捷键：

```text
Ctrl+S / F2   保存当前文件（立即写入 ramfs，并同步到 WCTSTORE 持久分区）
Ctrl+O        另存为：底部提示输入目标路径，Enter 确认，Esc 取消
Ctrl+X        退出：有未保存修改时提示 Y 保存并退出 / N 丢弃修改 / C 取消
Ctrl+G / F1   显示/关闭内置帮助
Ctrl+K        剪切当前行    Ctrl+U  粘贴已剪切的行
Ctrl+W        向后搜索文本（循环查找，再按一次 ^W 继续下一个匹配）
Ctrl+C        取消当前提示 / 显示当前行列位置
```

只读文件（`root` 属主，如 `readme.txt`）可打开查看，状态栏标记 `[只读]`，修改会被拒绝并提示用 `sudo`；桌面上的图形「编辑器」应用仍保留，可从桌面图标打开。

### .wct 脚本

用 `run FILE.wct` 执行脚本。内置示例在 `/home/wct/demo.wct`：

```bash
run demo.wct
```

支持的行：

```text
# 注释
set NAME VALUE
echo TEXT $NAME
cd PATH
pwd
ls [PATH]
cat FILE
write FILE TEXT
mkdir DIR
rm FILE
theme ubuntu|wct|matrix|amber|ice
font N|next
hw
mem 128
mem free
sleep 1..5
while CONDITION
  ...
end
inc NAME [N]
break
continue
clear
date
linux
```

### while 循环

```text
set i 0
while $i < 5
  echo Count: $i
  inc i
end
echo Done.
```

支持的条件：

```text
while true
while $i < 5
while $i <= 5
while $i == 5
while $i != 5
while $i > 0
while exists \path\file
```

`inc NAME [N]` 让数值变量增加 N（默认 1）。循环体用 `end` 结束；支持 `break` 和 `continue`，最多执行 10000 次防止死循环。内置示例：`/home/wct/while.wct`。

示例：

```text
theme matrix
set PROJECT wct-demo
echo Building $PROJECT
cd \home\wct
write readme.txt Hello from WCT script
cat readme.txt
```

脚本中的变量会在 `echo` 和普通命令参数中展开。

## 构建 USB 镜像

```powershell
# 只编译原生 Multiboot2 内核 -> dist\WCT-OS-kernel.elf
.\build-kernel.ps1

# 一键编译内核 + GRUB standalone + 64 MiB USB 镜像 -> dist\WCT-OS-2.0-USB.img
.\build-usb.ps1
```

依赖：MinGW-w64（`gcc`/`ld`/`objcopy`，x86_64）、Python 3、GRUB x86_64-efi 的 `grub-mkstandalone` 与模块目录。脚本会自动查找常见路径，也可用环境变量 `WCT_MINGW`、`WCT_PYTHON`、`WCT_GRUB_DIR` 指定。

## 许可证

Copyright (C) 2026 aqtwWCT95

本项目采用 **GNU Affero General Public License v3.0（AGPL-3.0-only）** 开源，详见根目录 `LICENSE` 文件。分发、修改或通过网络提供本项目或其衍生作品时，须遵守 AGPLv3 的源码公开与相同许可要求。
