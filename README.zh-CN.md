# WinPointer4Linux

[English](README.md) | 简体中文

为 Ubuntu GNOME 51 Wayland 会话设计的用户级适配工具，使用 [windows-pointer-linux](https://github.com/junaga/windows-pointer-linux) 的 Windows 11 指针运动引擎处理外接实体鼠标。

默认速度为 `10/20`，开启“提高指针精确度”（EPP），并按指针所在屏幕的 GNOME 缩放计算有效 DPI（`round(96 × scale)`）。

> [!WARNING]
> 本项目针对 **Ubuntu 26.10 x86-64** 的 `org.gnome.Shell@ubuntu.service`（**GNOME Shell / Mutter 51.0**、Wayland、`libinput 1.31.3`）。适配库依赖 GNOME 51 的内部 ABI 与运行时符号解析，保留系统的 Mutter 和 libinput。请**勿**写入全局 `LD_PRELOAD`，也**勿**在正在运行的 Wayland 会话中重启 GNOME Shell。

## 特性

- **复用上游 Windows 11 指针引擎：** 以 Git 子模块形式固定引入 `windows-pointer-linux`（`0bdd644d420737a7aea506e252fc5e12db34c599`），构建时关闭 Hyprland 插件与上游独立工具。
- **支持混合缩放多屏：** 按移动前指针所在屏幕的 GNOME 缩放计算有效 DPI，跨屏时只拆分计算完成后的物理像素位移，每份原始输入报告仅进入引擎一次。
- **最小化用户级接入：** 通过 systemd 用户级 drop-in 仅为当前用户的 Ubuntu Shell 启动设置预加载，只包装 `libinput_event_pointer_get_dx`、`libinput_event_pointer_get_dy` 和 `libinput_event_destroy`，并在库初始化时立即清除 `LD_PRELOAD` 与 `WINPOINTER4LINUX_SESSION`。
- **无后台守护进程与合成器补丁：** 未加速位移读取直接进入系统 libinput，无需额外登录入口、独占鼠标设备或重编译 Mutter。
- **设备过滤与例外覆盖：** 默认仅处理 USB 和蓝牙鼠标，跳过触控板、数位笔、常见虚拟设备及内置 I²C 鼠标接口，并支持按设备 ID 配置 `include` / `exclude`。
- **启动前安全检查与自动回退：** 每次 Shell 启动前执行 `--preflight` 校验；当系统组件变更、配置无效或上次启动未正常完成时，自动回退到原生 libinput 行为。

## 环境要求

- **构建：** C++23 编译器（实测 GCC 15.3）、CMake ≥ 3.25、Ninja、`pkg-config`、`libinput`、`libudev`、GLib/GObject 和 GoogleTest。
- **隔离测试（可选）：** GNOME Shell 51、Xwayland、SDL3 开发文件、`dbus-run-session`、`gdbus` 和 `xdpyinfo`。
- **开发检查（可选）：** `clang-format`、`clang-tidy` 和 `clangd`。

在 Ubuntu 上安装依赖：

```bash
sudo apt update
sudo apt install --no-install-recommends build-essential cmake ninja-build pkg-config \
    libgtest-dev libinput-dev libudev-dev libglib2.0-dev libsdl3-dev dbus-daemon x11-utils
```

## 构建与验证

克隆仓库并拉取子模块：

```bash
git clone --recurse-submodules https://github.com/Hachimi2333/winpointer4linux.git
cd winpointer4linux
```

如果此前克隆时未包含子模块：

```bash
git submodule update --init --recursive
```

配置、构建并运行单元测试与隔离无头测试：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
ctest --test-dir build --output-on-failure
tests/install.sh
tests/startup.sh
WPL_BASELINE=1 tests/headless.sh
tests/headless.sh
```

- `ctest` 运行上游引擎测试和本项目的 `motion_test` 单元测试。
- `tests/install.sh` 在临时 `HOME` 中验证启用、启动前检查、禁用与卸载流程。
- `tests/startup.sh` 在隔离的 Ubuntu 模式无头 GNOME Shell 中验证加载与符号绑定。
- `tests/headless.sh` 在双虚拟屏混合缩放（`125%` 和 `166.67%`）下回放合成输入，并与基线（`WPL_BASELINE=1`）对照相对位移投递。

## 安装与启用

验证通过后安装到 `~/.local`，仅在新安装时复制配置样例（保留已有配置），并启用 systemd 用户级配置：

```bash
cmake --install build --prefix "$HOME/.local"
mkdir -p ~/.config/winpointer4linux
test -e ~/.config/winpointer4linux/config.ini || install -m 600 config.example.ini ~/.config/winpointer4linux/config.ini
~/.local/bin/winpointer4linux enable
```

`enable` 需通过已安装的 `~/.local/bin/winpointer4linux` 执行。启用和禁用在**下次正常登录**时生效——请先保存工作，再按平常方式注销并重新登录 Ubuntu。锁屏再解锁不会重启 GNOME Shell。

## 日常使用

```bash
~/.local/bin/winpointer4linux status
~/.local/bin/winpointer4linux devices
~/.local/bin/winpointer4linux config
~/.local/bin/winpointer4linux doctor
```

| 命令 | 说明 |
| --- | --- |
| `status` | 查看 Ubuntu 登录配置是否启用、当前运行的 Shell 是否已加载适配库，以及是否存在启动标记或版本变更提示。 |
| `devices` | 列出检测到的鼠标/触控板设备节点，并显示按当前配置归属为 `Windows` 或 `Native`。 |
| `config` | 输出配置文件路径、速度档位、EPP 状态和 DPI 模式。 |
| `doctor` | 依次输出 `config`、`status`、`devices` 以及当前运行时文件标识。 |
| `enable` | 校验配置和运行时文件，写入 `tested-runtime`，安装 systemd drop-in 并重载 `systemd --user`。 |
| `disable` | 移除 drop-in、`tested-runtime` 和 `startup-pending`，并重载 `systemd --user`。 |
| `uninstall` | 执行 `disable` 并删除已安装的可执行文件、共享库和上游许可副本，保留 `~/.config/winpointer4linux/config.ini`。 |

状态说明：

- `Ubuntu login: configured` 表示已写入启动配置（`~/.config/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf`）。
- `Running Shell: library loaded` 表示检测到适配库已加载到当前 Shell 进程。
- 查看初始化日志：

  ```bash
  journalctl --user -b -u org.gnome.Shell@ubuntu.service -g WinPointer4Linux
  ```

> [!NOTE]
> 当前实现不单独读取 Windows 注册表、鼠标硬件 DPI 或轮询率。同一只鼠标应保持相同的硬件档位；两个系统的显示缩放或设备上报方式不同时，实际位移仍可能有差异。

## 配置说明

将 [config.example.ini](config.example.ini) 复制到 `~/.config/winpointer4linux/config.ini`：

```ini
[pointer]
speed=10
epp=true

[devices]
# USB / Bluetooth vendor:product identifiers, lowercase, separated with semicolons.
# exclude=373b:1220;
# include=373b:10c9;
```

配置在 `enable` 和 Shell 启动前校验，修改后于下次登录时读取。

| 配置段 | 键 | 取值 | 默认值 | 说明 |
| --- | --- | --- | --- | --- |
| `[pointer]` | `speed` | 整数 `1`–`20` | `10` | Windows 指针速度档位（关闭 EPP 时 `10` 对应 1 倍）。 |
| `[pointer]` | `epp` | `true` 或 `false` | `true` | 是否开启“提高指针精确度”。 |
| `[devices]` | `include` | 分号分隔的小写 `xxxx:xxxx` ID | 空 | 仅覆盖名称与型号过滤；同型号多个设备会一起生效。 |
| `[devices]` | `exclude` | 分号分隔的小写 `xxxx:xxxx` ID | 空 | 强制走原生路径，优先级高于 `include`。 |

设备识别依赖 `udev` 属性和名称，复合设备可能误判：

- 仅处理 `usb` 或 `bluetooth` 总线且 `ID_INPUT_MOUSE=1` 的设备，跳过触控板、触摸屏、数位板/数位笔、指点杆、手柄以及 `/sys/devices/virtual/input/` 下的设备。
- 名称中包含 `touchpad`、`trackpad`、`keyboard`、`virtual`、`tablet`、`trackpoint`（不区分大小写）的设备默认走原生路径。
- ATK RS7 Air（`373b:1220`）的鼠标接口与键盘共用设备 ID，默认走原生路径，如需覆盖可配置 `include=373b:1220;`。

## 恢复与卸载

在预加载适配库前，`--preflight` 会检查：

1. 当前 `LD_PRELOAD` 为空，且适配库路径不含空格、冒号、制表符或换行符。
2. `config.ini` 合法。
3. `/usr/bin/gnome-shell`、`libshell-51.so`、`libmutter-51.so.0`、`libmutter-clutter-51.so.0`、`libinput.so.10` 和 `libwinpointer4linux-gnome.so` 的文件标识（inode、大小与 mtime）与 `~/.config/winpointer4linux/tested-runtime` 一致。
4. 不存在残留的 `~/.config/winpointer4linux/startup-pending` 启动标记。

检查通过后会原子创建 `startup-pending`，并在 Shell 成功初始化、稳定运行约 10 秒后清除。系统升级 GNOME、Mutter 或 libinput 后，请先重跑隔离测试，确认兼容后再执行 `enable` 以更新 `tested-runtime`。

```bash
# 禁用（下次登录生效）
~/.local/bin/winpointer4linux disable

# 确认当前版本兼容后重新启用
~/.local/bin/winpointer4linux enable

# 删除程序并保留 ~/.config/winpointer4linux/config.ini
~/.local/bin/winpointer4linux uninstall
```

适配代码与桌面位于同一进程，库崩溃可能结束会话。若登录桌面失败：

1. 可先尝试再次登录——残留的 `startup-pending` 标记会自动回退到原生指针行为。
2. 也可按 `Ctrl+Alt+F3` 切换到文本终端，以自己的账号执行 `~/.local/bin/winpointer4linux disable`。
3. 若命令行工具已损坏，直接移除本项目的单个 drop-in 文件并重载用户单元即可：

   ```bash
   rm -f ~/.config/systemd/user/org.gnome.Shell@ubuntu.service.d/90-winpointer4linux.conf
   systemctl --user daemon-reload
   ```

## 开发检查

可通过 `sudo apt install clang-format clang-tidy clangd` 安装开发辅助工具。`clang-tidy` 与 `clangd` 共用 `build/compile_commands.json`。

```bash
clang-format --dry-run -Werror src/*.cpp src/*.hpp tests/*.cpp
clang-tidy -p build src/*.cpp
clangd --check=src/adapter.cpp --compile-commands-dir=build --tweaks=-ExpandDeducedType

cmake -S . -B build-sanitize -G Ninja \
    -DCMAKE_CXX_FLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
cmake --build build-sanitize --target motion_test windows_pointer_engine_test
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir build-sanitize --output-on-failure
```

`--tweaks=-ExpandDeducedType` 用于跳过 clangd 22 无法展开部分函数指针类型的重构自测，同时仍会检查编译参数、语法和索引。

## 相关文档

- [DESIGN.md](DESIGN.md) — 指针算法流程、GNOME 51 适配取舍、验证记录以及仍需在日常会话观察的项目。

## 许可与致谢

- 上游指针引擎子模块 [`third_party/windows-pointer-linux`](third_party/windows-pointer-linux) 来自 [junaga/windows-pointer-linux](https://github.com/junaga/windows-pointer-linux)，采用 **BSD 3-Clause** 许可（详见 [third_party/windows-pointer-linux/LICENSE](third_party/windows-pointer-linux/LICENSE)，安装后位于 `~/.local/lib/winpointer4linux/LICENSE.windows-pointer-linux`）。
- 本仓库自身的顶层 `LICENSE` 文件尚未添加。
