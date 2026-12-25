# Windows 构建与测试

[返回首页](../README.md) · [隐私与排障](PRIVACY.md)

## 环境

目标平台为 Windows 10/11 x64。项目使用自定义 Win32 宿主和 Flutter Windows C API，构建入口位于 `Source/tools`。请使用项目自带脚本，保留现有宿主和原生后台。

| 工具 | 参考环境 |
| --- | --- |
| Flutter SDK | 3.50.3，配套 Dart 3.14.3。将 SDK 的 `bin` 目录加入 PATH |
| Visual Studio 2022 | 安装「使用 C++ 的桌面开发」、MSVC v143 x64、Windows SDK 和资源编译器 |
| Git、PowerShell | 用于 Flutter 和构建脚本 |
| NSIS 3 | 打包安装程序时需要，参考版本 3.13。仅构建便携版时可省略 |
| Python 3 | 仅部分集成测试使用 |

首次准备 Flutter 缓存和依赖需要联网。`pubspec.lock` 固定了应用依赖。若 Flutter 的着色器编译器无法解析路径，请将 SDK 放在不含空格和非 ASCII 字符的短路径。

## 构建

在仓库根目录打开 PowerShell。以下命令会用 vswhere 定位编译工具，为工作目录临时映射一个空闲盘符，并在构建结束后移除映射。

```powershell
.\Source\tools\build-local.ps1
```

只需便携版时追加 `-Portable`。已经备齐 Windows 引擎和锁定依赖时，可以追加 `-Offline`。也可以从 VS 2022 的 x64 Native Tools 命令提示符运行下列命令。

```bat
cd Source
tools\build-windows.cmd
```

| 产物 | 说明 |
| --- | --- |
| `Source/build/app/` | 整个目录构成便携版。界面入口为 `StayOn.exe` |
| `Source/dist/StayOn-0.1.6-Setup-x64.exe` | 仅当前用户安装包，默认安装到 `%LOCALAPPDATA%\Programs\StayOn` |

构建脚本将 Flutter 资源和 AOT 快照与 Windows Release 引擎一同打包。`data/app.so` 是应用快照，不能单独替换为其他引擎版本生成的文件。请保留随应用生成的运行库和许可文件。脚本不会对可执行文件进行数字签名。

## 测试

在 VS 2022 的 x64 Native Tools 命令提示符中切换到 `Source`，运行以下命令。

```bat
tests\build.cmd
```

脚本编译测试夹具并执行三组断言。下列测试不会主动断网或结束真实 UU 客户端。

| 文件 | 覆盖范围 |
| --- | --- |
| `tests/retry.cpp` | 失败重试间隔、复位和独立计时 |
| `tests/network.cpp` | 模拟主网络缺失、备用接管、主网络回归、取消和读取失败 |
| `tests/radio.cpp` | 无线电开关决策、未知状态、飞行模式、权限错误和配置序列化 |

**下面的集成测试只应在本机可操作、没有在用 StayOn 配置和任务的独立测试账户中执行。** 不要在唯一远控会话里执行。以下命令从 `Source` 目录分别运行，等上一个测试完全退出后再继续。

- `python tests/windows.py` 使用临时进程和虚构网络配置，创建与移除测试任务，测试退出监听、托盘、暂停恢复和异常重启。
- `python tests/supervisor.py` 会依次结束测试版恢复进程和守护进程，检查接管行为。两项 Python 测试都可能在 `build/tests` 中留下本地记录。
- `.\tests\installer.ps1` 静默安装并卸载本次构建，检查文件、快捷方式、卸载项与 Flutter 首帧。仅在没有已有安装时使用。
- `build\tests\probe.exe` 需要传入正在运行的 UU 入口路径，并已连接保存过的 Wi-Fi。该探针检查进程识别和当前关联，并请求一次真实扫描。测试中的连接操作已替换为空实现，不会主动切网。

### 测量后台资源

用便携版开启守护并关闭设置窗口后，在 `Source` 下运行以下 PowerShell 命令。它按路径筛选 `build/app` 的两个常驻进程，预热 5 分钟后，每隔约 2 秒采集一次。

```powershell
.\tests\metrics.ps1 -Warmup 300 -Samples 900 -Interval 2
```

`WorkingSetPrivate` 是两个进程合计的专用工作集字节数，`PrivateBytes` 是私有提交量，`CpuSeconds` 是累计 CPU 时间。比较相邻样本时请排除进程重启导致的计数复位。短时间空闲数据无法代表检查峰值或连续多日的表现。
