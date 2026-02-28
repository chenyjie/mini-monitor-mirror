# MiniMonitorMirror

Win32 + C++17 + DXGI Desktop Duplication + D3D11 的双显示器缩略镜像工具。  
默认在主显示器显示一个可拖动/缩放窗口，实时镜像副显示器画面（DXGI + D3D11，低延迟）。

## 功能

- 捕获：DXGI Desktop Duplication（`IDXGIOutputDuplication`）
- 渲染：D3D11（纹理缩放后渲染到窗口）
- 帧同步：渲染 `Present(1,0)` 使用 VSync；捕获线程 `AcquireNextFrame(timeout)` 按目标刷新率超时
- 低延迟策略：2 槽位 latest-frame 覆盖，始终渲染最新帧，旧帧丢弃
- 可调窗口：拖动、缩放、可选锁定比例（默认开启）
- 标题栏悬停显示：默认隐藏标题栏；鼠标移入窗口显示，移出自动隐藏
- 无黑边显示：默认按窗口填充显示，不做额外裁切；配合锁比例可保持完整画面
- 置顶开关（Always on Top）
- 托盘图标：左键隐藏/显示，右键菜单
- 全局快捷键：`Ctrl + Alt + M` 隐藏/显示
- 可切换捕获显示器（菜单 `Select Capture Display`）
- 异常恢复：`DXGI_ERROR_ACCESS_LOST / INVALID_CALL` 自动重建 duplication，标题显示 `Reconnecting...`
- 调试信息（窗口标题）：
  - Capture FPS（1s 平均）
  - Render FPS
  - Latency（捕获到当前渲染时刻的粗估）
  - 当前显示器分辨率/刷新率
- 可选增强：
  - Click-through（鼠标穿透）
  - 透明度 60%~100%
  - 设置持久化（`%AppData%\MiniMonitorMirror\settings.ini`）

## 目录

```text
MiniMonitorMirror
  src/
    main.cpp
    App.h/.cpp
    Window.h/.cpp
    DxgiCapture.h/.cpp
    D3DRenderer.h/.cpp
    Tray.h/.cpp
    Hotkey.h/.cpp
    Settings.h/.cpp
    Util.h/.cpp
  MiniMonitorMirror.sln
  MiniMonitorMirror.vcxproj
  README.md
```

## 构建步骤（VS2022）

1. 用 Visual Studio 2022 打开 `MiniMonitorMirror.sln`
2. 选择 `x64` 平台（Debug 或 Release）
3. 直接 Build
4. 运行生成的 `MiniMonitorMirror.exe`

依赖库在工程里已配置：`d3d11.lib`, `dxgi.lib`, `d3dcompiler.lib`, `shlwapi.lib`

## 使用说明

- 启动后会自动枚举显示器，优先选择“非主显示器”作为捕获目标
- 右键窗口或托盘可打开菜单：
  - `Hide/Show`
  - `Always on Top`
  - `Lock Aspect Ratio`
  - `Show Debug Info`
  - `Click-through`
  - `Opacity`
  - `Select Capture Display`
  - `Exit`
- 快捷键：`Ctrl + Alt + M` 切换隐藏/显示
- 标题栏行为：默认无标题栏；鼠标移入窗口自动显示标题栏（便于操作）；移出自动隐藏

## 刷新率说明

项目通过 `EnumDisplaySettings(..., ENUM_CURRENT_SETTINGS, ...)` 读取当前输出刷新率（`dmDisplayFrequency`），用于：
- 估算捕获线程 `AcquireNextFrame` 的 timeout（接近 1 帧）
- 标题显示当前目标显示器 `@xxHz`

渲染侧使用 `Present(1,0)` 走显示同步，避免 `Sleep` 主限帧造成抖动。

## 稳定性处理

- 若捕获出现 `DXGI_ERROR_ACCESS_LOST` / `DXGI_ERROR_INVALID_CALL`：
  - 释放 duplication
  - 进入重连状态（约 700ms 重试）
  - 重连成功后自动恢复
- 退出时释放：
  - duplication / D3D 资源 / 线程
  - 托盘图标
  - 全局热键

## 已知限制

- 多 GPU（不同适配器）场景下，切换到某些输出可能失败（依赖 `DuplicateOutput` 与设备适配器匹配）；当前实现会重建设备尝试恢复，但复杂混合显卡场景仍可能受限。
- 标题栏显隐会触发窗口样式切换，极少数系统主题下可能出现 1px 边缘闪烁。
- 当前调试信息显示在窗口标题（未做 D3D 文本叠加）。

## 兼容性

- Windows 10 / 11 x64
- 需要显卡驱动支持 DXGI Desktop Duplication
