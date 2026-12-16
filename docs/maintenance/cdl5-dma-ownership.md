# CDL5：采集初始化与 DMA 所有权（2026-12-16）

## 板上事实

- 只读检查：本次开机的 PS 日志报告 Profile 7，V5 帧 1,843,232 字节。S11 日志先记录 `adc_coupling_applied mode=ac`，再记录 `health_ready`；当前 supervisor 已为 `stopped`。持久配置 `boot_auto_run_enabled=0`，当时未发现进程持有 CDL5 的两个设备文件。此结果不证明任何未来重配期间都无争用，本次也没有操作寄存器或发采集命令。
- S11 的旧 PS 实现用 `/dev/mem` 访问 PL 寄存器，并用 `/dev/cdl5_dma_proxy` 获取 DMA；现行 `Cdl5DmaHandle` 用 `/dev/cdl5_dma_proxy` 和 `/dev/cdl5_ctrl`。DMA 的第二次 open 会返回 `EBUSY`，即使一方只读。S12 目前先退出旧 PS，再启动 Web；现行仍有先初始化、再交出 DMA 的启动依赖。
- 已审计的历史 PS 源码（cdl5Device 的 `codex/board-ps-local`）在应用配置前停止并排空，校验 PL/通道/停止条件，写入周期、累积、功率移位、起始 bin、距离模式、通道映射六个待应用量，触发 APPLY；随后等待配置 epoch 变化并检查通道映射及状态。S11 的服务健康检查还包含链路和 ADC 耦合。由此确认采集部分的核心是写寄存器与检查，不是简单的一次写入；不要把该历史实现的默认通道映射当成当前四槽 P7 的已证实值。
- `/run/root-image-ready` 是加载器确认归档校验并解包成功的标志，不是 DMA 或 ADC 就绪。S11 自己的 `health_ready`、启动灯/状态、挂载和配置迁移另有用途，应留在系统服务。独立 watchdog 的保活不交给设备连接。可选开机采集不迁入 Web 的 DMAHandle。

## 连接和下单契约（用户定）

1. 由 `Cdl5DmaHandle` 先独占 DMA 和控制句柄；有必要且已有驱动接口的初始化在 `connOpen` 获取句柄之后、公开连接之前执行，不放在已经发出的 Acquired 信号回调中。不回退到 `/dev/mem`，不改冻结的 HandleCore 或 DeviceCore。
2. 连接阶段允许做安全前置检查；下发 SET 后不补一次立即 QUERY。不能把 ioctl 失败当作成功；ioctl 成功表示命令调用成功，不是用户态已独立验证实际寄存器或帧。
3. 每次新采集共用一次启动前 QUERY；验证设备安全状态、Profile、槽位和帧尺寸。可修正的配置差异通过现有 ioctl 条件 SET，成功后按用户定继续，不追加读回；已知链路未就绪或命令出错时不得盲目 arm DMA。Device 的看门狗处理运行期故障，而不是给第二个进程写寄存器开例外。
4. 在板端已发布固定值 `cdl5Device@15e80c2`，手动采集和三类任务都会走同一 `Cdl5DmaHandle::startCapture`；已有 QUERY → 条件 SET（当前明确修正起始 bin 和时长换算的累积数）→ DMA START → TRIGGER，SET 后没有再次 QUERY。连接阶段已能尝试 AC；失败可记录后仍返回已开句柄，所以下单必须独立验证 ADC/JESD。ADC/JESD 未就绪时当前直接拒绝下单，不会在 START 自动重发 AC。尚未证明现有代理暴露了完整 JESD 初始化/重训入口；不能把可查询 JESD 就绪当成可主动初始化。
5. 移除 S11 的采集职责前，确认内核/设备树能提供节点，证明目标 Profile 的无 S11 冷态能够用现有代理建立采集所需状态，验证首次手动/任务采集、忙/不就绪、命令失败、释放重连和回退。未授权不切换启动和不部署；本轮不重启板卡。

证据入口：主仓 `board/workbench/boot/lidar-board-web.init`、`board/workbench/Cdl5RawDevice.h`；采集官邸固定提交的 `include/DmaConnection.h`、`include/AcquisitionHandle.h`；历史 PS 的 `support/ps-service/app/hardware_access.c`、`service_main.c` 和 `startup_acquisition.c`。

## 2026-12-16 板端软件重启验证（用户定）

在同一块板卡更新 SD 应用归档：移除 `/root/apps/cdl` 及旧 S11 采集服务入口，由独立的 `S09board-storage` 保留既有 eMMC 挂载和存储标记校验，S02 启动状态/SSH 机制和 S10 看门狗保留。S12 Web 不再调用旧 S11；未更换 Web 原生采集程序、FPGA、BOOT.BIN 或 image.ub。SD 新归档 SHA-256：`16b56c3de5ee209db5779a0e5d6eda4836430ee6f6f6e8815d1025a952b9c547`；上一组归档及校验文件仍保留。

正常软件重启后核对新启动 ID，旧 cdl 与 S11 入口未恢复，Web 200、看门狗运行、数据分区挂载及两代理节点就绪。只连接 CDL5 并发一次 Web 手动 START。收到新会话首个四槽 CDSP v1 帧（921,664 字节、序号 0、积分 1 秒）即发 STOP，随后断开并检查两个代理的文件描述符都释放。未连接激光、转台或温控，未启动任务或保存原始数据。手动入口收到首帧即停，这不证明 FPGA 严格只触发一次。

结论限于本板、该 Profile 和当前版本的**正常软件重启**。未进行断电上电或长时间采集；不从这次成功推断其他 Profile、内核或真正断电冷态也无需额外初始化。
