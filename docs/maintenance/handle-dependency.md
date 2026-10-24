# Handle 独立依赖

2026-10-24：基类迁入本地 Git 仓库 `C:/Users/lateef_zhou/Documents/HandleCore`，当前没有远端。`HandleBase.h`、通用 SerialHandle/SerialPort、可选 PcapHandle/PcapProtocol/PcapInterfaces 及独立测试在该库维护；PelcoDHandle/PelcoDProtocol 和两个仿真 Handle 留在本应用。

## 主程序接入

`cmake/HandleDependency.cmake` 是唯一版本声明：FetchContent 从本地 Git 仓库检出完整提交号，主程序、`tests/device-lifecycle`、`prototypes/sim-surface` 及 `tests/serial-protocol` 共用固定版本和 `Lidar::Serial`；主程序、生命周期和在线图表入口还启用 `HANDLECORE_WITH_PCAP` 并链接 `Lidar::Pcap`。串口协议独立探针不启用 Pcap，避免额外驱动依赖。不跟踪 master，也不直接编译库的可变工作目录。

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

库是 C++20 / Qt Core 的头文件目标，不产生额外 DLL。主程序仍需要 QML/Quick；Npcap/libpcap 依赖由可选 Pcap 目标传递，不再链接应用自有 NPCap::wpcap/Packet 目标。Windows 部署仍需 Npcap 驱动、wpcap.dll 及其 Packet.dll 依赖。应用 CMake 最低版本对齐库的 3.28。包含 `<HandleBase.h>` 的独立目标必须链接 `Lidar::HandleCore`，不添加旧路径回退或转发头。

## 库的独立验证与升级

在 HandleCore 仓库根目录执行：

```text
cmake -S . -B build -DCMAKE_PREFIX_PATH="<Qt 安装前缀>"
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

单配置生成器配置时加 `-DCMAKE_BUILD_TYPE=Release`。默认核心仅依赖 Qt Core，无 Qt Test/Gui/QML 或硬件；包括运行行为及四项参数约束拒编测试。要验证串口，加 `-DHANDLECORE_WITH_SERIAL=ON` 并提供 libserialport 安装前缀或 pkg-config 路径，另跑通用串口受控测试和实际库链接枚举。作为应用依赖时不添加库测试。完整契约见库自身 README。

升级顺序：在库内修改、验证、提交；再更新本应用唯一 `GIT_TAG`，重新配置并验证应用及相关探针，最后提交应用改动。只提交本地，不自动推送。

联调时可以显式使用 CMake 的 `FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE` 指向库工作目录；这会绕过版本检出，不能算锁定提交验证。正式验收使用新的构建目录，或先移除该覆盖再重新配置，并核对 `_deps/lidar_handle_core-src` 的 HEAD。

## 两端共用的边界

Handle 按通信方式和协议组织，Linux 桥接器与 Windows 官邸都能使用同一具体子类，不因当前设备接在哪一端就限制其复用。仅实际操作系统 API/驱动差异做平台适配。通用串口及 Pcap ARP/UDP 已迁入库，Pelco-D 留在本项目，两个仿真 Handle 与其余周边设备协议留后续。

RxTime 直接 using 标准库时间类型，应用自行登记 Qt/QML 类型。Device 的值持有、收包回调、同步停止、重连和 RX/TX 裁决保持原样。ARM 交叉编译、实物串口/网卡/USB 及服务部署仍待后续验证。

## 串口分层

`SerialHandle<Framer>` 负责共用连接和 I/O，onRX/onTX 保持纯虚，具体末端提供协议裁决及 Qt 信号。成帧器按值放在 SerialConn 中，随连接重建；一次字节块同步交出所有完整帧，再逐帧进入既有 RXRuling，HandleBase 无需扩展批量裁决或重试入口。

PelcoDFramer 使用固定七字节窗口，噪声校验失败即时移窗，正确帧立即交出。每个窗口字节记录所属读取块的观测 RxTime，避免重同步后错误沿用另一个块的时刻；这是软件观测时间，不保证硬件首字节时间。PelcoDHandle 仍将四字节命令封装为原有七字节报文。详细覆盖见 [协议专项](../../tests/serial-protocol/README.md)。

SerialParams 波特率为正整数，常用枚举只供界面选项；流控、有限写超时显式交入，默认保持原值。串口写互斥归连接，读取独立；不自动重发短写，不新增重连/关闭状态。库不包含 Pelco-D 或激光器、温控设备知识。

## Pcap 模块与表单边界

当前固定提交 `d3dbb9527c0ca25bb1c1f12a1559cef702edd1f5`。库 `PcapHandle.h` 管理单连接、ARP 状态及收发，`PcapProtocol.h` 提供 Ethernet/ARP/IPv4/UDP 和 BPF，`PcapInterfaces.h` 处理 Windows/Linux 网卡枚举。应用 `include/Device/PcapForm.h` 只提供四台网口设备共用的表单默认值、枚举索引缓存、输入检查和构参；失败借用现有 Handle 日志源，无新信号转发。官邸仍独持 QML 草稿，连接/重连快照不被表单编辑修改。

库独立配置加 `-DHANDLECORE_WITH_PCAP=ON` 即可验证 Pcap，默认不引入该依赖。Linux 由 pkg-config 强制 libpcap >= 1.10.0；Windows 查找 Npcap SDK 和运行库，按目标架构选择导入库，并从实际 wpcap.dll 检查其内 libpcap 版本，不以 Npcap 产品版本替代。非默认安装可以指定 `HANDLECORE_PCAP_INCLUDE_DIR`、`HANDLECORE_PCAP_LIBRARY` 和 `HANDLECORE_PCAP_RUNTIME`；Windows 交叉编译需显式提供目标运行库的 `HANDLECORE_PCAP_VERSION`，ARM 尚未验证。

主线程需运行事件循环。主动 send 在主线程同步执行；worker 裁决产生的 ARP 应答和暂存 UDP 补发，复制完整报文排队到主线程，队列仅弱持原连接，停止/重连后自然丢弃旧回包；Handle 析构使上下文队列失效。单句柄接收/发送并发为用户接受的使用假设，不宣称 libpcap 有通用保证。首次失败退出、后续失败每秒重连和 stop 同步等待保持；配置、激活、过滤器及发送失败有具体日志，不新增错误分类。

当前只支持普通 Ethernet、20 字节 IPv4 头、非分片 UDP 和既有 ARP。VLAN/其他链路头/选项/分片暂缓；不使用 Linux any 等非 Ethernet 捕获源。扩展时须共同更新识别、过滤和偏移。两个独立库探针覆盖生产线程/协议行为以及真实 libpcap 的枚举和离线 BPF，三份公共头分别编译；不打开实物网卡。准确结果见维护操作，不能据此宣称 ARM 或实物断连重连已经验证。
