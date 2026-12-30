# 试用包组件

- Qt 6.9.3 的 Core、Gui、Widgets、Network、SerialPort 及 Windows、offscreen 平台插件采用动态链接。保留可替换的 Qt DLL 与插件。随包 licenses 包含 Qt 模块清单及 LGPLv3、GPLv3 文本。对应源码可从 [Qt 6.9.3 源码目录](https://download.qt.io/archive/qt/6.9/6.9.3/submodules/) 获取 qtbase 和 qtserialport。
- Eigen 3.4.0 作为 C++ 头文件使用。许可文件见 licenses/COPYING.*，源码见 [Eigen 3.4.0](https://gitlab.com/libeigen/eigen/-/tree/3.4.0)。
- Windows x64 运行库来自 Visual Studio 2022 安装中的 Microsoft.VC143.CRT。
- 仅含程序生成的合成样例。原厂工程、MATLAB 和现场协议配置不随包分发。
