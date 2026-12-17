# 原生 UICore 迁移（进行中）

## 当前范围

UICore 的 `http/native` 提供不带 QML 的可选目标 `Lidar::UICoreNative`。LiDAR_DataACQ 已接入一个温控原型，默认构建、现役启动和发版不变。原型仅回环监听，目前只读，页面在 WS 打开后请求官邸当前状态。温控官邸按轮合并变化的字段和图表样本为一条 JSON；网络层不存业务状态，也不补历史样本。

## 温控离线验收

1. 先按 UICore `http/native/README.md` 安装已固定的网络依赖；温控 CMake 需要可查找到 Drogon、JsonCpp、Qt Core 和原有的 libserialport。
2. 配置 `board/temperature` 时除现有 `LIDAR_TCM232_SOURCE` 外，加 `LIDAR_UICORE_NATIVE_SOURCE=<UICore checkout>`，构建 `lidar-temperature-native` 目标。
3. 跑 `python board/temperature/offline-native-test.py <exe> board/temperature/public`，不打开串口。也可用 `lidar-temperature-native --offline 18770 board/temperature/public` 后打开 `http://127.0.0.1:18770/`。不要在运行原温控进程的板上开启第二个串口进程。

## 还必须完成的发布门槛

- 现役 ARM64 工具链、运行依赖与启动/退出；总控及其余官邸接入；现有业务线程唯一持有设备。
- 用录制 CDL5 帧校验实际谱编码逐字节一致，验收连续正常谱、慢客户端和不受阻的控制回执。当前网络测试只用合成二进制内容，不是 CDL5 编码验收。
- 完成 LAN 入口鉴权和部署入口验证。原生版接住页面、任务和谱流之后，同一轮移除 Node、旧 WS 适配和过渡用 Nginx 配置/产物；回滚使用旧 Release，不在新版内保留两套。
