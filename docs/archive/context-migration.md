# 上下文迁移与清理记录

2026-10-17。当前维护入口为仓库根 AGENTS.md；后续不回查旧助手笔记、聊天或工作流。本文记录已完成的迁移和清理边界，不要求保留原始资料库。

## 找到了什么，如何完成迁移

本机曾存在 224,423,969 字节、64,273 行的项目主转录，时间覆盖 2026-08-31 至 10-15；迁移时解析有效，并提取了 2,734 条去重文本消息用于定位上下文。另发现 48 份笔记、辅助工具、文件历史和临时材料。更早服务器历史没有验证，旧导出压缩包没有项目聊天正文；导入器记录也不足以证明完整会话已经恢复进 ChatGPT。

处理分三个阶段：先找到并校验材料；再对照当前代码、提交和后期裁定理解重写；最后按用户“不长期维护或回查 Claude 档案”的要求，补齐独立说明并移除原始资料库。清理前，临时保全的 1,964 个原文件逐一核验 SHA-256 一致；有价值的信息不是靠原档继续存在来维持。

## 现在依靠的材料

| 位置 | 内容 |
|---|---|
| 根 `AGENTS.md` | 自动读取的协作入口、当前停点和阅读路径 |
| [working-agreements.md](working-agreements.md) | 用户约束、代码风格、责任和生命周期纪律 |
| [project-context.md](project-context.md) | 当前架构、设备/任务/线程、坐标、图表和仿真机制 |
| [backlog.md](backlog.md) | 已搁置事项、已定边界、未决问题和完成记录 |
| [3d-rendering-options.md](3d-rendering-options.md) | 最后中断的 3D 选型已知线索和接续问题，无需回读旧调研 |
| [validation.md](validation.md) | 独立工具、验证口径、打包和汇报流程 |
| [context-sources.md](context-sources.md) | 48 个原笔记主题的处理去向，仅作迁移覆盖记录 |
| `.codex/lidar-tools/` | 独立维护的工具及已修正的模板路径 |
| `.codex/lidar-maintenance/2026-10-17/` | 验证日志、清理结果、少量独有图片与三段 HTML 草稿 |

上表用户目录均位于 `C:/Users/lateef_zhou/`。维护资料目录没有旧聊天库、旧记忆库或账户凭据。Word 模板、交付成果和样例仍在 `Downloads/LiDAR_DataACQ/`，厂家文档仍在仓库 docs，开发依赖仍在 `C:/CPPLibrary/`。

新说明明确纠正了：虚拟谱在句柄线程合成；停稳判据不是连续驻留；主线显式连接而精简版自动连接；现码同时使用 concept 和设备族运行时多态；3D 路线尚未决定。源码与旧规则文字尚未完全对齐的 protected 成员也如实列出，没有为迁移擅自更改行为。

## 已完成的清理

- 通过系统包管理卸载 Claude 桌面程序；CoworkVMService 随卸载移除，复查无对应运行服务或进程。
- 通过 VS Code 命令卸载 Claude Code 扩展，并移除两版残留扩展文件。
- 删除用户 `.claude` 目录、配置和备份、桌面快捷方式、Claude 本地目录、临时目录及引用旧源的两个探针构建缓存。
- 清理 VS Code 中 Claude 专属设置、对应状态记录及其数据库备份中的同类键，保留其他编辑器设置。
- 通过 Windows 管理员确认删除仅含 Cowork 服务日志的 `C:/ProgramData/Claude`。
- 删除项目 `.claude`、当前工作树的 `CLAUDE.md`，以及迁移阶段建立的整套原始聊天/笔记/临时档案。已有 Git 历史不重写。

具体路径、逐项结果位于自主管理目录的 `cleanup-results.json`、`editor-cleanup.json` 和 `service-log-cleanup.json`。清理前挑出的 21 个验证记录/素材文件与来源哈希一致，连同新写说明独立保存。

## 残余清理收尾

- VS Code 的 Claude SDK 下载缓存、Claude 同步插件副本、一个扩展安装包缓存及三处扩展日志，共六项，已由用户手动运行 `finish-cleanup.ps1` 删除。
- Edge 的 claude.ai 与 anthropic.skilljar.com 三个独立 IndexedDB 目录，同次手动清理完成。没有修改浏览器 Cookie、历史或共享本地存储数据库，也没有清空浏览器资料目录；不能据此声称这两个站点的全部浏览器痕迹已清空。
- Edge 的 1Password 扩展中含 Claude 图标，那是其他软件的资源，明确保留，不按名字误删。

2026-10-17 16:08（本机时间）复核：`manual-cleanup-results.json` 的九项均为 `removed`，逐项检查路径均不存在；系统查询未发现 Claude 程序包、Claude/Cowork 服务或进程。已列明的独立残余清单全部处理完毕，结果及实时核查分别保存在自主管理目录 `manual-cleanup-results.json`、`manual-cleanup-verification.json`；原 `remaining-cleanup.txt` 已改为完成记录。

执行经过：助手的删除操作三次被自动审批以“blocked by policy”拒绝后停止执行，提供脚本供用户手动运行；用户首次运行被 PowerShell 执行策略拦截，随后使用只对该进程生效的启动参数运行成功。助手没有执行该清理脚本或换通道绕过审批。浏览器其余站点数据若需清空，应使用 Edge 自身的站点数据设置只操作上述两个站点，不删除共享数据库文件。

## 验证边界

迁移阶段已完成 Release 整编 /W4 零警告、67 个单头零诊断、qmllint 命中 3 条基线、8 秒离屏冒烟及 stderr 基线一致；记录已移至自主管理目录。单头工具实际 /W3，不能笼统说所有目标均以 /W4 验证。

业务代码未变。后续纯文档与残余清理检查文档链接、工具路径、保留资产和卸载状态；仿真探针和真实设备联调没有因此变成新的测试结果。原本未在本机找到的 reports 周报成品也不声称已恢复，保留的只是片段与素材。

移除旧目录后额外运行 qmllint 和真程序 8 秒离屏冒烟，两项通过；14 个工具 Python 文件语法有效，运行脚本未发现旧 `.claude` 路径依赖。记录见自主管理目录 `post-cleanup-verification.json`。
