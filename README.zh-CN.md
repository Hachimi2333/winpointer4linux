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

- **构建：** Git、C++23 编译器（实测 GCC 15.3）、CMake ≥ 3.25、Ninja、`pkg-config`、`libinput`、`libudev` 和 GLib/GObject。
- **兼容性检查与启用：** Ubuntu amd64、GNOME Shell 与 Mutter 51.x、libinput.so.10、`dpkg-query`、Bash、`dbus-run-session` 和可运行的无头 GNOME Shell。
- **开发测试（可选）：** 单元测试使用 GoogleTest。完整输入回放还需 Xwayland、SDL3 开发文件、`gdbus` 和 `xdpyinfo`。
- **开发检查（可选）：** `clang-format`、`clang-tidy` 和 `clangd`。

在 Ubuntu 桌面上首次构建时，可按需安装缺少的依赖。脚本不会自动安装系统软件包。

```bash
sudo apt update
sudo apt install --no-install-recommends git build-essential cmake ninja-build pkg-config \
    libinput-dev libudev-dev libglib2.0-dev dbus-daemon
```

## 安装、更新与卸载

安装前可先查看[系统变更清单（英文）](docs/system-changes.md)。其中列出了全部受管理的文件、登录服务变更和卸载后可用的只读核对命令。

首次使用时，以平时登录桌面的用户运行以下命令。已有仓库可以直接进入项目目录，运行 `./install.sh install`。

```bash
git clone https://github.com/Hachimi2333/winpointer4linux.git
cd winpointer4linux
./install.sh install
```

以后在项目目录中按需选择一条命令。

| 命令 | 用途 |
| --- | --- |
| `./install.sh install` | 安装或重装当前源码，自动初始化子模块，在 `build/install/` 中编译。 |
| `./install.sh update` | 执行 `git pull --ff-only` 更新当前分支，再用拉取后的脚本安装。分支已分叉时停止。 |
| `./install.sh uninstall` | 调用已安装程序禁用并卸载，保留配置和源码，无需重新构建。 |

安装和更新都会先校验配置，在临时目录中检查 GNOME 兼容性，通过后替换 `~/.local` 下的程序文件并启用。启用失败会恢复先前的程序文件。配置仅在缺失时从样例创建，默认路径为 `~/.config/winpointer4linux/config.ini`，也支持 `XDG_CONFIG_HOME`。

**请勿使用 sudo 运行脚本。** 操作完成后，保存工作并正常注销、重新登录 Ubuntu。脚本不会重启当前桌面。重新登录后用 `~/.local/bin/winpointer4linux status` 查看状态。

## 开发构建与验证

