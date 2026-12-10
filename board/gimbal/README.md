# 铭辰转台 Web 回读

Linux 进程实例化原 `McztDevice`，用相同的 `open()` 连接选中的网卡。以太网收发、ARP、型号解帧和设备生命周期沿用原实现。Web 入口只订阅 `anglesReady` 中的水平角和俯仰角，按 100 ms 间隔交给页面，保留最近 300 个样本。

## 构建

从主程序根目录用带 Qt Core 和 libpcap 的板端工具链构建。铭辰使用已拆出 QML 注册的 `c2ed456`。FamilyCore 使用主程序固定的 `eaf89bd`，HandleCore、DeviceCore 和 Algorithm 沿用主程序的固定声明。

```sh
cmake -S board/gimbal -B build/board-gimbal \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIDAR_MCZT_SOURCE=/path/to/McztDevice \
  -DLIDAR_FAMILYCORE_SOURCE=/path/to/FamilyCore
cmake --build build/board-gimbal
```

## 接入

先确认板端所选网卡与转台接在同一条网络上，铭辰由该网卡上的 `PcapHandle` 应答其控制端地址 `192.168.6.10`。将 `--gimbal-source /path/to/lidar-gimbal --gimbal-interface eth0` 加到温控 Web 服务启动参数，温控与转台共用 `8770`。
