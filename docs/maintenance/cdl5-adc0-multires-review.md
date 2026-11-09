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

### 配套备份与候选初始化程序（2026-11-05 后续）

已在 SD 的 `codex_adc0_multires_backup_20261105_214938` 和本机 `build/adc0-deploy-20261105/` 保存配套 BOOT、root-home 镜像、校验文件及现用初始化程序，逐文件校验一致，并附离线恢复说明。候选 BOOT 从板上现用镜像组装，只替换 PL 载荷和描述名称，其余启动分区保持；尚未写入板卡。

用户补充的 `Downloads/261010_070309_5k基础采集` 包含完整源码，其构建标识为 `cdl_power_ps_service_flight_contract3_p9_custom_rate_stop`，与板上 `cdl_power_ps_service_v52_port_independent_laser_u64` 不同，不能作为 V52 的同版源码。已复制到本机候选目录，在 Profile 7 和 ADC 耦合支持判断中各增加 `0x26110401`，未修改交付源目录。

候选程序通过 ARM GCC 9.2.1 的 `-Wall -Wextra -Werror` 编译；新增测试覆盖新旧版本识别、未知版本拒绝、ADC 耦合支持及 JESD 就绪/异常状态。候选二进制 SHA256 为 `51adac647707ec56e56fc6fd27449fa13f50921e50fa97ab629230119fc2b6cc`。这些结果只证明该源码候选的构建和相关判定，不证明与现用 V52 行为等价，也不代表完成板上启动验证。

目前等待确定是否采用该源码作为维护基线。新 BOOT 和候选初始化程序均未部署，板卡未因本轮操作重启；内核、系统库、root 镜像和 eMMC 数据保持现状。

用户随后指定 `Downloads/CDL5_4k基础采集_261010_070309`。逐文件 SHA256 比对确认：它与 5 kHz 包的 `PS_compiled_inputs/app` 共 174 文件完全一致，clean source 的 app 共 179 文件也完全一致；运行配置相同。两个成品程序均为 183880 字节，仅 21 字节不同：GNU build-id 的 19 字节、产品字符串 `cdl_capture_4k_261010`/`cdl_capture_5k_261010` 的一个字符，以及 `.text` 中比较 Profile 9/8 的一字节立即数。反汇编确认对应 `cmp w0, #9` 与 `cmp w0, #8`。因此该包并未提供另一份 V52 源码，Profile 9 是产品规格标识，不代表初始化程序的版本代次；其现成程序也不能直接用于本次 Profile 7 新逻辑。比对证据保存在 `build/adc0-deploy-20261105/4k-5k-source-comparison.json`。

本轮重新解析随包 `candidate_frames/frame_0.bin` 至 `frame_2.bin`：三帧各 1,843,232 字节、每路 57,600 个有限非负 FP32，逐记录 gate/bin/sequence/tail 正确，两个非活动槽为零。头部 format=0x05040607、geometry=0x00f000f0、period=25000、accum=10000、profile=7、firstBin=15、range_mode=0。SHA256 与随包记录一致。

本机证据：`build/inspect-adc0-delivery.py`、`build/adc0-delivery-inspection.json`。供应方文档记录三帧空输入热加载通过及静态签核通过；同时明确新 SD 镜像冷启动、已知频率输入、光学分辨率和长时间运行尚未验证。本轮没有把这些边界提升为已经完成。

## 已部署：共同源码基线与配套 BOOT/root（2026-11-05）

用户已确认采用上述共同源码继续维护。此前“等待确认/尚未部署”是部署前记录，现已完成。维护基线本地提交 `11d923a`，入口为 `cdl5Device/support/ps-service/README.md`，保存 174 个来源文件、原始 SHA256、两处版本识别补丁和独立构建入口。Profile 只表示硬件规格，不能证明软件新旧；配套关系应由交付记录、源码和二进制校验值确定。

验证通过后，仅替换 root 归档中的初始化程序，并用现有 BOOT 的其他启动分区配合新 PL 载荷重封装。新文件 SHA256：

| 文件 | SHA256 |
|---|---|
| BOOT.BIN | `529323c185ceb6126b6ba734107f31e7fe060eab3b767e5563aa141e9484aff6` |
| root-home.tar.gz | `cc6b966abd9fd5b34dc0b981bba08d716fd3935368bd94c36c48b926f296d93e` |
| cdl5_ps_service | `51adac647707ec56e56fc6fd27449fa13f50921e50fa97ab629230119fc2b6cc` |

