# Handle 独立依赖

> **现行主仓只保留 HTTP 应用。** 下方关于 Windows 主程序及 QML/Quick 的说明是历史记录，不改变 HandleCore 支持的平台。

2026-10-24：HandleCore 已以 MIT 许可证发布至公开仓库 [Lateef-ZHOU/HandleCore](https://github.com/Lateef-ZHOU/HandleCore)，版权署名为周涛（ZHOU TAO）。`HandleBase.h`、通用 SerialHandle/SerialPort、可选 PcapHandle/PcapProtocol/PcapInterfaces 及独立测试在该库维护；PelcoDHandle/PelcoDProtocol 归 SqafDevice；仿真 Handle、内部协议、运动模型及合成器归对应官邸。

## 主程序接入

2026-10-25：HandleCore 回调整理已发布，公共 FetchContent 固定提交 `a53569c6af437b3c7ead4e8cb62be0ba28f06f61`。该版本将固定 dispatch_ 成员改为私有静态工厂，并将虚拟云台 sink 移入定时器槽；收发、裁决、重连和关闭语义保持。主程序从 GitHub 拉取该提交，不依赖本地库工作目录；远端拉取、构建与运行的验证记录见维护操作。

`cmake/HandleDependency.cmake` 是唯一版本声明：FetchContent 默认从 `https://github.com/Lateef-ZHOU/HandleCore.git` 检出完整提交号，不选择模块。库的四个可选模块默认 OFF；主程序、`tests/device-lifecycle` 和 `prototypes/sim-surface` 各自在引入前显式启用 SERIAL / PCAP / SIM_GIMBAL / SIM_CARD，`tests/serial-protocol` 只启用 SERIAL。仅包含公共版本文件的调用方取得 Core，不因共享版本声明而引入串口或驱动。不跟踪 master，也不直接编译库的可变工作目录。

无需预先把库放在应用旁边，新构建目录按原命令配置即可。已有构建目录若保存了旧的本地地址，清除这一项缓存后重新配置：

```text
cmake -S . -B build -U LIDAR_HANDLE_CORE_REPOSITORY
cmake --build build --config Release --parallel 4
```

离线或使用镜像时，可显式指定包含锁定提交的 Git 仓库；普通配置不会强行覆盖此选择：

```text
cmake -S . -B build -DLIDAR_HANDLE_CORE_REPOSITORY="<HandleCore Git 镜像目录或 URL>"
cmake --build build --config Release --parallel 4
```

默认首次配置需要 Git 和访问 GitHub 的网络，不需要 GitHub 登录。生成的 `build/_deps/lidar_handle_core-src` 是锁定提交的构建副本，不在其中修改源码。核对其 HEAD 与公共声明中的 GIT_TAG 一致；源码覆盖应为空。

库是 C++20 / Qt Core 的头文件目标，不产生额外 DLL。库的支持下限为 Qt Core 6.8.3、CMake 3.28；主程序继续使用 Qt 6.11.2 及 QML/Quick。Serial 要求 libserialport >= 0.1.1，Config 或 pkg-config 两种入口均验证实际头文件，支持没有 ConfigVersion 的包。Pcap 要求 libpcap >= 1.10.0，依赖由可选目标传递。Windows 构建需 Npcap SDK，运行需驱动及 wpcap.dll、Packet.dll。第三方依赖不随源码仓库分发，授权边界见库的 THIRD_PARTY_NOTICES.md。包含 `<HandleBase.h>` 的独立目标必须链接 `Lidar::HandleCore`，不添加旧路径回退或转发头。

## 库的独立验证与升级

在 HandleCore 仓库根目录执行：

```text
cmake -S . -B build -DCMAKE_PREFIX_PATH="<Qt 安装前缀>"
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

单配置生成器配置时加 `-DCMAKE_BUILD_TYPE=Release`。默认核心仅依赖 Qt Core，无 Qt Test/Gui/QML 或硬件；包括运行行为及四项参数约束拒编测试。要验证串口，加 `-DHANDLECORE_WITH_SERIAL=ON` 并提供 libserialport 安装前缀或 pkg-config 路径，另跑通用串口受控测试和实际库链接枚举。作为应用依赖时不添加库测试。完整契约见库自身 README。

升级顺序：在库内修改、验证、提交，经用户授权推送并确认提交可从远端拉取；再更新本应用唯一 `GIT_TAG`，重新配置并验证应用及相关探针，最后提交应用改动。后续推送仍需用户指示，不让消费项目固定尚未发布的提交。

库提供 `ci/verify.cmake`，本地与 GitHub Actions 共用 core / serial / pcap / sim-gimbal / sim-card / all 六组独立配置。普通 Windows runner 验证 Core 和仿真模块，Linux runner 验证六组；Windows 全模块 job 需要预置 Npcap 的 runner，默认不派发。README 负责接入，docs/reference.md 保存详细契约和迁移验证，docs/ci.md 说明环境与复现。远端结果见 [Actions](https://github.com/Lateef-ZHOU/HandleCore/actions/workflows/verify.yml)，本次固定提交与双平台验证详见维护操作；未登记的专用 Windows runner 不计作通过。

联调时可以显式使用 CMake 的 `FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE` 指向库工作目录；这会绕过版本检出，不能算锁定提交验证。正式验收使用新的构建目录，或先移除该覆盖再重新配置，并核对 `_deps/lidar_handle_core-src` 的 HEAD。

## 两端共用的边界

Handle 按通信方式和协议组织，Linux 桥接器与 Windows 官邸都能使用同一具体子类，不因当前设备接在哪一端就限制其复用。仅实际操作系统 API/驱动差异做平台适配。通用串口、Pcap ARP/UDP、虚拟云台及虚拟采集执行机制已迁入库；Pelco-D、LiDAR 采样与合成留在本项目，其余周边设备协议留后续。

RxTime 直接 using 标准库时间类型，应用自行登记 Qt/QML 类型。Device 的值持有、收包回调、同步停止、重连和 RX/TX 裁决保持原样。ARM 交叉编译、实物串口/网卡/USB 及服务部署仍待后续验证。

## 串口分层

`SerialHandle<Framer>` 负责共用连接和 I/O，onRX/onTX 保持纯虚，具体末端提供协议裁决及 Qt 信号。成帧器按值放在 SerialConn 中，随连接重建；一次字节块同步交出所有完整帧，再逐帧进入既有 RXRuling，HandleBase 无需扩展批量裁决或重试入口。

PelcoDFramer 使用固定七字节窗口，噪声校验失败即时移窗，正确帧立即交出。每个窗口字节记录所属读取块的观测 RxTime，避免重同步后错误沿用另一个块的时刻；这是软件观测时间，不保证硬件首字节时间。PelcoDHandle 仍将四字节命令封装为原有七字节报文。详细覆盖见 [协议专项](../../tests/serial-protocol/README.md)。

SerialParams 直接持有 std::string portName，不携带 SerialPortInfo 的显示描述；枚举展示仍使用 SerialPortInfo。官邸和桥接器仅将端口名交给型号构参，原始字节编码保持；默认比较仍覆盖全部实际连接设置。波特率为正整数，常用枚举不限制自定义速率；流控、有限写超时显式交入，默认保持原值。串口写归所属主线程，读取独立；不自动重发短写，不新增重连/关闭状态。库不包含 Pelco-D 或激光器、温控设备知识。

SerialConn 的端口结构先由局部 unique_ptr 保管，连接对象构造成功后再交接，共享控制块分配失败由删除器收尾。关闭与释放统一在私有析构中，static close 仅执行 delete；最后一份共享连接释放前保留资源。工厂打开/配置失败直接返回空，成功直接返回非 const 局部 conn；分配异常仍向调用方传播，不增加状态或第二条关闭链。

## Pcap 模块与表单边界

固定提交统一见 `cmake/HandleDependency.cmake`。库 `PcapHandle.h` 管理单连接、ARP 状态及收发，`PcapProtocol.h` 提供 Ethernet/ARP/IPv4/UDP 和 BPF，`PcapInterfaces.h` 处理 Windows/Linux 网卡枚举。应用 `include/PcapForm.h` 只提供四台网口设备共用的表单默认值、枚举索引缓存、输入检查和构参；失败借用现有 Handle 日志源，无新信号转发。官邸仍独持 QML 草稿，连接/重连快照不被表单编辑修改。

库独立配置加 `-DHANDLECORE_WITH_PCAP=ON` 即可验证 Pcap，默认不引入该依赖。Linux 由 pkg-config 强制 libpcap >= 1.10.0；Windows 查找 Npcap SDK 和运行库，按目标架构选择导入库，并从实际 wpcap.dll 检查其内 libpcap 版本，不以 Npcap 产品版本替代。非默认安装可以指定 `HANDLECORE_PCAP_INCLUDE_DIR`、`HANDLECORE_PCAP_LIBRARY` 和 `HANDLECORE_PCAP_RUNTIME`；Windows 交叉编译需显式提供目标运行库的 `HANDLECORE_PCAP_VERSION`，ARM 尚未验证。

主线程需运行事件循环。主动 send 在主线程同步执行；worker 裁决产生的 ARP 应答和暂存 UDP 补发，复制完整报文排队到主线程，队列仅弱持原连接，停止/重连后自然丢弃旧回包；Handle 析构使上下文队列失效。单句柄接收/发送并发为用户接受的使用假设，不宣称 libpcap 有通用保证。首次失败退出、后续失败每秒重连和 stop 同步等待保持；配置、激活、过滤器及发送失败有具体日志，不新增错误分类。

当前只支持普通 Ethernet、20 字节 IPv4 头、非分片 UDP 和既有 ARP。VLAN/其他链路头/选项/分片暂缓；不使用 Linux any 等非 Ethernet 捕获源。扩展时须共同更新识别、过滤和偏移。两个独立库探针覆盖生产线程/协议行为以及真实 libpcap 的枚举和离线 BPF，三份公共头分别编译；不打开实物网卡。准确结果见维护操作，不能据此宣称 ARM 或实物断连重连已经验证。

## 仿真 Handle 与业务边界（2026-11-03）

SimGimbalDevice 维护 SimGimbalHandle、SimGimbalProtocol 和 GimbalMotion；SimCardDevice 维护 SimCardHandle、SimCardProtocol 和实际合成器。原有 HandleCore 仿真开关已删除。

两仓的 `handle/` 子目录独立提供原目标 `Lidar::SimGimbal` / `Lidar::SimCard`，只需 Qt Core；完整官邸自动装配。主程序由官邸引入，无界面生命周期/Collector 探针通过 ResidenceHeaders.cmake 仅加载各 handle/ 子目录。没有保留重复源码、旧路径转发头或第二套实现。

本轮运行头文件原样迁移：运动模型、固定累积窗口、请求号、合成器连接期状态、线程投递、重连、取消与同步关闭均不改。对应测试随源码迁入官邸 tests/handle，完整官邸 CTest 与独立 Handle 构建均包含它们。详细契约见两官邸 README。
