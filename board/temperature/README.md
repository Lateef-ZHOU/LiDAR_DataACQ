# 业贤温控 Web

页面回读型号、序列号、实际温度、调节温度、输出状态和风扇状态。温度、电流、电压按板端回报时刻绘制，保留最近 300 个样本。WebSocket `/temperature` 连接时发送状态和历史，随后推送回报。

## 本机预览

在本目录执行以下命令，用浏览器打开 [温控预览](http://127.0.0.1:8770/)。演示模式用独立的数据源，每秒追加一组模拟读数。

```sh
npm ci
npm run preview
```

## 板端构建

从主程序根目录使用板端 Qt Core 和 libserialport 工具链。`LIDAR_TCM232_SOURCE` 指向已完成 ARM64 移植的温控检出 `52cff44`。

```sh
cmake -S board/temperature -B build/board-temperature \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIDAR_TCM232_SOURCE=/path/to/TCM232Device
cmake --build build/board-temperature
```

在温控串口已交给此程序、板端运行库可用的环境中，用以下命令启动只读回报服务。串口参数传实际的稳定设备路径。服务每秒查询温控和风扇，浏览器断开后查询继续。服务退出时关闭子进程的输入管道，子进程在所属线程退出并释放串口。

```sh
node serve.mjs --source /path/to/lidar-temperature --serial /dev/serial/by-path/<port>
```

服务默认监听 `127.0.0.1:8770`，可经 SSH 转发访问。局域网联调时可用 `--host` 指定监听地址。

演示模式还提供独立的 [转台预览](http://127.0.0.1:8771/)。实机转台可通过 `--gimbal-source /path/to/lidar-gimbal --gimbal-interface eth0` 启用，默认端口 `8771`。使用总控时，通过总控的设备入口打开各自的浏览器标签页。 [转台接入说明](../gimbal/README.md#接入)