ARM 严格警告构建、新旧版本/JESD 判断及 17 个行为测试通过；从最终维护目录重编译的文件与部署文件完全一致。部署前临时程序在旧 PL 上 health ready，未启动采集。

最终重启 ID `6591f457-6142-4e4a-9a90-b447057caccf`。实读版本 `0x26110401`、Profile 7、周期 25000、geometry `0x7600f0f0`、frame_words `460808`；enable/busy 为 0。开机日志显示第一次初始化尝试成功，设置 AC 耦合并完成链路就绪，随后初始化程序按现有流程退出、DMA 桥接器接管。cdl5-bridge、laser-bridge、tcm232-bridge 均自动启动，DMA 模块已加载、字符设备存在。

image.ub、boot.scr、自维护 DMA 模块及 Bridge 程序的 SHA256 前后相同；内核仍为 5.4.0-xilinx-v2020.1，未修改系统库。eMMC 13242 个文件清单对照，只有正常启动标记 `.cdl33_emmc_ready` 的时间变化，科学数据文件名/大小/修改时间未变，未进行科学数据内容全量哈希。

### 首次重启异常与恢复

本次生成校验清单时误用了 Windows CRLF，首次重启 BusyBox 将回车作为文件名一部分，root 归档被拒绝加载，基础系统仍启动且可 SSH 访问。归档和 BOOT 本体校验值正确。通过独立临时主机密钥核对恢复通道，改为 LF，板上执行 `sha256sum -c` 并在临时目录试解包后再次重启，正常恢复 root 与原 SSH 身份。永久 known_hosts 未改。

SD 备份目录 `codex_adc0_multires_backup_20261105_214938` 与本机证据目录均保留旧 BOOT、root 归档及旧初始化程序。旧归档原附校验清单已经过期；原件不覆盖，另附经板上验证的 `root-home.correct.sha256`。用读卡器回退时，同时恢复 BOOT.BIN、root-home.tar.gz，并将该正确清单重命名为根目录 `root-home.tar.gz.sha256`。操作见配套 RESTORE.txt；不替换 image.ub/boot.scr，不操作 eMMC。

证据：`build/adc0-deploy-20261105/maintained-build.log`、`maintained-tests.log`、`post-reboot-verification.json`、`recovery-verification.txt`。本轮未发送采集或出光命令；开机验收不代表 Windows 三门宽距离轴、真实采集和物理标定已经完成，上述上位机语义适配仍待后续处理。

## 2026-11-06 Windows 适配（用户定）

主程序的 CDL5 10 kHz 页面明确选择 TenKAdc0 规格。ADC0 的 6/15/30 m 三路分别显示功率谱、径向风和风廓线。绘图标签用门宽与图名，例如 `6m·功率谱`。功率谱使用距离门下标 0～239。径向风速与 CNR 按门起点显示斜距，从 0 m 到 1434/3585/7170 m。各路将自己的距离数组交给四束反演，高度按平均实测高度角投影。零风速三路共用 `cdl5-wind.ini` 的 ADC0（MHz）。4/5 kHz 的逐 ADC 标定和距离口径保留。（2026-11-09 用户定：改为型号常量 80 MHz，所有规格与通道共用，ini 已删除。）

原谱仍是无头小端 double，按 `ADC0_6m`、`ADC0_15m`、`ADC0_30m` 标记，同目录每帧有配套 JSON。JSON 记录对应文件名、网格、有效样本数、采样率、FFT 长度，以及实际帧头的首 bin、触发周期、累积数。配置 PL 版本字段用于追溯上位机规格。径向风分别写各路 `Range`，风廓线分别写各路 `High`。

交付包三份实机帧已离线回放，核对三路尺寸、末门、首 bin、触发周期和累积数。四束高度、共用标定和保存元信息另用可控测试数据验证。现场风速、径向符号和功率归一化仍见待办。

2026-11-06：Windows 发布固定 cdl5Device 的公开桌面提交。板端维护入口位于 `cdl5Device` 本地 `codex/board-ps-local` 分支的 `support/ps-service/README.md`。
