# Linux 构建与无窗口验证

本仿真分支仅编译虚拟云台、虚拟采集卡、三个任务与共享算法/绘图。实物型号、串口/抓包 Handle、对应工厂入口及 Npcap/libserialport 依赖已删除。`SimCardConfig` 独持 450×200、频点到风速换算、65535 计数上限和门距；不借用实卡协议头。

## 环境与构建

验证基线：Ubuntu 24.04 x86_64、GCC 13、CMake 3.28、Qt 6.11.2。Qt 需要 qtbase、qtdeclarative、qtshadertools、qtsvg；包括 GuiPrivate 头和 QML 的 Quick/Controls/Layouts/FluentWinUI3 导入。QRhi 使用私有 API，升级 Qt 应重新构建和验证。

Ubuntu 编译/运行依赖：

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build python3 \
  libgl1-mesa-dev libxkbcommon-dev libxcb-cursor0 libfontconfig1 libegl1 \
  libdbus-1-3 fonts-noto-cjk
```

另行安装官方 Qt 6.11.2 Linux 桌面开发包；Ubuntu 24.04 自带的旧 Qt 不满足本程序 API。不要把 Windows Qt 目录交给 Linux 编译器。Qt 安装器提供的 ICU 等运行库也应保留，裸解压 Qt 仓库归档需要完成前缀/运行库路径配置。

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.11.2/gcc_64
cmake --build build --parallel 4
```

CMake 不再写死工具安装路径。Windows 仍用 MSVC、同版本 msvc2022_64 Qt 和 /W4；Linux 用 -Wall -Wextra -Wpedantic。Windows 图标/版本资源、Direct3D11 和 .cmd 启动器只在 Windows 生效。Linux 使用 Noto Sans CJK SC，Windows 使用微软雅黑。

## 无窗口运行

```sh
mkdir -p /tmp/lidar-output
cd /tmp/lidar-output
/path/to/build/LiDAR_DataACQ --fixedAxis 60 0 --accumulate 2 --settle 2
```

带任务参数时默认选择 offscreen，无需 DISPLAY、Wayland 或 GPU 设备。仍创建 QML 官邸及历史对象，角度/风场更新参与采样；隐藏的 Surface 不准备显示数据，不提交绘制帧。Qt Gui/Quick、QML 插件、字体及其系统共享库仍是运行依赖，不能只复制可执行文件。

默认在工作目录生成 simulation.json；`--config /path/to/existing.json` 可使用只读配置。所有风场类型保持，任务通过命令行单独指定。产物保存在工作目录的 Rawspec、Radialwind、Windprofile 中；谱为 450×200 个小端 double，完整文件 720000 字节。

Ctrl+C / `kill -TERM <pid>` 由主线程转入原取消链，然后退出事件循环。已经执行中的收包/合成/处理线程仍按原析构约束同步结束，不等待尚未完成的累积窗口，不增加保存队列排空。退出瞬间的最后一帧和独立保存允许不完整；验证检查已完成产物，不把此策略误判为退出依赖错误。

## 验证入口

```sh
python3 tests/sim-runtime/cli.py --exe build/LiDAR_DataACQ --out /tmp/lidar-cli-check
cmake -S tests/sim-ui -B build/sim-ui -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/Qt/6.11.2/gcc_64
cmake --build build/sim-ui --parallel 4
QT_QPA_PLATFORM=offscreen build/sim-ui/sim_ui_probe /tmp/lidar-runtime-check --runtime
```

CLI 脚本在 Linux 发送真实 SIGTERM/SIGINT，验证三种任务连续出谱、径向风/四束风廓线保存、double 帧尺寸和值域、只读配置不被覆盖、长累积中取消及退出码。runtime 探针检查完整 JSON、全部风场模式恢复、主线程信号分派、解除锁和隐藏时不提交绘制帧。生命周期、Collector、风廓线和保存专项各自位于 tests 对应目录；CMake 都使用外部提供的 Qt 路径。

Docker 多阶段镜像、卷挂载和 PID 1 的 docker stop 验证已完成；使用方式见 [Docker使用说明](Docker使用说明.md)，实际结果见维护操作。
