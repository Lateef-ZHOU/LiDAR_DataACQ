# Claude → Codex 上下文接续核查

核查日期：2026-10-17，北京时间。范围是本机项目记录、辅助资料及验证环境；未删除 Claude 数据，未修改业务代码，未向外部服务上传聊天或笔记。

## 查到的聊天记录

主会话原件：`C:/Users/lateef_zhou/.claude/projects/C--Users-lateef-zhou-Documents-LiDAR-DataACQ/546da7e7-28f5-4ca9-b205-301a2e43e0e0.jsonl`。

- 224,423,969 字节，64,273 行，逐行 JSON 解析无错误。
- 时间覆盖 2026-08-31 16:29:36 至 2026-10-15 22:59:05。这个区间表示文件包含的首末时间，不保证更早历史、每次重试分支或云端全部会话都齐全。
- 已提取 2,734 条去重的可读文本消息（用户类 829、助手类 1,905）。这是提取器口径，不是严格的人类发言计数；原件还含工具输出、附件、后台通知、压缩摘要等。
- 另保留 8 月 28 日的一次 SSH 迁移会话。更早记录是否还能从旧服务器恢复，本轮没有验证。

独立归档根：`C:/Users/lateef_zhou/Documents/LiDAR_DataACQ-context/2026-10-17/`。

| 文件或目录 | 用途 |
|---|---|
| `conversation.html` | 离线打开阅读；浏览器 Ctrl+F 查找；每条标注北京时间与原始行号 |
| `conversation.jsonl` | 同一份可读文本，方便按关键词、日期检索 |
| `raw/project/` | 完整原会话、子任务、工作流和 48 份原始笔记 |
| `raw/earlier-migration/` | 8 月 28 日迁移会话原件 |
| `raw/file-history/` | 674 个历史文件快照；它们是旧版本证据，不应覆盖当前代码 |
| `raw/lidar-tools/` | 108 个辅助工具文件的迁移前原件 |
| `raw/temporary-project-work/` | 临时脚本、调研源码缓存、样例、图片、后台任务产物 |
| `raw/temporary-patches/` | 临时补丁与文档生成草稿；仅供历史查证，不重新执行 |
| `raw/handoff-before/` | 迁移前 AGENTS.md、CLAUDE.md 原件 |
| `raw/import-diagnostics/` | 两份本机导入记录，供判断哪些导入实际发生过 |
| `interrupted-3d-survey.txt` | 最后未完成的 3D 选型工作流原始返回值与失败信息 |
| `notes-index.json` | 48 份笔记的文件名、描述和标题索引；描述本身可能过时 |
| `manifest.json`、`stats.json` | 来源、原始 SHA-256、体积与统计 |

归档共 1,964 个原文件，原始合计 2,714,983,421 字节，保存后 401,751,263 字节。一个约 2.35 GB 的后台输出日志采用 gzip 无损压缩，其余原样保存；每个文件都对比了 SHA-256，压缩日志按解压后的字节比对。可读聊天与索引是额外产物，不计入原文件数。

本次完成的是本地记录恢复与维护接续，**没有把聊天重新写入 ChatGPT 侧边栏或内部聊天数据库**。

## 导入为何不能当作完整备份

