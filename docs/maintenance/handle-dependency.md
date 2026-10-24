# Handle 独立依赖

2026-10-24：基类迁入本地 Git 仓库 `C:/Users/lateef_zhou/Documents/HandleCore`，当前没有远端。`HandleBase.h`、独立构建和测试只在该库维护；具体传输子类仍在本应用。

## 主程序接入

`cmake/HandleDependency.cmake` 是唯一版本声明：FetchContent 从本地 Git 仓库检出完整提交号，主程序、`tests/device-lifecycle` 和 `prototypes/sim-surface` 均链接 `Lidar::HandleCore`。不跟踪 master，也不直接编译库的可变工作目录。

默认目录布局如下，按原命令配置应用即可：

```text
Documents/
  HandleCore/       # 独立 Git 仓库
  LiDAR_DataACQ/    # 应用仓库
```

其他位置或工作树可指定仓库路径（需包含锁定的提交）：

```text
cmake -S . -B build -DLIDAR_HANDLE_CORE_REPOSITORY="C:/Users/lateef_zhou/Documents/HandleCore"
cmake --build build --config Release --parallel 4
```

首次配置需要 Git 和本地库仓库，CMake 不会访问 GitHub。生成的 `build/_deps/lidar_handle_core-src` 是锁定提交的构建副本，不在其中修改源码。日后发布远端，只替换仓库地址，继续固定提交号。

库是 C++20 / Qt Core 的头文件目标，不产生额外 DLL。主程序仍需要自己的 QML/Quick、Npcap 等依赖。应用 CMake 最低版本对齐库的 3.28。包含 `<HandleBase.h>` 的独立目标必须链接 `Lidar::HandleCore`，不添加旧路径回退或转发头。

## 库的独立验证与升级

在 HandleCore 仓库根目录执行：

```text
cmake -S . -B build -DCMAKE_PREFIX_PATH="<Qt 安装前缀>"
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

单配置生成器配置时加 `-DCMAKE_BUILD_TYPE=Release`。仅依赖 Qt Core，无 Qt Test/Gui/QML 或硬件；包括运行行为及四项参数约束拒编测试。作为应用依赖时不添加库测试。完整契约见库自身 README。

升级顺序：在库内修改、验证、提交；再更新本应用唯一 `GIT_TAG`，重新配置并验证应用及相关探针，最后提交应用改动。只提交本地，不自动推送。

联调时可以显式使用 CMake 的 `FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE` 指向库工作目录；这会绕过版本检出，不能算锁定提交验证。正式验收使用新的构建目录，或先移除该覆盖再重新配置，并核对 `_deps/lidar_handle_core-src` 的 HEAD。

## 两端共用的边界

Handle 按通信方式和协议组织，Linux 桥接器与 Windows 官邸都能使用同一具体子类，不因当前设备接在哪一端就限制其复用。仅实际操作系统 API/驱动差异做平台适配；本次不重构或迁移子类。

RxTime 直接 using 标准库时间类型，应用自行登记 Qt/QML 类型。Device 的值持有、收包回调、同步停止、重连和 RX/TX 裁决保持原样。ARM 交叉编译、实物串口/网卡/USB 及服务部署仍待后续验证。
