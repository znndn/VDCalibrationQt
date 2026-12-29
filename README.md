# VDCalibrationQt

`D:\WorkSpace\CalibrateFull+mHand20260717` 的 Qt 6 (`QWidgets`) 重构工程。

## 本机环境
- **Qt**: `C:\Qt\6.9.3\msvc2022_64`（使用原生 `Fusion` 风格，**无 QSS**）
- **Compiler**: MSVC 2022 (`C:\BuildTools\VS2022`, `cl.exe 14.44.35207`) + Windows SDK `10.0.26100.0`
- **Build Tools**: CMake 4.5.2 + Ninja 1.13.2
- **Editor**: VS Code + `qt-cpp-pack` + `cmake-tools` + `cpptools` (`cppvsdbg`)

## Phase 1 范围
- 仅使用原生 `QWidgets` + `QHBoxLayout` / `QVBoxLayout` / `QGridLayout` + `QSplitter` + `QStackedWidget`（零 QSS，无 `setStyleSheet`）。
- 保留原版中文文案，默认启动为**未连接**状态。
- 可通过顶部菜单栏 **「预览」** 自由切换界面状态（未连接 / 已连接 / 数据可视化 / 出厂校准 / 异常检测）与权限级别（普通用户 / 管理员 / 开发者）。
- `axes1`（节点拓扑图）与 `axes2`（曲线/校准状态图）当前使用 `PlaceholderCanvas` 占位，暂不绘制图像。

## 常用操作（VS Code）
- 打开工程：`code D:\WorkSpace\VDCalibrationQt`
- 默认使用 `CMakePresets.json`（`debug` / `release`），按 `F5` 使用 `cppvsdbg` 调试。
- 命令行构建与验证：
  - `.\scripts\build.ps1 -Config Debug -SmokeTest`
  - `.\scripts\build.ps1 -Config Release -SmokeTest`
  - `.\scripts\build.ps1 -Config Release -Deploy`
- 双击 `.ui` 文件会打开 Qt Designer。

## 目录结构
- `src/core/UiTypes.h` — UI 状态枚举与 Mock 节点数据
- `src/ui/` — 主窗口与各独立面板（`.ui/.h/.cpp`）
- `src/protocol/` — [预留] Phase 2 串口通信与协议编解码
- `src/algo/` — [预留] Phase 3 校准与检测算法（Eigen3）
- `tests/` — [预留] 单元测试
