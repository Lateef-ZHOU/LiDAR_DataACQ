# CDL5 ADC0 三门宽交付核查（2026-11-05）

范围：核查 `Downloads/CDL5_ADC0_10k_6m15m30m_0x26110401_sd_boot_complete/yingfuchaishi`，与 `Downloads/capture-10k` 及现行 cdl5Device 对照。首次交付核查未连接板卡；随后部署前实机核查见下节。交付包版本不能作为当前板卡版本。

## 数据语义发生变化，字节布局保持

新 PL 版本 `0x26110401`，仍为 Profile 7、10 kHz、三路各 240 门 × 240 频点。三路全部取物理 ADC0：

| DMA 槽 | 有效采样点 | 名义门宽/门距 | 240 门窗口覆盖长度 | 按门起点表示的末门位置 |
|---|---:|---:|---:|---:|
| 0 | 20 | 6 m | 1,440 m | 1,434 m |
| 1 | 50 | 15 m | 3,600 m | 3,585 m |
| 2 | 100 | 30 m | 7,200 m | 7,170 m |

上述距离使用工程的 500 MSPS、光速约 3×10⁸ m/s 约定，未计固定链路延迟/距离零点标定。门宽不是已经实测确认的整机光学距离分辨率。每一路自身均匀，三路门号相同不代表同一斜距。

源码依据：`source/10_fpga/00_cdl_power/source/rtl/cdl/c33_core.v` 的 `C33_ADC0_MULTIRES` 分支固定取 ADC0，分别设置每门 10/25/50 个双采样字，并强制调度器 `range_mode=1`；`c33_sched.v` 连续分门。原 channel-map 仅保留寄存器兼容，不再选择物理 ADC。

FFT 仍为 512 点；实际样本去均值后补零。输出仍是 V5、小端 FP32、32 字节帧头和每元素 32 字节记录；前三个 float 为三路功率，后两路为零，其余为 gate/bin/帧号等 meta。现有顺序解析并追加三份 double 数组的方式可继续使用。

一帧 `(240×240+1)×32=1,843,232` 字节，DMA Handle 仍可交付 1800 块 1024 字节及末块 32 字节，Bridge 无需按新门宽重新分包。

## 需要修改的上位机语义

- 三路名称由 ADC0/1/2 改为 ADC0 的 6/15/30 m 数据通道；绘图、保存名称及标定配置均不能继续暗示三个物理 ADC。
- 每路独立提供距离坐标、显示范围和风廓线高度换算。现行 `WindProcessing.h::gateRanges()` 只按 Profile/range_mode 产生共用门位，不能沿用到新版。
- 新版仍使用 Profile 7、相同尺寸、相同活动槽 mask，帧头没有 PL 版本或三门宽表。随包实测帧的 range_mode 甚至为 0，但 RTL 实际仍是三路各自均匀。因此不能从现有帧头自动区分旧 P7 与新版，也不能再让 range_mode 决定这版距离轴。后续应明确型号/规格映射，或另行约定版本信息传递；本轮不改协议。
- 频率网格仍为 500 MHz/512，随包帧首 bin 为 15；距离门变窄不代表 FFT 点数改变。有效样本长度不同会影响谱幅与展宽，原功率归一化待办保留，不能未经定义就除以一个统一系数。空输入验帧不能代替已知信号下的功率/速度/CNR标定。

## ARM、内核与驱动

本轮独立比对结果：

- 新包 `boot/base_inputs` 三文件与旧 capture-10k 的 BOOT.BIN、image.ub、boot.scr 完全相同。
- 新 BOOT.BIN 仅偏移 251136、长度 26510780 的 PL 载荷变化，其他字节不变。
- 解出两份 FIT 后，kernel 与 DTB 数据完全相同。rootfs 中数据/权限变化仅为 `usr/bin/cdl5_ps_service`、`etc/cdl5/cdl5_ps_service.conf` 和新增 `etc/cdl5/adc0_multires_boot.json`；内核模块数据保持。
- 对照旧 `PS_compiled_inputs.zip`，共同 app 源文件仅 `hardware_access.h` 和对应版本识别测试有差异；生产变化是在 Profile 7、ADC coupling 判断中接受 `0x26110401`。
- 包内 DMA 驱动源码只有 START/WAIT/RESET，没有我们维护版本的 WAIT_KEEP。现行 DMA Handle 使用 WAIT_KEEP 短等待，因此不能用交付包原驱动/整份 image.ub 覆盖现有维护系统。

现有 DMA Handle 按几何寄存器读取 Profile/尺寸并配置累积，未硬编码旧 PL 版本；三门宽不改变其字节传输职责。源码核查支持沿用现有内核、自维护 DMA 驱动及 Bridge 转发路径，之后仍须用新 PL 实测启动、采集、取消和关闭。部署时保留现有分层系统、服务与镜像，不照搬供应包的整套根文件系统。

## 部署前实机核查：还需适配 root 内的初始化程序

2026-11-05 实读板卡版本 `0x26090301`、周期 25000、geometry `0x7600f0f0`，当前为原 10 kHz 逻辑，尚未更换三门宽版本。

开机不是直接启动 Bridge：`S11cdl33-service` 先运行 `/root/apps/cdl/bin/cdl5_ps_service`，等待数据链路就绪并设置 ADC AC 耦合；随后 `S13cdl5-bridge` 停掉该程序、接管 DMA。因而旧程序即使在正常采集时不运行，仍是启动依赖。

从板卡下载现用二进制（SHA256 `c69fbaec71ee38d4d9ad7b8f53d5b7536ed5adf47ccd60d4e1ae358d895449d9`），对其版本识别机器码进行离线仿真：旧 `0x26090301` 进入 Profile 7 分支；新 `0x26110401` 进入返回 `-1` 的拒绝分支。此验证使用模拟寄存器，不操作实物 FPGA。供应包源码对应增加了新版本的 Profile 7 与 ADC 耦合识别，和此结果一致。

结论：内核、设备树、自维护 DMA 驱动及公共系统库无需因这次逻辑调整而替换；但不能据此推断 root 镜像也无需改动。必须先给现用初始化程序补齐新版本支持，再更新 root 镜像与 BOOT。不要直接用供应包整套系统覆盖，也不要未经核对用其程序替换现用维护版本。

本轮仅备份现有 BOOT，未替换、未重启，未改 root 镜像或 eMMC 数据。证据位于本机 `build/adc0-boot-preflight/`，包含现用二进制、机器码、版本分支离线验证结果、实机寄存器及备份记录。

## 验证证据与边界

本轮重新解析随包 `candidate_frames/frame_0.bin` 至 `frame_2.bin`：三帧各 1,843,232 字节、每路 57,600 个有限非负 FP32，逐记录 gate/bin/sequence/tail 正确，两个非活动槽为零。头部 format=0x05040607、geometry=0x00f000f0、period=25000、accum=10000、profile=7、firstBin=15、range_mode=0。SHA256 与随包记录一致。

本机证据：`build/inspect-adc0-delivery.py`、`build/adc0-delivery-inspection.json`。供应方文档记录三帧空输入热加载通过及静态签核通过；同时明确新 SD 镜像冷启动、已知频率输入、光学分辨率和长时间运行尚未验证。本轮没有把这些边界提升为已经完成。
