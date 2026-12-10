# 铭辰转台 Web 回读

Linux 进程通过 libpcap 接收 MCZT46 的自动上报，复用 `McztVocab` 的帧校验和角度解码。接收筛选使用型号配置的 `192.168.6.6:2000 → 192.168.6.10:1000`。程序只读以太网帧，按 100 ms 间隔向 Web 服务交付角度。页面保留最近 300 个样本。

## 构建

从主程序根目录使用带 Qt Core 和 libpcap 的板端工具链。源码分别使用主程序 3.3.2 固定的铭辰 `3ad2ac5`、HandleCore `be2d310`、FamilyCore `eaf89bd` 和 Algorithm `652b2b4`。

```sh
cmake -S board/gimbal -B build/board-gimbal \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIDAR_MCZT_SOURCE=/path/to/McztDevice \
  -DLIDAR_HANDLECORE_SOURCE=/path/to/HandleCore \
  -DLIDAR_FAMILYCORE_SOURCE=/path/to/FamilyCore \
  -DLIDAR_ALGORITHM_SOURCE=/path/to/Algorithm
cmake --build build/board-gimbal
```

## 接入

先确认转台的上报确实能到达所选板端网卡。将 `--gimbal-source /path/to/lidar-gimbal --gimbal-interface eth0` 加到温控 Web 服务启动参数，温控与转台共用 `8770`。有现场确认的安装标定时，再传 `--gimbal-mounting 方位角,高度角,翻滚角`，单位为度。世界角由原 `WorldModel` 换算，未传标定时页面只显示实测转台角。

可用 `lidar-gimbal --replay capture.pcap [方位角 高度角 翻滚角]` 离线核对 UDP 和角度解码。