按[开发构建步骤（英文）](docs/verification.md#build-once-for-development)准备测试依赖和子模块后，运行 `cmake --workflow --preset dev` 即可完成配置、构建和测试。在 [VS Code](docs/verification.md#vs-code) 中选择 `dev` 预设并运行 **CMake: Configure**。此工作区在打开时不会自动配置。

无需安装即可[运行隔离测试](docs/verification.md#select-checks-for-the-change)。`build/winpointer4linux check` 检查构建目录中的库，已安装的命令检查 `~/.local` 中的库。

[GitHub Actions](.github/workflows/ci.yml) 运行 C++ 检查和 Ubuntu 26.10 隔离会话测试。每周 GNOME 检查的范围和需要实体鼠标验证的场景见 [CI 验证说明](docs/verification.md#what-ci-can-establish)。

## 手动安装开发构建

验证通过后安装到 `~/.local`，仅在新安装时复制配置样例（保留已有配置），并启用 systemd 用户级配置：

```bash
cmake --install build --prefix "$HOME/.local"
config="${XDG_CONFIG_HOME:-$HOME/.config}/winpointer4linux/config.ini"
test -e "$config" || install -Dm600 config.example.ini "$config"
~/.local/bin/winpointer4linux enable
```

`enable` 需通过已安装的 `~/.local/bin/winpointer4linux` 执行。启用和禁用在**下次正常登录**时生效——请先保存工作，再按平常方式注销并重新登录 Ubuntu。锁屏再解锁不会重启 GNOME Shell。

## 日常使用

```bash
~/.local/bin/winpointer4linux status
~/.local/bin/winpointer4linux check
~/.local/bin/winpointer4linux devices
~/.local/bin/winpointer4linux config
~/.local/bin/winpointer4linux doctor
```

| 命令 | 说明 |
| --- | --- |
| `status` | 查看 Ubuntu 登录配置是否启用、当前运行的 Shell 是否已加载适配库，以及是否存在启动标记或版本变更提示。 |
| `check` | 在临时目录、独立 D-Bus 和虚拟屏中测试已安装的库。失败时退出码为非零，不修改登录配置、启动标记或验证记录。 |
| `devices` | 列出检测到的鼠标/触控板设备节点，并显示按当前配置归属为 `Windows` 或 `Native`。 |
| `config` | 输出配置文件路径、速度档位、EPP 状态和 DPI 模式。 |
| `doctor` | 输出配置、加载状态、软件包版本、运行时指纹和设备分类。 |
| `enable` | 校验配置并自动执行隔离兼容性检查。仅在检查通过且 systemd 重载成功后更新 `tested-runtime` 并清除旧的启动标记。 |
| `disable` | 移除 drop-in、`tested-runtime` 和 `startup-pending`，并重载 `systemd --user`。 |
| `uninstall` | 执行 `disable` 并删除已安装的可执行文件、检查脚本、共享库和上游许可副本，保留 `~/.config/winpointer4linux/config.ini`。 |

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

## GNOME 升级与恢复

升级 GNOME Shell、Mutter 或 libinput 后，先运行 `~/.local/bin/winpointer4linux check` 检查已安装的适配库。这一步不会修改登录设置。检查通过且希望启用适配器时，再运行 `~/.local/bin/winpointer4linux enable` 刷新验证记录，然后正常注销并重新登录。

根目录脚本安装或更新项目时已执行 `enable`。验证记录缺失、格式过旧或与当前环境不符时，[登录保护机制](docs/system-changes.md#how-the-login-service-changes)会跳过适配库。新的 GNOME 主版本需要先适配。若检查失败，请参阅[升级排查指南](docs/troubleshooting.md#after-an-ubuntu-or-gnome-update)。

适配库运行在 GNOME Shell 进程内，崩溃时可能结束会话。若无法登录桌面，可依次尝试以下步骤。

1. 尝试再次登录。如果上次启动留下了 `startup-pending` 标记，本次启动会使用原生指针行为。
2. 如果仍然失败，按 `Ctrl+Alt+F3` 切换到文本终端，以自己的账号登录后执行 `~/.local/bin/winpointer4linux disable`。
3. 若命令行工具已损坏，先按[登录恢复指南（英文）](docs/troubleshooting.md#recovering-from-a-failed-login)确认文件内容。只将本项目的覆盖文件改名备份，再重载用户单元。若曾自定义 `XDG_CONFIG_HOME`，请使用图形会话中的相同路径。

## 参与贡献

[贡献指南（英文）](CONTRIBUTING.md)介绍如何报告问题、遵循代码风格和提交拉取请求。验证指南还提供了[静态分析与运行时检查](docs/verification.md#static-analysis-and-sanitizers)和[输入回放](docs/verification.md#replay-input-without-physical-hardware)的具体步骤。

## 相关文档

- [英文文档目录](docs/README.md) · [系统变更清单](docs/system-changes.md) · [排查与恢复](docs/troubleshooting.md)
- [架构和指针运动](docs/architecture.md) · [验证指南](docs/verification.md) · [历史验证记录](docs/verification.md#historical-validation)
- [编程助手协作指南](AGENTS.md)

## 许可与致谢

- 上游指针引擎子模块 [`third_party/windows-pointer-linux`](third_party/windows-pointer-linux) 来自 [junaga/windows-pointer-linux](https://github.com/junaga/windows-pointer-linux)，采用 **BSD 3-Clause** 许可（详见 [third_party/windows-pointer-linux/LICENSE](third_party/windows-pointer-linux/LICENSE)，安装后位于 `~/.local/lib/winpointer4linux/LICENSE.windows-pointer-linux`）。
- 本仓库自身的顶层 `LICENSE` 文件尚未添加。
