# 证据索引与迁移取舍

本页是已完成迁移的覆盖记录，不是旧聊天检索入口。新上下文于 2026-10-17 按职责、约束和任务状态重写；现行事实用代码交叉核对，历史建议保留其未决定身份。后续工作不依赖原笔记或聊天库。

## 证据如何分层

1. **当前用户指示和可定位的用户裁定**决定需要保持的语义。较旧助手摘要可能误记或遗漏，不独立构成新授权。
2. **当前代码与提交**说明程序实际如何工作；与裁定不一致时列差异，不能假装二者一致。
3. **旧研究与探针结果**有版本、场景和日期边界，不能替代新运行或新选型。
4. **原始聊天、临时材料**已在迁移时用于辨别用户发言、工具通知和助手建议，必要信息完成提炼，不长期作为维护依赖。

下表的旧文件名仅标识来源主题，不要求这些文件继续存在。迁移核验记录放在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`；新会话直接读新的主题说明。未决研究已收录在 [3D 选型接续说明](3d-rendering-options.md) 与待办中。

## 2026-10-26 公共模块入口

现行目录与依赖图见 [modules/README.md](../../modules/README.md)：Device/Base 的 DeviceBase、RunBase、RxTime 位于 DeviceCore；DeviceCoro 与 GMB/DAQ 族头位于 TaskCore；Algorithm、UI 控件/页面、图表分别位于各自模块。下表未带完整路径的类型名仍可按原 include 路径识别，不表示旧物理目录仍存在。Qt QML 注册已从算法与 DeviceBase 移到消费侧；三个任务官邸和型号业务留在应用。

## 关键判断的可复核入口

| 判断 | 依据与检查位置 |
|---|---|
| 真正停在补充 3D 选型，未选路线 | 迁移时已核对最后用户发言与失败工作流；结果完整写入 backlog 和 3D 选型说明，无需重新读工作流 |
| 当前两分支与最后修改 | 核查时 master `8fe18e7`、sim-only `78131b8`；本地 origin 引用相同，未联网 fetch |
| 运行槽位、超时换收集器、旧结果无效 | `include/Device/Base/DeviceBase.h`、`RunBase.h` |
| 锁与等待取消、单一完成 | `DeviceCoro.h`、`RunBase.h`；等待单元及账本直接持有标准智能指针，SoleOwner 封装已于 2026-10-26 删除 |
| 角度模型与协议边界 | `Algorithm/Geometry/GimbalModel.h`、`GMBDevice.h`、`McztVocab.h`、`SqafConfig.h` |
| 非连续驻留已接受 | `GMBCollector.h` 明示注释、`project_gimbal_settle_and_limitcycle.md` |
| 虚拟谱在句柄采样，worker 做处理 | `SimCardHandle.h`、`SimCardDevice.h`、`SimCardWorker.h` 三处闭环核对 |
| 场景史、到点回看、最终统一饱和 | 同上；旧单快照/曝光留空说明被后续实现取代 |
| 主线显式连接，精简版自动连接 | 两分支 Sim 设备、DeviceHub 与晚间版本记录；不能只读同一天较早笔记 |
| 时间窗与动画 | `UI/Chart/Base/QuickChartItem.h`；此刻锚、数据范围窗、惯性等旧尝试不进入新契约 |
| protected 例外不完整 | 迁移时核对 QuickChartItem 两轴与 DAQCollector 的缓冲/帧时刻；2026-10-18 解析前移已删除族基缓冲例外，仅保留帧时刻，现行规则见 working-agreements |
| 实际编译与验证边界 | CMakeLists 的 /W4；工具 hc/gen.py 的 /W3；自主管理资料目录 verification.json |
| 未落地的标定选点评分 | `SiteCalibration.h` 与几何笔记 10-02 晚段落；现码没有 H 评分函数 |

## 48 份旧笔记的去向

这是主题覆盖清单，说明每份材料的现行信息如何处置。长篇反复修订已按相关主题和后期裁定核对；原始笔记不作为长期存档要求。表中的“历史/归档”表示未纳入现行规则，不是让未来会话去找原文件。

| 原笔记 | 新说明的落点或明确处置 |
|---|---|
| `MEMORY.md` | 旧检索入口；由根 AGENTS 阅读表和本页替代，不当事实权威 |
| `feedback_abstraction_philosophy.md` | 协作约束“抽象与对象”；删去已过时的不用 concept 绝对规则 |
| `feedback_config_manor_pattern.md` | 协作约束的配置归属、技术说明的设备职责；不保留旧 AppConfig/中间包装结构 |
| `feedback_configuration_not_pointing.md` | 技术说明“先区分位形和朝向” |
| `feedback_device_feed_statemachine.md` | 技术说明“各层边界”；按现码的原子 State/Collector 写，不恢复旧状态机 |
| `feedback_device_owned_settings.md` | 协作约束“设备、设置与界面”及任务锁/快照边界 |
| `feedback_leftover_sweep.md` | 改动后检查残余调用、旧注释和已失去调用者的接口；纳入维护约束，不另开全仓重构 |
| `feedback_no_courtesy_deref.md` | 共享份额原物传递，区分真正使用与仅转交 |
| `feedback_no_timer_patches.md` | 有业务含义的定时器与掩盖错误的延时补丁分开 |
| `feedback_no_ui_gating.md` | 写口负责权限/状态校验，QML 不建第二套业务状态机 |
| `feedback_nvi_protected_discipline.md` | 封装规则、明确例外及本轮发现的未对齐处 |
| `feedback_pick_dont_type.md` | 对现有设备/资源采用选择入口 |
| `feedback_pmf_over_lambda_connect.md` | QObject 自身连接优先 PMF，跨对象装配保留有上下文 lambda |
| `feedback_protocol_activation_layering.md` | 长篇演化证据；现行分层写入技术说明，激活、重试、协议、寿命按当前代码核对，不整篇搬入 |
| `feedback_record_parked_topics.md` | backlog 为唯一搁置事项清单，新增时记日期、意图、现状、待定点 |
| `feedback_replace_not_patch_mechanism.md` | 不以补丁层掩盖机制问题；用户裁定仍须明确 |
| `feedback_reply_in_chinese.md` | 根入口与协作约束的中文沟通/提交要求 |
| `feedback_report_items_plain.md` | 维护操作的汇报短句、面向用户变化要求 |
| `feedback_report_style_html.md` | HTML 单文件、真实截图、独立 reports 仓库；优先于早期 PPT 笔记 |
| `feedback_special_member_two_state.md` | 对象身份与特殊成员两类纪律 |
| `feedback_task_deletion_run_vocabulary.md` | 技术说明用现有 AcqTask/Collector/运行槽位术语；旧类型删除史留归档 |
| `feedback_trust_peripheral_devices.md` | 正常设备模型不等于撤掉报文验证与断线处理 |
| `project_algorithm_geometry_base.md` | 技术说明坐标、反演；backlog 标定页与未实现的选点评分 |
| `project_chart_module.md` | 技术说明显示层；当前坐标和范围由源码定，旧 QWidget/QCP 结构不带入 |
| `project_dependency_licenses.md` | backlog 选型/交付时的版本核实事项；不照抄绝对法律结论 |
| `project_device_stack_state.md` | 技术说明设备、任务、取消与生命周期 |
| `project_digital_twin_sim.md` | 技术说明仿真；覆盖末期真实累积、显式连接和 prepare 校验，不止早期方案 |
| `project_gimbal_inverse_kinematics.md` | 整圈关节、典范反解、忽略翻滚；旧按翻滚选支已废弃 |
| `project_gimbal_settle_and_limitcycle.md` | 非连续驻留的接受边界；避免误改到位行为 |
| `project_libserialport_migration.md` | 现有 libserialport 句柄及验证依赖；不复活 QtSerialPort 实现 |
| `project_lidarq_daq.md` | 国耀帧/worker 边界与换算占位；型号细节回到 LidarQRunSide/Worker |
| `project_mainline_seal.md` | backlog 的已完成表；封存标签是历史锚，不是当前待办起点 |
| `project_mczt46_gimbal.md` | 本机角 ↔ 码、原始网卡依赖；扇扫顺序列为硬件待测 |
| `project_mle_fitting.md` | backlog 早期研究；不把统计假设或旧建议直接实施 |
| `project_multi_device_ui_rework.md` | 当前七设备/单任务、装配根和族接口；多任务仍未完成 |
| `project_param_store_modularization.md` | 配置常量按域归属；持久化仍是待办，不混同“已模块化” |
| `project_platform_docs_fill.md` | 维护操作的五模板职责与输出位置，区分自拟测试判据与总体指标 |
| `project_qml_migration.md` | 同模块导入、输入回读、Bound/required、主题与对象借用；旧 QWidget 处理仅存证 |
| `project_run_data_transfer.md` | backlog SFTP；已删的是界面，不能声称已有上传业务 |
| `project_semester_report_ppt.md` | 历史汇报内容与旧产物线索；格式由后续 HTML 裁定取代 |
| `project_systemd_daemon_session.md` | 旧远程环境记录，仅归档；不是本机开发/产品后台运行方案 |
| `project_versioning.md` | 维护操作；采用当日晚补的 1.1.x-sim 规则，不用较早 fork 重编号规则 |
| `project_vtk_replacement.md` | backlog 当前停点；历史建议不等于完成选型，五项中断另据聊天补齐 |
| `project_warning_policy.md` | 四件套与 CMake 警告豁免边界，明确单头 /W3 的事实 |
| `project_windbarb_plot.md` | 高度网格/时间窗/色带在技术说明，垂直速度图在 backlog |
| `reference_frame_terminology.md` | 坐标、位形、朝向和型号码的分层用语 |
| `user_object_value_semantics.md` | 值、身份、可赋值与所有权分开；COW 容器不额外套指针 |
| `user_remote_workflow.md` | 根入口的本机与云端工作方式分开；旧 SSH 路径只归档 |

## 本轮主动纠正的理解

- 不是把所有虚拟设备设为自动连接：两个分支有明确差异，风场节拍则始终运行。
- 不是连续驻留判据：中途出圈不重置起点是当前接受的行为。
- 不是 worker 合成谱：合成移到了句柄线程，worker 处理成品帧。
- 不是纯静态模板架构：当前 concept、设备族多态、运行时收集器类型检查各有实际用途。
- 不是所有保护成员例外都已写清：保持裁定与代码差异可见，不替用户补授权。
- 不是恢复原聊天侧边栏：完成的是本地原档保存、可读提取和独立维护上下文。

## 清理时的保留边界

本项目继续维护所需的信息已不依赖 Claude 程序、旧笔记或聊天备份。长期保留：

- 项目仓库（含新的 AGENTS 和 maintenance 材料、厂家文档、脚本）。
- `.codex/lidar-maintenance/2026-10-17/` 的少量验证记录和独有图片/HTML 草稿，不含旧聊天库。
- `.codex/lidar-tools/` 验证/文档工具工作副本；新的工具说明指向本仓库维护操作。
- `Downloads/LiDAR_DataACQ/` 模板、交付文档、样例；它们是项目成果，不是助手缓存。
- `C:/CPPLibrary/` 和开发工具链；它们不是 Claude 残余。

账户令牌、Cookie、旧聊天库和临时补丁不属于需要保留的项目资产。更早服务器历史、未在本机找到的 reports 成品不在“已完整恢复”承诺内，详细边界与本次清理结果见 [迁移核查](context-migration.md)。