- 本机 `external_agent_session_imports.json` 记载 2026-09-29 曾导入七条会话，其中两条与本项目有关；记录中的摘要和哈希对应当时文件，并非 10 月 15 日完整记录的导入证据。
- `claude-cowork-import-history.json` 记载 2026-10-17 导入两项 CONFIG，`projects`、`records` 均为空。此记录没有证明聊天已导入。
- 当前可列出的聊天只有本次聊天；Codex 和 ChatGPT 的归档列表返回空。尝试读取旧导入会话 ID 时，工具返回无法判断该聊天是否存在，因此不能断言它已被永久删除。
- Downloads 的 `data-…-batch-0000.zip` 只有 253 字节，仅有 `users.json`；没有聊天正文，无法从这个导出包恢复项目对话。
- 官方说明的导入范围是支持的配置与近期工作，CLI 另有最近 30 天、最多 50 个聊天的限制，不能当作全量历史归档。参见 [OpenAI 导入说明](https://learn.chatgpt.com/docs/import)。本轮没有重跑导入器或改其内部状态。

## 接续上下文与矛盾处理

读取了完整交接文件、原笔记索引、设备与绘图等当前裁定入口、版本与工作方式记录、工具源码和最后中断的对话。长篇历史按主题定位，未把 224 MB 的每条工具输出当作需要重新解释的项目知识。

关键补充是最后停点：10-15 22:52 用户追问 Qt Quick 下 LGPL / 宽松许可第三方 3D 库是否查全。22:59 工作流仅本机模块盘点完成，Qt 3D、第三方库、嵌入方式、事实复核、反向审查五项因认证失效中断。**选型没有结束，没有最终选定 QQuickRhiItem，更没有开始写新的 3D 底座。** 对应原始行 64249、64253、64265、64269、64271。

原笔记存在明确的历史叠层，接续时以最新已确认裁定为准。例如：

- 旧 Linux/SSH 工作方式已被本机 Windows 开发覆盖。
- “虚拟设备出生即起”只适用于 sim-only，主线已改回显式连接。
- 时间窗的“此刻锚”已被“最新数据锚”推翻。
- 早期“双轴按翻滚选支”、角度范围口等已由 10 月 8 日裁定替换。
- 旧笔记“不要 concept”、旧 Task/Result 类名和五设备 UI 描述不能机械套到现行代码。
- 本地历史“直接 master、push 等用户开口”与云端工作分支约定属于不同环境；第一阶段未提交，第二阶段把重写材料保存为本地提交，未推送、未切分支。

原 AGENTS.md 为 43,290 字节。官方说明默认加载总量上限为 32 KiB，本机也没有覆盖此设置；本次会话收到的内容确实在“总体方五份模板”处截断，待办没自动带齐。第一阶段曾缩短入口并搬存正文；用户随后明确要求理解后重写，所以这份搬存正文已由重新组织的技术说明替换，原文仍完整保存在独立档案。参见 [OpenAI 的 AGENTS.md 说明](https://learn.chatgpt.com/docs/agent-configuration/agents-md)。

第二阶段已完成职责、约束、待办和操作四类重写：根 AGENTS 只作入口，[project-context.md](project-context.md) 解释实际数据流与机制，[working-agreements.md](working-agreements.md) 保存用户约束，[backlog.md](backlog.md) 区分停点、搁置、研究与已完成，[validation.md](validation.md) 记录实际操作和验证边界。[context-sources.md](context-sources.md) 列出 48 份原笔记的去向与关键证据，不作为日常上下文整包加载。

重写时对照代码纠正了 worker/句柄合成谱归属、非连续驻留、概念约束与运行时多态、主线与精简版连接差异；把尚未选定的 3D 路线、标定评分和早期 MLE 研究留在待办。另明确两处原摘要没说完整的事实：DAQCollector 的 protected 例外包括帧时刻；单头工具实际为 /W3，只有主目标按 /W4 验证。QuickChartItem 额外 protected 可变成员与旧规则文字尚未对齐，作为差异记录，不在迁移中擅自修复。

## 辅助工具与环境

常用工具现位于 `C:/Users/lateef_zhou/.codex/lidar-tools/`，原始 108 个文件复制后先逐一校验，再对工作副本修正两处路径：

1. 五份总体文档模板实际在 `Downloads/LiDAR_DataACQ/模板1007/`，脚本原来指向已不存在的 `Downloads/模板1007/`。
2. 测试大纲生成器改读工具目录自带的 `测试大纲_由doc转.docx`，不再依赖 `%TEMP%/claude_patch/测试大纲.docx`。

所有 14 个 Python 脚本通过语法检查。普通 Python 3.14 缺少 python-docx / python-pptx，已验证 Codex 自带 Python 两库可导入；当前路径为 `C:/Users/lateef_zhou/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe`。以后运行文档生成时用该环境，若 runtime 更新则重新查询依赖工具。本轮没有重生成或覆盖交付文档。

CMake 不在当前终端 PATH，但安装完好，实际入口：
`C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe`。

旧 `%TEMP%/lidar_sp_build` 和 `lidar_rp_build` 的 CMake 缓存仍引用旧源目录；以后探针要从新工具目录重新配置，例如使用 `lidar_codex_sp_build` 和 `lidar_codex_rp_build`。本轮没有重新构建、运行六个仿真探针，历史探针结果仅作为基准记录。

验证四件套已通过：Release 清理后整编成功且零编译警告；67 个单头 TU 零错误、零警告；qmllint 仅基线认可的 3 条 missing-property；真程序离屏存活 8 秒，stderr 与基线 SHA-256 完全一致。结果见归档 `verification.json`，日志同目录保存。

## 后续保存方式

- 新聊天从根 AGENTS.md 开始，按任务读取新的技术说明、约束、待办或操作材料；无需先读旧笔记。决定变化同步文件，长历史只用于查证。
- 把本地归档另备份到一个独立磁盘或自己的备份位置；当前归档仍在同一块盘上，校验成功不等于已具备异地备份。
- 清理 Claude 时保留项目目录、`Documents/LiDAR_DataACQ-context/`、`.codex/lidar-tools/`、`Downloads/LiDAR_DataACQ/` 和 `C:/CPPLibrary/`。本轮未保存账户令牌、Cookie 或整套应用缓存，也未操作这些凭据。
- 项目周报独立仓库 `Documents/LiDAR_DataACQ-reports` 与旧周报成品在当前本机位置未找到；临时 HTML 草稿已保存在归档中。以后需编辑旧周报时先从既有公开仓库核实和恢复，本轮没有重新发布。
- 现有 `CLAUDE.md` 原件已独立归档，不再作为维护入口；用户清理时可以移除这份旧交接材料，后续只维护新入口及主题说明。

本轮仓库变更仅为原本未跟踪的 AGENTS.md 与新增 `docs/maintenance/`，以本地文档提交保存。业务代码未改，未切换分支、未推送远端、未清理 Claude 原件。

重写验收：7 份维护文件链接有效，根入口 4,203 字节；48 份原笔记均有去向；1,964 个原档重新逐一核验 SHA-256 一致；操作说明的 5 段 PowerShell 语法解析通过。结果另存独立档案 `rewrite-verification.json`。这些检查验证交接材料和保全完整性，不冒充新的业务测试。
