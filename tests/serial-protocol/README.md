## 2026-11-14：发送接口适配

单条发送使用只读 span，输入子区间直接借用；测试复用 CallbackHandle 实现 onData，异步留存收到的字节时复制拥有。补齐 Boost.CircularBuffer 链接，build/sendspan-serial 独立构建及 CTest 1/1 通过。

# Pelco-D 串口验证

此入口使用 Qt Core、DeviceCore 和独立库的 `Lidar::Serial`，不编译设备/QML/绘图。使用亚安官邸的 PelcoDHandle/PelcoDProtocol 和 Boost.CircularBuffer，及依赖版本自带的测试 C API 替身（本地验证允许源码覆盖）；生产代码不增加测试入口或依赖测试头。

```text
cmake -S tests/serial-protocol -B build/serial-protocol -DCMAKE_PREFIX_PATH="<Qt 前缀>;<libserialport 前缀>"
cmake --build build/serial-protocol --config Release --parallel 4
ctest --test-dir build/serial-protocol -C Release --output-on-failure
```

Linux 单配置生成器加 `-DCMAKE_BUILD_TYPE=Release`。libserialport 没有 CMake 包时由独立库使用 pkg-config；可以通过 PKG_CONFIG_PATH 指向用户前缀。独立库位置不在并列目录时设置 `LIDAR_HANDLE_CORE_REPOSITORY`，始终按应用声明的完整 SHA 检出。

覆盖：

- 两帧之间 13 个边界的 8192 种拆包组合；一块多个完整帧在同次 feed 内交完，半帧只留尾部。
- 4096 字节噪声、错误校验、半帧后跟多帧；重同步时保留帧头所在读取块的 RxTime。
- 固定 Pelco-D 发送字节及非法四字节命令拒绝，保持原地址 0x01 和校验规则。
- 实际生产 Handle → SerialConn → 成帧器 → RX 裁决 → 回调链，单次读取两帧与连续千帧；跨 256 字节读取块保持顺序。
- I/O 失败重连后不拼接旧半帧，析构释放连接；回调仍在收包线程，时间仍为 RxTime。

通用串口的参数、写失败/短写、主动发送与 Reject 均在所属线程发送、回调期间停止和半开资源清理在 HandleCore 的 serial_probe 中验证。serial_link_probe 另行真正链接 libserialport 并枚举端口。

测试不打开实物串口，不能代替串口线、驱动、USB 拔插及 ARM 设备验证。主程序 Windows 四件套和设备生命周期入口保持独立执行。
