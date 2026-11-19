## 2026-11-19：GMB 收包解码统一只读 span（用户定）

FamilyCore 的 GMBDevice 不再把 Handle 输入包装为 QByteArray，型号解码、铭辰上行帧、亚安 Pelco 成帧校验及仿真 POD 解码均接收 std::span<const unsigned char>。Pelco 帧缓存同步改为无符号字节数组；排队到主线程的内容仍只有位形和时刻，不保存 span。DAQ 输入类型及 HandleCore、DeviceCore 未改。

本轮实际验证：FamilyCore build-family Release CTest 16/16；主程序原 build Release CTest 8/8，8 秒离屏冒烟与基线一致；simonly build-required-speeds Release 零警告、CTest 11/11、all_qmllint 返回 0。仿真页面测试曾暴露原始字节容器被覆盖导致比较失败，测试改为比较解码后的命令字段后通过；生产解码链未因此修改。仅本地提交，不推送，不更新远端固定版本。

## 2026-11-18 冻结配置持锁发布及预检最终提示（用户定）

| 库 | 复审候选 | 再次冻结及本机信任 | Windows 专项 | Windows 完整 | ArchHFNL Linux 完整 |
|---|---|---|---|---|---|
| DeviceCore | `536cc9b1c08808787c6c6ab61f15cf7f20c88025` | `7a58e6af2814047b726edca5f32a7407641ba6a3` | 5/5 | 92/92 | 92/92 |
| HandleCore | `a868ecffccc80a051a60f866c146b1b2720a1a1a` | `d062b674bb459357c350a583d0e62a74e133fd28` | 5/5 | 92/92 | 92/92 |

Git 在每次升级独有的配置副本中写入，由持安装锁的进程完成最后一次位置核对和实际配置的原子替换。恢复使用同一把锁，依据配置中实际生效的提交核对启动器，清理本事务的私有目录及配置锁。预检的成功提示和位置凭据均属于外层最终复核。交接到新版时检查器仍从旧信任对象加载，先前版本的提前成功提示由外层过滤，旧规则阶段的诊断继续显示。

Windows 和 Linux 临时仓库均覆盖配置写入者在安装进程退出后继续运行、实际配置发布前后分别中断、保留外部配置锁、其他配置内容与文件模式位保留。对新旧检查器分别核对输出，位置在最终复核前变动时，预检和升级均拒绝。旧检查器参与的成功预检只输出一次最终成功，下一行即为凭据；显式升级输出自己的安装结果。

ArchHFNL 另用管道让原生 `/usr/bin/git` 在已取得私有 `config.lock` 时暂停。强制终止安装进程并执行恢复，确认同一 Git 进程仍活着后才放行。进程退出后复查实际配置字节、启动器与事务残留，两库均通过，随后重试升级成功。两库的 `build-freeze-locked-publish/` 中保存回归日志、该原生验证脚本与日志、`review.json` 和 `installation.json`。

复审的启动器为 `a53c42ee64e2b4abb6c7372127bc18c12e0d8967`，检查器为 `4ae8995bb1dccd3bffbbcce5077e521888bc3312`。两库在原冻结检查通过后，使用从准确冻结提交提取的已复审入口完成实际安装。安装后的 Git 配置与 Git 单独更新该键的结果逐字节一致，分支、工作树位置和既有钩子均已核对。验证范围为冻结工具，产品构建、硬件冒烟及 GitHub 托管 CI 未执行。第 3、4 项和其他暂缓项沿用原记录。

## 2026-11-18 本机信任的显式安装与中断恢复（用户定）

| 库 | 复审候选 | 再次冻结及本机信任 | Windows 专项 | Windows 完整 | 原生 Linux 完整 |
|---|---|---|---|---|---|
| DeviceCore | `730a5c4ca90d291b0264a4a7c58296ea44a0b588` | `a5b4d75a1a000de8f45b931d1dc211872fc740cc` | 5/5 | 89/89 | 89/89 |
| HandleCore | `bb8993bd8db65b9f3f9a36f59450dfb7381a441a` | `0ba6f58fd4787c570ebe340d9781e996132dfb4b` | 5/5 | 89/89 | 89/89 |

两库均用原可信入口回放至再次冻结提交，并从独立复审过的 Git 对象提取升级入口。只读预检从本地唯一的 `freeze.trustedRef` 起步。显式升级再次核对旧信任、目标、启动器、检查器、所有本地分支与工作树位置。复审的启动器为 `d6c5a281b326bf3f4e4cac8c9a392aee04212019`，检查器为 `b5ce25a0e33851f798b57df79a571bb2e20f9f2e`。实际安装后，两库公共启动器与信任配置均对应表内冻结提交，原钩子、分支和工作树位置经比对一致。

临时仓库验证了游离 HEAD 移到合规后继时旧凭据失效。真实 Git 配置锁使第二步写入失败时，旧启动器恢复，外部锁仍在。另在配置写入前后分别强制结束安装进程，随后执行恢复，验证旧、新两种成对状态及重复恢复。额外时序检查覆盖内部预检刚结束、启动器刚替换时的位置变化，并直接核对检查器的本机预检入口。回归含 CI 独立信任入口，在 Windows 及 ArchHFNL 原生 Linux 执行。

证据保存在两库各自的 `build-freeze-trust-install/`，包括两个平台的日志、额外时序验证、准确复审对象和本机安装记录。本轮验证冻结治理工具。产品构建、设备冒烟和 GitHub 托管 CI 均未执行。维护时仍须避免其他进程同时修改引用或配置。第 3、4 项及既有暂缓项沿用原记录。

## 2026-11-18：信任升级按新旧策略分段检查，纳入游离工作树（用户定）

旧策略回放本机信任至再次冻结提交。维护者独立复审候选并记录检查器 Git blob ID；与目标提交核对通过后，新策略从该点起检查所有本地分支及各已登记工作树的游离 HEAD。预检列出每个游离工作树的路径、完整提交号和结论。两步通过后才显式安装。使用方式及上一版单阶段入口的迁移步骤见两个库的 AGENTS.md。

| 库 | 候选提交 | 再次冻结及本机信任提交 | Windows 专项 / 完整 | ArchHFNL Linux 完整 |
|---|---|---|---|---|
| DeviceCore | `f6363201d8da6069a7ebb114e1086bc8ece1d158` | `332bbcea72203bdf2d1b877912e26ac16e6d1b2b` | 3/3、84/84 | 84/84 |
| HandleCore | `456fe799ee7826e9086dc7b202e6b84e5b7914a0` | `0fc2dac449df41672977f6f42d6e1cc6064c9c0c` | 3/3、84/84 | 84/84 |

复审通过的两库检查器对象均为 `e7f9c4df21e0f91e913f4b6b9e56b3d786fb28c5`。测试使用含中文和空格的路径，覆盖主工作树、锁定的关联工作树、落后、分叉、相容的游离 HEAD，以及同一旧策略下可接受的文档在新规则下需要复审的情况。后者同时验证了冻结前仍按旧规则、冻结后分支及游离 HEAD 都按新规则执行。复审对象缺失或错配时，整体预检失败。断言逐次比对分支、工作树登记和本机信任值。

本机两个旧入口均为上一版。两个库分别在准确的再次冻结提交上由旧入口先验完整周期，再核对已复审的检查器对象，由新策略实查本地分支及工作树。安装前后核对分支、工作树及既有钩子，随后运行本机可信冻结检查及双阶段预检，均通过。两个实际仓库均为一个附着 master 的工作树；游离情形在临时仓库验证。

两库的 reviewed-*.log、review.json 及 installation.json 位于各自 build-freeze-policy-handoff 目录。原冻结基线至新冻结点仅涉及治理脚本、测试、说明及冻结记录。第 3、4 项和其他既有暂缓项继续保留。本轮验证范围为冻结治理工具，未执行产品构建、产品冒烟或托管 CI。

## 2026-11-18：未跟踪文件授权与本地信任升级预检（用户定）

两个库对未跟踪的受保护文件只读取 HEAD 已提交的授权范围，索引与工作区都须保留同一解冻记录。冻结记录出现在任一处即收回授权。升级本机信任前，从旧信任验证拟升级提交已经冻结，随后检查所有本地分支。预检分别列出应先快进和需复审的分支，保留分支名、提交和本机信任值。

- DeviceCore 候选 `b0cd64910f5076f188fa99a6737a1e98678a29cd`，再次冻结与本机信任 `a865498a7eb2ca5a6a3182571a4ce7472bd26d49`。Windows 专项 5/5，完整回归 81/81（199.056 秒）；ArchHFNL Linux 完整回归 81/81（70.048 秒）。
- HandleCore 候选 `99fdecb161f5a8b393f4d726f12ad6621e83e771`，再次冻结与本机信任 `3eedffe032f844527beed7d1afe83226115abbb7`。Windows 专项 5/5，完整回归 81/81（199.040 秒）；ArchHFNL Linux 完整回归 81/81（69.911 秒）。

专项覆盖真实钩子的解冻提交、提交范围内的新文件、索引或工作区单独准备冻结、测试源码例外，多条落后与分叉分支同时报告，人工快进后重新预检、兼容后继和仅第二父可达的分支。检查了预检前后所有引用和本机信任值。实际两个库各只有 master，通过预检后才显式升级本机信任。旧可信入口核对完整冻结周期；已复审的新检查器从旧信任再次回放全过程，安装后的可信入口也已核对。两道钩子及分支引用在安装期间逐一比对一致。

证据在各库 build-freeze-preflight 下的 windows-targeted.log、windows-final.log、linux-final.log、review.json 和 install.json。原基线到再次冻结的差异仅涉及冻结设施、文档与治理测试，两库三个 Python 文件的 Git 对象一致。本轮未重跑 C++ 产品构建、产品冒烟或托管 CI。其他治理暂缓项见待办。

## 2026-11-18：原始对象读取与冻结记录格式检查（用户定）

可信启动器、检查器全部 Git 调用及 CI 首次提取启动器的入口统一显式使用 --no-replace-objects，策略、冻结记录、差异和提交父链均按原始对象读取。人工提取安装也使用同一选项，避免先加载替代启动器。现有替换引用、Git 配置和调用者环境不由检查器改写；本机独立信任提交仍只在复审后显式升级。

.freeze.json 在解析结果相同时不再自动排除出 changed 集合，纯格式变更与其他受保护路径一样验 scope。冻结时拒绝；解冻期间只有 scope 明确包含 .freeze.json 才可作为候选修改；再次冻结后授权失效。真正的状态转换继续走单文件、准确候选父提交和完整复审证据检查，不增加状态或旁路。

新增 8 项针对性回归：替换检查器 blob、替换信任提交、替换违规历史对象、替换 CI 启动器与检查器时均不能放行违规修改；检查前后替换引用保持。格式修改覆盖工作区、索引（含工作区回退而索引仍变）、已提交历史、普通提交及 --no-verify、解冻未授权拒绝、明确授权通过和再次冻结后失效。CI 用工作流中的实际 Python 提取正文验证，不复制一份自写引导逻辑。既有引用整理、真实删除拒绝和关联工作树用例保留。

验证：Windows/Python 3.14.7、Git 2.56.0.windows.4 两库各 76/76（DeviceCore 159.131 秒，HandleCore 159.016 秒）；ArchHFNL 原生 Linux/Python 3.14.10、Git 2.56.0 两库各 76/76（51.599/51.699 秒）。Windows 新增针对性验证 8/8。日志位于两库 build-freeze-objects/windows-final.log、linux-final.log；针对性日志在 HandleCore/build-freeze-objects/targeted.log。

复审核对：两库三个 Python 文件逐字一致，启动器和检查器所有 Git 调用均带禁用替换选项；CI 仅变更提取命令的一项参数。生产源码、原构建/依赖与 CI 构建步骤、C++ 测试、许可证、行尾配置及暂缓项保持；git diff --check 通过。保留旧可信入口核对本轮解冻、候选及冻结记录，新策略回放后再显式更新本机安装。仅验证冻结治理，未重跑产品构建/冒烟或托管 CI；Linux 系统依赖、GitHub 强制保护和仓库变量保持，不推送。

再次冻结：DeviceCore 候选 `3f1c4dc5d277ff683f9c7b23f2cfa17d0268f637`，冻结/本机信任提交 `7c62a0678c4bf6951d3e0830aea838cebe01945d`；HandleCore 候选 `b9f18cc6997f277e8fb1dab56072c049cfe68d4f`，冻结/本机信任提交 `17873c2c5fb5f62691ad6ae5b02bc0df4a8818a0`。旧可信入口保留核对本轮三个提交阶段；新策略从旧信任完整回放通过后，以禁用替换的 Git 提取新公共目录启动器并显式更新本地信任值。现有两道钩子原样保留，两个实际仓库的替换引用与操作前完全一致。

安装验证在 Windows 与 ArchHFNL 分别从上述实际提交克隆到临时目录，复制实际安装的钩子、从原始提交对象提取启动器；仅在临时副本添加替换引用。两库均通过：替换启动器/检查器对象后，未授权格式变更与生产修改仍被拒绝（含 --no-verify），工作流实际提取正文正确拒绝违规树、接受干净树，正常提交和关联工作树检查通过，既有替换引用与信任值未被检查器改动。日志：两库 build-freeze-objects/windows-install-validation.log、linux-install-validation.log。Linux 通过本地 Git bundle 交付，无 GitHub 推送或服务端作业；本轮没有产品构建或冒烟结果。

## 2026-11-18：引用存储整理与关联工作树（用户定）

reference-transaction 区分真实删除与 files 后端打包后的零散副本清理：只有旧值、锁定零散引用与已发布 packed-refs 同名同值，且 packed-refs.lock 不存在时，才按逻辑引用不变继续校验历史。真实分支删除仍拒绝，混合事务中任一删除失败会整体中止；不放松信任提交及状态转换提交保护。不确定的存储后端或并发持锁保守拒绝，不清锁、不改配置。

该区分依据 [Git 2.56.0 files 后端](https://github.com/git/git/blob/v2.56.0/refs/files-backend.c) 的锁时序：引用整理先释放 packed 锁再清零散副本，真实删除在 prepared 阶段仍持 packed 锁。不是 Git 钩子提供了显式的整理标志；升级 Git 后须重跑整理允许/删除拒绝的成对验证。

本机两个钩子每次用 git rev-parse --path-format=absolute --git-common-dir 定位唯一可信启动器，启动器仍检查调用工作树的 root、索引及工作区；不切换到公共目录，不向关联工作树另装副本。回归使用与实际安装相同的路径解析，覆盖含空格路径、两工作树索引隔离、关联工作树完整解冻/候选/再次冻结、提交改写保护，以及公共启动器缺失时拒绝提交。

验证：Windows/Python 3.14.7、Git 2.56.0.windows.4 两库各 68/68（DeviceCore 145.272 秒，HandleCore 145.248 秒）；ArchHFNL 原生 Linux/Python 3.14.10、Git 2.56.0 两库各 68/68（46.329/46.517 秒）。实际执行 pack-refs、gc，并检查 gc 的诊断而非只看退出码；真实删除覆盖仅零散、仅打包及两份并存，分别验证 branch -D、update-ref -d 有/无旧值以及混合事务。Windows 批量引用事务输入使用原始 LF 字节，避免文本管道改成 CRLF。证据在两库 build-freeze-worktrees/windows-final.log、linux-final.log。

复审核对：两库三个 Python 文件逐字一致；改动只在已授权治理/说明路径，生产源码、原构建/依赖、C++ 测试、CI 工作流、许可证和行尾配置无差异，git diff --check 通过。保留旧可信检查器审核本轮提交，新策略回放全过程后再显式更新本机可信安装；不自动晋升信任。仅验证冻结治理，未重新构建产品或运行产品冒烟，Linux 系统依赖、原暂缓项、GitHub 强制保护和仓库变量保持，不推送。

再次冻结：DeviceCore 候选 `5e4590e39914316fd34369499bffbbae2cb226cc`，冻结/本机信任提交 `fac9954750196087642a9eec092b5ae77a132ad4`；HandleCore 候选 `f02d9899094894e32913ca60883948a2890eac20`，冻结/本机信任提交 `09a71bdccf744ae8bfa209199735f856edebf736`。旧可信入口保留至冻结记录提交完成，新策略从旧信任完整回放通过后，才显式更新公共目录内副本、两道钩子与本地 freeze.trustedRef。正常检查及提交模式均通过，两库工作区干净；没有修改生产代码或默认远端依赖固定值。

安装后在 Windows 与 ArchHFNL 各自从上述真实提交克隆到临时目录，复制实际安装的钩子正文并从信任提交提取启动器。两库均通过：pack-refs/gc 正常且引用不丢；真实删除、信任提交 amend 被拒绝；含空格的关联工作树使用同一启动器，受保护修改被拒绝，skip-worktree 标记只影响对应工作树，两个工作树冻结检查均通过。Linux 通过本地 Git bundle 传递，不经 GitHub。安装验证日志为两库 build-freeze-worktrees/windows-install-validation.log、linux-install-validation.log；旧安装备份及新安装核对记录也留在该目录。

## 2026-11-18：受保护索引标记与实际提交检查（用户定）

受保护已跟踪文件带 assume-unchanged 或 skip-worktree 时直接拒绝，报告路径与具体标记；内容未变和限定解冻也不例外，不自动清除。正常文档/测试源码例外保持，不改生产代码、既有暂缓项和 Linux 系统依赖。

保留可信 pre-commit，再增加可信 reference-transaction 入口：prepared 阶段在引用更新前检查实际新提交及第一父链，拒绝改写信任提交、已有解冻或再次冻结提交，冻结 baseline 必须是实际直接父提交。强制更新从锁定的当前引用取旧提交，不能靠全零旧值隐藏已有记录；单纯 --no-verify 不绕过此检查。授权内普通候选及冻结后普通测试提交可 amend；正常附着/脱离分支切换保持可用。只检查本地分支和 detached HEAD，标签/远端跟踪引用保持边界；不增加独立提交账本。preparing、committed、aborted 不重复校验。

真实 Git 测试补充干净/已改文件的两种索引标记、组合标记、解冻期间拒绝、拒绝后标记和 HEAD 不变、信任/两类状态提交 amend、候选 amend、实际父提交错误、跳过 pre-commit、强制改引用、脱离分支及切回分支。检查设施先在旧可信策略下完成候选和状态提交，再回放、复审并显式安装新可信入口；不自动迁移信任值，不修改 GitHub 保护或仓库变量。

验证：Windows/Python 3.14.7、Git 2.56.0.windows.4 两库各 63/63（DeviceCore 105.177 秒，HandleCore 105.147 秒）；ArchHFNL 原生 Linux/Python 3.14.10、Git 2.56.0 两库各 63/63（33.028/33.110 秒）。证据位于各库 build-freeze-refs/windows-final.log、linux-final.log。两库三个 Python 文件逐字一致；生产 include、原 CMake/依赖、C++ 测试、CI 工作流、许可证和行尾配置无差异，git diff --check 通过。

仅验证治理改动，未重新构建产品 C++、运行产品冒烟、执行托管 GitHub CI 或安装 Linux 依赖。同权限本机仍可修改钩子/配置，远端强制保护继续暂缓；不将本机拒绝能力称为不可绕过的权限隔离。本轮不推送。

再次冻结与安装结果：HandleCore 候选 `d9f494f16c705aedf3a563c8ff375d4fbf276236`，冻结/本机信任提交 `38dadbc9b30f357dc6153815f70c0d6a70cf183c`；DeviceCore 候选 `cee2a160fbc91489394021e9ff456717df38e769`，冻结/本机信任提交 `44f05e334843d379f24dc02cbc87d85206b614f9`。旧可信策略保留检查本轮解冻、候选、状态提交；新策略从旧信任提交回放全过程通过，再显式更新 Git 目录内可信启动器与本地 freeze.trustedRef，保留原 pre-commit 并增加 reference-transaction。两个实际工作区干净、冻结检查通过。

Windows 及 ArchHFNL 分别将最终提交克隆到临时目录，安装从该提交提取的相同入口，真实尝试 --amend --no-verify 改写信任提交均被拒绝且 HEAD 不变；普通空提交可通过两个钩子及冻结检查。Linux 使用本地 Git bundle 转交，没有 GitHub 推送、服务端 CI 或系统包改动。安装日志在两库 build-freeze-refs/installation-validation.log，Linux 实际提交证据在 DeviceCore/build-freeze-refs/linux-actual-clones.log。

## 2026-11-18：冻结检查四项复审整改（用户定）

本轮仅改变冻结治理：先独立提交 review-required 与精确范围；检查器回放信任提交以来的状态链，拒绝跳过限定解冻、改范围、缺复审字段、选旧候选和复审后夹带修改。再次冻结只提交状态文件，保留授权与实际证据并指向准确候选。测试例外收紧为 cpp/h/hpp 源码，测试 CMake、脚本/配置与治理回归受保护。正常冻结检查与候选构建/测试拆为互不依赖的 CI 作业。

可信启动器从独立完整提交读取检查器，不读取候选 baseline 作为信任来源；本机钩子改为 Git 目录副本，固定仓库本地 freeze.trustedRef。候选代码不能靠将检查器/启动器改成直接成功来放行。信任提交不自动升级；本轮初次升级先用原冻结提交中的旧策略保留原钩子检查，再用新策略回放实际提交，验证复审后才安装新可信入口。流程记录须保留完整提交号，后续 PR 合并策略与 GitHub 强制保护一起另议。

验证：Windows/Python 3.14.7 两库各 46/46（DeviceCore 46.310 秒，HandleCore 46.259 秒）；ArchHFNL 原生 Linux/Python 3.14.10 两库各 46/46（11.029/11.073 秒）。临时仓库覆盖真实钩子、替换检查器及启动器、自报基线、逐项缺失复审字段、重复周期、授权失效、三层差异、新增/删除/改名、测试 CMake 修改生产目标、未知信任提交、流程压缩，以及 CI 作业独立性和引导脚本语法。未安装/修改 Linux 系统依赖；两库三个 Python 文件内容一致。日志在 DeviceCore/build-freeze-review 与 HandleCore/build-freeze-review。

复审核对：修改只在授权治理/说明范围，生产 include、原 CMake/依赖入口、tests/CMakeLists.txt、既有 C++ 测试、许可证和行尾配置无差异；两份工作流原构建步骤及 Linux 系统包保持。git diff --check 通过。授权/证据真实性仍由复审负责，本机同权限可修改钩子/配置；本轮没有远端强制保护。未重新构建 C++、运行旧 CTest/主程序冒烟或执行托管 CI，不将治理验证称作产品发布验收。GitHub 的 FREEZE_TRUSTED_COMMIT 变量和必需检查留到下一步配置，缺少变量时冻结作业明确失败、候选验证仍可运行。暂缓项保持，不推送。
再次冻结：HandleCore 候选 `7aada275020891166c18b74e48a0cb073e732900`，冻结/本机信任提交 `c38fc6f74ac589ac306f3354ca29543678bf8e33`；DeviceCore 候选 `1f371e53562da83b16bf0256cd3d206179366590`，冻结/本机信任提交 `b10ab8d6cc60db7142a924a049705d7d61a72098`。旧可信检查器保留检查本轮提交，新策略从旧冻结提交完整回放本轮解冻→候选→再次冻结通过；随后从上述已复审冻结提交提取并安装本机启动器，实际提交钩子与正常冻结检查均通过，工作区干净。

另将两个本地 master 制成 Git bundle，在 ArchHFNL 临时新目录检出相同完整提交，不经 GitHub 推送。正常可信检查和工作流中实际的 Python 引导正文均通过；缺失 FREEZE_TRUSTED_COMMIT 时明确拒绝。没有运行 GitHub Actions 服务端作业，不等同于远端保护已启用；证据为 DeviceCore/build-freeze-review/linux-actual-clones.log。


## 2026-11-18：HandleCore 与 DeviceCore 首次冻结（用户定）

用户选择“规则＋自动检查”。HandleCore 保护基线 ee9ab1e112d786086f240944d169107d849acab4，冻结记录提交 49bd9676dbab2e38537e6a70f47cb5a083ffb414；DeviceCore 保护基线 405e39c6b17f3e76eba13f95e7b13707f04ad5cf，冻结记录提交 a7a2e140b0630ef830e046c86f4e4523bb061a58。分别先提交经验证和复审的检查设施，再以独立状态提交记录该完整基线，避免自引用；两库当前均为 frozen。

新增/补充各仓 AGENTS、.freeze.json、检查器和回归，README 与 HandleCore/docs/ci.md 同步说明。CI 仅增加完整历史检出及冻结检查、检查器回归两个独立步骤；本机两个仓库原先均无 pre-commit 钩子，在其默认 hooks 目录安装检查，不改全局 Git 配置，不覆盖已有钩子。暂缓项、Linux 系统依赖、生产头及原构建/依赖配置均未修改。主程序只同步维护入口与说明，未更新固定依赖版本。

验证：两库检查器及回归脚本 SHA256 分别一致；Windows/Python 各 21/21（各 7.895 秒）、ArchHFNL/Linux/Python 各 21/21（2.038/2.032 秒）通过。临时仓库覆盖三层 Git 状态、新文件、删除/改名、测试/说明放行、受保护文件/规则拒绝、缺失与非祖先基线、精确解冻范围、状态记录需暂存、实际 Git 提交钩子和再次冻结。Linux 使用临时目录且自动清理，未安装系统依赖。正常检查确实拒绝 review-required；安装提交由限定范围检查放行，冻结记录提交由本机钩子核对新基线后通过。

另行复审了保护范围、CI 的失败传播、授权与二次冻结流程，并以原始停点核对生产源码和原构建配置无差异，git diff --check 通过。未重新构建 C++、运行既有 CTest/主程序冒烟或执行托管 GitHub CI；未操作板端或改变远端保护设置。冻结不是发布验收，固定提交仍待发布前配套更新。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 两份 CMakeLists 工作区换行收尾（用户定）

DeviceCore 本地提交：`b2b76aa`；提交内容只有 README。

仅将 DeviceCore 根目录与 tests/CMakeLists.txt 的现存工作区 CRLF 恢复为 LF，分别移除 22、39 个行尾 CR；已有属性规则保持，不做全仓规范化。两份文件的未过滤 Git 对象摘要与原索引一致，构建脚本没有内容差异。git check-attr 确认 text/eol=lf，git ls-files --eol 确认索引和工作区均为 LF；已跟踪文件前后原始 SHA256 对比仅命中两份 CMakeLists.txt 与 README，git diff --check 通过。证据位于 DeviceCore/build-batchspan/cmakelists-eol-{before,normalization,scope}.json 和 cmakelists-eol-attributes.log。

本轮仅验证换行规则、内容与差异，未重新构建或运行测试。生产逻辑、Linux 系统依赖及之前暂缓项保持，固定提交留到发布前更新；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 指定换行整理（用户定）

DeviceCore 本地提交：`d63b334`；提交内容只有 .gitattributes 和 README。

DeviceCore 的 .gitattributes 补充 CMakeLists.txt text eol=lf，根目录和 tests 下的同名入口均命中；其余规则保持。只对 include/DeviceCoro.h、tests/coroutine.cpp、cmake/Dependencies.cmake 的工作区字节执行 CRLF → LF，分别删除 433、348、9 个行尾 CR。三份文件原索引均为 LF，恢复后的未过滤 Git 对象摘要与原索引一致，源码和固定提交没有差异。未执行 git add --renormalize 或全仓换行重写；README 同步规则和本次范围。

验证 git check-attr 的根目录/子目录匹配结果、git ls-files --eol 的三份文件实际 LF 状态，以及逐文件原始字节摘要。已跟踪文件的前后 SHA256 对比只允许上述三份工作区文件、.gitattributes 和 README 变化；Git 内容差异仅为规则和说明，git diff --check 通过。证据位于 DeviceCore/build-batchspan/eol-{scope-before,normalization,verification}.json 和 eol-attributes.log。

本轮不重新构建或运行测试，不沿用之前结果作为本轮验证。生产逻辑、Linux 系统依赖、固定提交和之前暂缓项保持；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 基础验锁与重复回调验证（用户定）

DeviceCore 本地提交：`ddc75b7`。

仅扩展 DeviceCore/tests/smoke.cpp 并同步 README。ProbeDevice 可控制连接谓词、记录锁阶段通知，库内直接验证离线拒绝空/非空令牌、在线空闲接受空令牌但不占用或通知、占用后拒绝空令牌及同名不同对象、重复取得原令牌不重复通知、错误归还不改变状态，以及离线后可归还原令牌和重复归还不通知。逐阶段核对完整阶段序列，保留空名称仍表示有效占用的验证。回调换装后连续两次触发同一新回调，清空后不再调用；原保活和释放验证保持。DeviceLock 补齐两种赋值禁令，具体 FeedProbe 在可构造、析构的前提下检查复制/移动构造及赋值四项禁令；纠正 parameters/feed 声明来源注释。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标），CTest 6/6（0.25 秒）通过。
- 原生 Linux/GCC：核对 DeviceCoro.h、DeviceBase.h、RunBase.h 和 HandleBase.h 的 SHA256 与本机一致，仅同步 smoke.cpp；复用既有 Qt 6.11.2 环境增量构建，CTest 6/6（0.16 秒）通过。
- Linux 隔离副本的十一项退化均被检出：逐项放开 DeviceLock 两种赋值及 Collector 四种复制/移动操作，六项均在对应 static_assert 编译失败；离线接纳令牌、按名称认锁、重复取得时重发通知、离线拒绝归还、回调只触发一次，分别以退出码 17、20、20、23、25 被检出。隔离头文件在 finally 中按原字节恢复，正常验证目录及本地生产源码未修改。
- 主程序原 build Release 增量构建及 8 秒离屏冒烟通过，原启动入口保持；stderr 与既有 37 字节字体提示完全一致，无新增诊断。只终止本次测试进程，不作为自然退出验证。两端正常测试构建及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/smoke-lock-contract-{build,test,linux-build,linux-test,negative}.log、smoke-lock-contract-negative.py；隔离副本 ArchHFNL:~/devicecore-ci-20261118/smoke-lock-contract-negative/；主程序 build/smoke-lock-contract-build.log、smoke-lock-contract-smoke.{ps1,json,err,out}。git diff --check 通过。生产逻辑、CMake/CI、Linux 系统依赖和之前暂缓项均未改；本地源码覆盖保持，固定提交留到发布前配套更新。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 基础接口与编译期契约验证（用户定）

DeviceCore 本地提交：`ad09daf`。

仅扩展 DeviceCore/tests/smoke.cpp 并同步 README。用具体 ProbeDevice 检查复制/移动构造及赋值四项禁令，不再用抽象 DeviceBase 的不可构造性代替检查。feed 声明来源覆盖普通继承、using 引入和同签名隐藏，负例同时确认族归属及构造要求均满足。进料改为两口不同对象及时间戳：首口未完成、第二口完成，随后进料不改变调用次数、借用地址、时间和值。回调换装由旧闭包独持资源、外部仅作弱观察，检查换装期间保活、ring 返回后释放、新回调生效及清空后不调用。生产逻辑、CMake/CI、Linux 系统依赖、固定提交及之前暂缓项均未改。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标），CTest 6/6（0.23 秒）通过。
- 原生 Linux/GCC：核对 DeviceCoro.h、DeviceBase.h、RunBase.h 和 HandleBase.h 的 SHA256 与本机一致，仅同步 smoke.cpp；沿用既有 Qt 6.11.2 环境增量构建，CTest 6/6（0.16 秒）通过。
- Linux 隔离副本的十项退化均被检出：逐项放开复制构造、移动构造、复制赋值、移动赋值及删除 feed 来源约束，均在对应 static_assert 编译失败；提前报告完成、不报告完成、取消完成冻结分别以退出码 11、15、12 被检出；旧回调过早或过晚释放均以退出码 16 被检出。隔离头文件在 finally 中按原字节恢复；正常验证目录及本地生产源码未修改。
- 主程序原 build Release 增量构建及 8 秒离屏冒烟通过，原启动入口保持；stderr 与既有 37 字节字体提示完全一致，无新增诊断。只终止本次测试进程，不作为自然退出验证。两端正常测试构建及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/smoke-contract-{build,test,linux-build,linux-test,negative}.log、smoke-contract-negative.py；隔离副本 ArchHFNL:~/devicecore-ci-20261118/smoke-contract-negative/；主程序 build/smoke-contract-build.log、smoke-contract-smoke.{ps1,json,err,out}。git diff --check 通过。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；本地源码覆盖保持，固定提交留到发布前配套更新。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 批量请求复制次数验证（用户定）

在 DeviceCore/tests/construction.cpp 新增批量请求用例，复用原两项名单和固定拒收端点。名单准备完成后记录 Payload::copies 基线，移动名单交给等待器，在构造完成、提交拒收、取得空结果及销毁后分别确认复制次数未增加；同时检查构造不发令、首项拒收后不再提交第二项，以及两项均沿原锁各撤单一次。tests/CMakeLists.txt 将 coroutine_batch_order 纳入既有验证入口、超时与 Qt Core 路径配置，README 同步现行覆盖。生产代码、成功结果账本复制、CI 工作流、Linux 系统依赖、固定提交及之前暂缓项未改。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标），CTest 6/6（0.33 秒）通过。
- 原生 Linux/GCC：核对 DeviceCoro.h、DeviceBase.h、RunBase.h 和 HandleBase.h 的 SHA256 与本机一致，仅同步测试源码与测试登记；沿用既有 Qt 6.11.2 环境增量构建，CTest 6/6（0.16 秒）通过。
- Linux 隔离副本分别制造批量构造复制名单、提交复制请求、取得拒收结果时复制请求、析构复制请求四项退化。均编译成功，并以退出码 1 被对应阶段的新断言检出；隔离头文件在 finally 中按原字节恢复，正常验证目录及本地生产源码不变。
- 主程序原 build Release 增量构建及 8 秒离屏冒烟通过，原启动入口保持；stderr 与既有 37 字节字体提示完全一致，无新增诊断。只终止本次测试进程，不作为自然退出验证。两端测试构建及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/batch-copy-contract-{build,test,linux-build,linux-test,negative}.log、batch-copy-negative.py；隔离副本 ArchHFNL:~/devicecore-ci-20261118/batch-copy-negative/；主程序 build/batch-copy-contract-build.log、batch-copy-contract-smoke.{ps1,json,err,out}。git diff --check 通过。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；本地源码覆盖保持，固定提交留到发布前配套更新。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 等待器逐项构造故障验证（用户定）

仅扩展 DeviceCore/tests/construction.cpp 并同步 README。分别成功构造单设备和批量等待器，测出当前实际分配次数，再逐个注入失败，不硬编码数量；本轮两端均为单设备 3 点、批量 2 点。每点先检查直接构造的 bad_alloc 传播、此前成功分配块的释放和锁份额恢复，再在实际协程内验证既有异常收尾、设备释锁以及零提交/零撤单；保留已完成协程时就检查资源释放，销毁后复查。测试内固定容量数组记录分配地址，不额外分配观察状态，容量不足明确失败；注入抛出前关闭，只继续观察资源释放。协程帧、设备锁和调用方批量名单在注入前准备。额外的末尾越界故障点验证成功构造后关闭注入，不误伤提交及回调分配。原独立 AllocationWait 夹具由完整等待器第一项失败覆盖。

单设备请求在构造完成、提交拒收、取回空结果和等待器销毁后分别检查累计复制次数仍为一次。原模拟端点继续固定拒收，不改变成功账本复制策略。生产代码、CMake/CI、Linux 系统依赖、固定提交和之前暂缓项均未修改。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标）与 CTest 5/5（0.31 秒）通过。
- 原生 Linux/GCC：核对 DeviceCoro.h、DeviceBase.h、RunBase.h 和 HandleBase.h 的 SHA256 与本机一致，仅同步 construction.cpp；复用既有 Qt 6.11.2 环境增量构建，CTest 5/5（0.16 秒）通过。
- Linux 独立副本故意引入五项退化：订单存储分配失败后滞留订单容器、同一失败点滞留锁份额，以及提交、取拒收结果、析构阶段分别额外复制请求。五项均编译成功，并以退出码 1 被各自新增断言拒绝；隔离头文件在 finally 中恢复，正常验证目录及本地生产源码未修改。
- 主程序原 build Release 增量构建通过，原启动入口保持；8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示完全一致，无新增诊断。只终止本次测试进程，不作为自然退出验证。两端测试及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/construction-stages-{build,test,linux-build,linux-test,negative}.log、construction-stages-negative.py；隔离副本 ArchHFNL:~/devicecore-ci-20261118/construction-stages-negative/；主程序 build/construction-stages-build.log、construction-stages-smoke.{ps1,json,err,out}。git diff --check 通过。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；本地源码覆盖保持，固定提交留到发布前配套更新。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 跨轮成功结果非空断言（用户定）

仅在 DeviceCore/tests/coroutine.cpp 的新轮成功检查中补充两个结果份额非空的独立断言：先确认结果数量，再检查非空，最后核对身份和参数。同步 README，不改变模拟端点或生产逻辑；Linux 系统依赖、CMake/CI、固定提交及之前暂缓项保持。

Windows/MSVC Release 增量构建（含公开头目标）与 CTest 5/5（0.32 秒）通过。原生 Linux/GCC 核对四个核心头的 SHA256 与本机一致，仅同步该测试文件，复用既有 Qt 6.11.2 环境增量构建，CTest 5/5（0.16 秒）通过。主程序原 build Release 增量构建与 8 秒离屏冒烟通过；stderr 与既有 37 字节字体提示一致，无新增诊断，只终止本次探针进程，不作为自然退出验证。三份构建日志无编译/链接警告或错误，git diff --check 通过。

证据：DeviceCore/build-batchspan/coroutine-nonnull-contract-{build,test,linux-build,linux-test}.log；主程序 build/coroutine-nonnull-contract-build.log、coroutine-nonnull-contract-smoke.{ps1,json,err,out}。未重跑 qmllint、完整生命周期专项、故障注入、ARM 或实物验证；本地源码覆盖保持，固定提交留到发布前更新，仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 跨轮回调与已完成设备促停验证（用户定）

仅扩展 DeviceCore/tests/coroutine.cpp 并同步 README，复用原模拟端点。旧轮 101/202 的结果排队后取消，在同一组端点立即启动参数为 303/404 的新轮，再处理旧回调。核对新轮仍挂起、占用者和待交回调不变、没有额外撤单或旧结果混入，旧结果份额释放；随后销毁旧完成协程仍不影响新轮。新轮收到自己的两项结果后正常完成，设备、请求和结果对应，消费归还后结果释放。

已完成设备促停覆盖两台设备分别先完成、另一台仍待完成或已有结果排队的四种组合。通过已完成设备的 disconnect 触发原取消链，确认整批只取消一次、已完成项不撤单、未完成项撤单一次、锁和待交回调清空。重复促停以及处理迟到结果后次数不变，所有结果份额释放。未增加模拟端点状态或生产逻辑。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标）及 CTest 5/5（0.31 秒）通过。
- 原生 Linux/GCC：核对 DeviceCoro.h、DeviceBase.h、RunBase.h 和 HandleBase.h 的 SHA256 与 Windows 一致，仅更新既有隔离验证目录的 coroutine.cpp；复用原 Qt 6.11.2 环境，增量构建及 CTest 5/5（0.16 秒）通过，未修改系统依赖。
- 主程序原 build Release 增量构建通过，8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示完全一致，无新增诊断；只终止本次探针进程，不作为自然退出验证。两端测试及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/coroutine-restart-contract-{build,test,linux-build,linux-test}.log；主程序 build/coroutine-restart-contract-build.log、coroutine-restart-contract-smoke.{ps1,json,err,out}。git diff --check 通过。生产逻辑、Linux 系统依赖、CMake/CI 及之前暂缓项保持；本地源码覆盖和固定提交不变，发布前再配套更新。未重跑 qmllint、主程序完整生命周期专项、故障注入、ARM 或实物验证；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 协程失败回报与结果份额验证（用户定）

仅修改 DeviceCore/tests/coroutine.cpp 并同步 README。模拟端点 complete 可排队交回空结果，新增两台端点分别失败、另一台未完成或已经完成的四种组合；请求已接受后才制造失败，不通过 begin 拒收或锁取消替代。核对排队前不恢复、交付后整批只失败一次，未完成项沿原锁撤单、已完成项不重复撤单，锁、待交回调及已完成结果份额均释放；销毁完成协程后不再撤单或恢复。

批量请求使用 101/202 两个不同值，端点记录实际接收参数，结果以该参数构造；核对设备、提交参数、返回单据请求及结果份额的对应关系。提交次数由同一参数记录提供，删除 starts 计数。成功的两种完成顺序均在清空 runner.received 后保留已完成协程，检查两个结果弱引用已失效。生产逻辑、成功账本复制、等待器合并和其他暂缓项未动。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标）及 CTest 5/5（0.32 秒）通过。
- 原生 Linux/GCC：核对三个 DeviceCore 生产头与 HandleBase.h 的 SHA256 与 Windows 一致，仅更新既有隔离验证目录的 coroutine.cpp；复用最小 Qt 6.11.2 环境增量构建，CTest 5/5（0.15 秒）通过。
- 独立 Linux 副本中故意引入四项退化：忽略空失败回报、额外强持成功账本、向两端提交第一项请求、把返回单据请求清成默认值。四项均编译成功，并分别被失败收尾、结果份额释放、提交参数和返回对应关系断言拒绝；隔离源码随后在 finally 中恢复，正常验证目录及本地生产头未修改。
- 主程序原 build Release 增量构建通过。原入口离屏运行 8 秒存活，stderr 与既有 37 字节字体提示完全一致，无新增输出；沿用既有工作目录、字体目录及 stderr 设置，只终止本次探针进程，不作为自然退出验证。两端测试构建及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/coroutine-results-contract-{build,test,linux-build,linux-test,negative}.log；负例脚本 coroutine-results-negative.py 与 ArchHFNL:~/devicecore-ci-20261118/coroutine-results-negative/；主程序 build/coroutine-results-contract-build.log、coroutine-results-contract-smoke.{ps1,json,err,out}。git diff --check 通过。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；Linux 系统依赖、CMake/CI、固定提交及暂缓项保持。本地仍用配套源码覆盖，发布前再更新远端固定提交；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 完成交付与进料撤单验证（用户定）

仅扩展 DeviceCore/tests/device.cpp 并同步 README。通过 DispatchReturned 同步点等待完成消息已投递，期间不泵主线程事件，再分别关闭设备或直接析构。关闭但保留对象时验证先消费后通知各一次、结果继续由消费份额持有；直接析构时验证未交付的结果释放、没有业务回调，不增加退出排空。另将阻塞点放入测试 Collector::onFeed，确保 worker 已持有旧运行状态，撤单一次后再放行：旧斗即使判齐也不得取得完成权，结果在派发返回前释放，不消费、不重复通知。完整命令、事件顺序与回调次数均有断言。

测试 Request 按需携带外部 Audit 和进料暂停选项，仅用于观察构造/析构及控制同步点，不持有 Collector 或连接资源。两种测试 Device 的 lockChanged 均显式拒绝 Acquired/Released 以外的阶段，不再将任意其他阶段记成释放。生产代码、运行/重试/取消链、CMake/CI、Linux 系统依赖、固定提交和之前暂缓项未改。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标），CTest 5/5（0.27 秒）通过。
- 原生 Linux/GCC：核对三个 DeviceCore 生产头及 HandleBase.h 的 SHA256 与 Windows 一致，仅更新既有验证目录的测试源码；复用最小 Qt 6.11.2 环境增量构建，CTest 5/5（0.16 秒）通过。
- Linux 独立副本中故意引入四项退化：关闭后丢弃排队完成结果、将完成 CAS 改为无条件摘槽、两种设备分别错误上报 AboutToRelease 锁阶段。四项均编译成功，并分别被完成交付、Collector 释放及两种锁阶段断言拒绝；隔离头文件在 finally 中恢复。正常验证目录及本地生产源码未修改。
- 主程序原 build Release 增量构建通过。沿用既有离屏冒烟脚本的工作目录、字体目录及 stderr 设置，8 秒存活，stderr 与既有 37 字节字体提示完全一致，无新增输出；只终止本次探针进程，不作为自然退出验证。两端测试构建及主程序构建日志无编译/链接警告或错误。

证据：DeviceCore/build-batchspan/device-completion-contract-{build,test,linux-build,linux-test,negative}.log；负例脚本 device-completion-negative.py 与 ArchHFNL:~/devicecore-ci-20261118/device-completion-negative/；主程序 build/device-completion-contract-build.log、device-completion-contract-smoke.{ps1,json,err,out}。git diff --check 通过。未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；本地仍用配套源码覆盖，发布前再更新远端固定提交。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 模板资源与收包生命周期验证（用户定）

仅扩展 DeviceCore 的 tests/device.cpp 并同步 README。连接参数持有外部 Audit，每次 connOpen 新建 Connection，记录只弱观察连接；在 Device 及其参数快照仍存活时检查关闭后弱引用失效、连接析构一次。两种模板均实际注入字节，验证 RxTime、RX Drop、收包线程；收集版本先经 onStream 拒收再正常完成，核对先消费后通知及所属线程。发令、促断、锁通知、完成和撤单均有线程断言，检查完整命令序列与回调次数，异锁停止不得夹带发送。

两种模板分别运行显式关闭/直接析构的在途用例：条件变量确认派生层回调已进入，辅助线程等到 connBreak 后继续扣住回调 30 ms，关闭/析构提前返回即失败，随后放行。检查收尾发送及撤单、释锁、促断、回调返回、收包循环退出、连接析构和关闭返回的完整顺序；重复关闭及析构后的排队旧通知不得重复发令、撤单或消费。未改变生产运行、重试、取消或退出行为。

- Windows/MSVC Release：DeviceCore 增量构建（含公开头目标）及 CTest 5/5（0.26 秒）通过。
- 原生 Linux/GCC：两端三个 DeviceCore 生产头和 HandleBase.h 的 SHA256 相同，仅更新既有隔离验证目录的测试源码；沿用最小 Qt 6.11.2 安装增量构建，CTest 5/5（0.15 秒）通过。两端及主程序正式构建日志均无编译/链接警告或错误。
- Linux 的另一个隔离副本中故意引入三项退化：保留连接份额、把消费回调改为 DirectConnection、把 AboutToRelease 移到 connBreak 后。三项均编译成功，并分别在资源释放、所属线程、关闭顺序断言处失败；隔离源码随后恢复，未改写生产头文件或正常验证目录。
- 主程序原 build Release 增量构建通过。最终按原冒烟脚本的工作目录、字体路径和强制 stderr 设置运行 8 秒，存活且 stderr 与既有 37 字节字体提示完全一致，无新增输出；仅终止本次测试进程，不作为自然退出验证。前两次自写探针分别遗漏强制 stderr、Windows 字体目录，产生空日志和额外字体目录提示；保留为 first/second 证据，不作为通过结果，未修改程序或基线。

证据：DeviceCore/build-batchspan/device-lifecycle-contract-{build,test,linux-build,linux-test,negative}.log；负例脚本 device-lifecycle-negative.py，远端 ArchHFNL:~/devicecore-ci-20261118/device-contract-negative/；主程序 build/device-lifecycle-contract-build.log、device-lifecycle-contract-smoke.{ps1,json,err,out} 及 smoke-first/smoke-second 记录。git diff --check 通过。本轮未重跑 qmllint、主程序完整生命周期专项、ARM 或实物验证；CMake/CI、Linux 系统依赖、固定提交及之前暂缓项未改，仍使用相邻源码覆盖，发布前再更新配套远端提交。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 现行说明与历史归档整理（用户定）

DeviceCore README 将现行接口、依赖、构建、接入及许可说明置前，补清有/无 Collector 两个 Device 模板的职责和发送入口；完成帧的保证限定于设备存活且主线程继续处理排队调用，退出仍允许丢弃尚未执行的消费，不新增排空。带日期的阶段记录及旧验证集中至历史区，保留原日期、接口名称、提交号和验证口径，未标日期的记录不补猜日期。THIRD_PARTY_NOTICES 删除与本库无关的 OpenMP/Algorithm 条目。

本轮只改文档。对照当前源码及既有退出测试核对契约，并逐段比对迁移前后内容：86 个历史段落完整保留，仅调整标题层级；构建命令、源码覆盖说明及发布前固定提交更新提示保持，README 相对链接有效。git diff --check 通过。未重新构建或运行测试，不将历史验证计作本轮结果；代码、构建逻辑、CI 的 Linux 系统依赖、固定提交及之前暂缓项均未改。仅本地提交，暂不推送。

## 2026-11-18：双设备协程验证与公开头生成整理（用户定）

扩展 DeviceCore 的现有 coroutine_contract，复用库内 Endpoint，不引入族、GUI 或具体传输依赖。新增两台设备 A→B、B→A 两种完成顺序验证，检查首项到达时仍挂起、全部到齐后只完成一次、设备顺序和结果份额一一对应，正常完成不发撤单。第二台拒收时检查第一台撤单、返回空结果并释放整组锁。取消用例组合外部促停/销毁协程及无结果/已有一项完成，检查只撤销未完成项、排队回调迟到不再次恢复，回调交付后结果弱引用均失效。

公开头编译单元改用 file(CONFIGURE)，保留 CONFIGURE_DEPENDS；内容不变时不改写文件，避免重新配置导致无用编译。等待器、运行/重试/取消实现、CI 工作流及 Linux 系统依赖、固定提交与之前暂缓项均未改。

- Windows/MSVC Release：DeviceCore 增量构建、公开头独立编译及 CTest 5/5（0.06 秒）通过，新增双设备用例纳入原 coroutine_contract。
- Linux/GCC：沿用上一轮在 ArchHFNL 独立安装的最小 Qt 6.11.2（qtbase + icu）及构建目录，同步两份测试文件后增量构建和 CTest 5/5（0.02 秒）通过。不是重新安装 Qt，也不是 GitHub 托管 CI 运行。
- Windows 原 build-batchspan 显式执行一次无变化重新配置，逐项比较全部三个公开头编译单元的时间戳，变化数为 0；配置成功，原内容继续通过公开头构建。
- 主程序原 build Release 增量构建及 8 秒离屏冒烟通过，stderr 与既有 37 字节字体提示完全一致，无新增输出；仅终止本次测试进程，不作为自然退出验证。上述正式构建日志无编译或链接警告、错误。

证据：DeviceCore/build-batchspan/group-contract-{build,test,reconfigure}.log、group-contract-timestamps.json、group-contract-linux-{build,test}.log；本库 build/device-group-contract-build.log、device-group-contract-smoke.{json,err,out}。继续使用相邻新版 HandleCore 源码覆盖，配套固定提交留到发布前更新；本轮未重跑 qmllint、完整生命周期专项、ARM 或实物验证。仅本地提交，暂不推送。

## 2026-11-18：DeviceCore 测试入口与 CI 依赖整理（用户定）

新增独立 device_contract 测试，实际实例化 Device 的有/无 Collector 两个模板；仅替换底层 I/O，复用生产 Handle 线程、派发和关闭链。覆盖父对象传递、离线/异锁拒收、批量命令顺序、收包完成先消费后通知、结果份额与时间戳、运行撤单、空闲关闭停机及释放锁。公开头扫描补 CONFIGURE_DEPENDS；删除无条件创建目标外的重复 TARGET 判断，统一测试超时及 Qt Core 运行库路径，删除 QCoreApplication 测试无用的 QT_QPA_PLATFORM/QSG_RHI_BACKEND。

先用 CI 固定的 aqtinstall 版本新安装最小 Qt 6.11.2，再将工作流归档精简为 Windows 的 qtbase、Linux 的 qtbase + icu。两份独立安装均不含 Qt6Qml/Qt6ShaderTools。Linux 系统依赖列表、工作流及依赖固定版本、生产实现和之前暂缓项均未改。

- DeviceCore 原 Windows/MSVC Release 增量构建、公开头独立编译和 CTest 5/5（0.05 秒）通过。
- 独立安装的 Windows Qt/MSVC：干净目录配置、构建和 CTest 5/5（最终 0.06 秒）通过；ArchHFNL 上独立安装的 Linux Qt/GCC：干净目录配置、构建和 CTest 5/5（0.02 秒）通过。正式构建日志无编译或链接警告、错误。这是本机 Windows 与原生 Linux 验证，未运行 GitHub 托管 CI。
- 在隔离源码副本新增带编译错误标记的公开头，验证构建会纳入该头并按预期失败，移除后恢复通过。Linux 当次增量构建完成重配置和检查；本机 Visual Studio 18/MSBuild 首次更新项目文件，第二次构建才编译新头，移除后同样需再次构建才完全采用新清单。已记录该边界，未新增生产绕行逻辑；CI 干净配置不受此影响。
- 主程序原 build Release 增量构建通过，无编译或链接警告、错误；8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线完全一致，无新增输出。只终止本次测试进程，不作为自然退出验证。

证据：DeviceCore/build-batchspan/test-entry-{build,test}.log；同目录 test-entry-isolated/ 下的 qt-windows-install.log、qt-linux-native-install.log、windows-{configure,final-build,test}.log、linux-{configure,build,test}.log、windows-glob.json、glob-confirm-{add,remove}-*.log、glob-{added,removed}-build.log；本库 build/device-test-entry-build.log、device-test-entry-smoke.{json,err,out}。探针与最小 Qt 安装均独立于生产源码。继续使用相邻新版 HandleCore 源码覆盖，配套固定提交仍留到发布前更新；不将本轮通过结果视为默认远端依赖已兼容。未重跑 qmllint、完整生命周期专项、ARM 或实物验证；仅本地提交，暂不推送。

## 2026-11-18：DeviceCore Linux 构建说明纠正（用户定）

删除 DeviceCore README 中多余的 OpenMP 开发环境要求；DeviceCore 仅依赖 HandleCore 基础模块与 Qt Core，Linux 构建使用 GCC 开发环境。FamilyCore 的 OpenMP 依赖保持，不因本次说明整理改变。

本轮只修改文档；差异检查确认代码、CMake 构建逻辑及固定提交未变，git diff --check 通过。未重新构建或运行测试，不沿用上一轮验证作为本轮结果。配套固定提交仍留到发布前更新，之前暂缓项不动；仅本地提交，暂不推送。

## 2026-11-18：HandleCore 依赖内容名统一（用户定）

DeviceCore 的 FetchContent 声明与加载统一使用 lidar_handle_core，与 FamilyCore 和主程序一致；本地覆盖统一为 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE。原 build-batchspan 缓存已清除旧 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLECORE，主程序原 build 沿用已有正确参数。固定提交未改，发布前配套更新及取消源码覆盖后的远端构建验证已列入待办；之前暂缓项、运行、重试及取消实现保持。

- 在两个干净的临时消费方构建目录分别验证先加载 HandleCore、先加载 DeviceCore：配置及实际 Device 模板实例编译均通过。两条路径均使用同一份 HandleCore，保留宿主先声明的构建目录，正确使用新源码覆盖参数；未向消费方注入库测试目标或 BUILD_TESTING。
- DeviceCore Windows/MSVC Release 增量构建、公开头独立编译及 CTest 4/4（0.03 秒）通过，无编译或链接警告、错误。
- 主程序原 build Release 增量构建通过，原启动入口的可执行文件已重新链接，无编译或链接警告、错误。重新配置时仍有既有 Qt6TaskTree/Qt6QmlAssetDownloaderPrivate 缺失警告及 WrapVulkanHeaders 缺失提示，与 axes-cleanup 构建日志一致。
- 8 秒离屏冒烟存活，stderr 与 awaiter-request 的 37 字节字体提示完全一致，无新增输出；仅终止本次测试进程，不作为自然退出验证。

证据：DeviceCore/build-batchspan/handle-content-name-{configure,build,test}.log、handle-content-name-order/{ON,OFF}-{configure,build}.log；本库 build/handle-content-name-build.log、handle-content-name-smoke.{json,err,out}。加载顺序探针只放在忽略的构建目录。git diff --check 通过；本轮未重跑 qmllint、完整生命周期专项、Linux/ARM 或实物验证，未将本地覆盖验证视为远端固定版本兼容。仅本地提交，暂不推送。

## 2026-11-18：Device 空令牌与看门狗注释收尾（用户定）

纠正 DeviceBase.h 两处注释：空令牌成功须已连接且锁槽为空；非正时限不设看门狗，但尝试仍可自然完成或被取消。同步 DeviceCore README 与技术说明，不改运行、重试和取消实现，之前三项待办保持。

本轮仅修改源码注释及说明；差异检查确认可执行代码未变，git diff --check 通过。未重新构建或运行测试，不将之前的验证计作本轮结果。仅本地提交，暂不推送。

## 2026-11-18：等待器请求类型约束（用户定）

AwaitableDevice 增加 Request 非引用约束并直接包含 type_traits；纠正 unhandled_exception 的旧注释，明确吞掉协程体未处理的异常后经 final_suspend 放锁。运行、重试与取消函数体未改，等待器合并、成功账本复制和异常诊断继续暂缓。

- DeviceCore Windows/MSVC Release 增量构建、公开头独立编译及 CTest 4/4（0.03 秒）通过。tests/coroutine.cpp 补编译期正反例：普通及 const 值类型通过，普通/const 左值引用和右值引用均拒绝；原有成功、拒收、取消、迟到回调与构造异常测试继续通过。
- 修改前头文件对照编译仅在上述四条引用反例处触发 MSVC C2607，值类型正例通过，确认反例检验的是新增约束。探针与旧头只放在忽略的构建目录，未回写生产文件。
- 主程序原 build Release 增量构建通过，原启动入口指向的程序已重新链接。两份构建日志均无编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0；46 条既有警告及完整输出与 awaiter-construction 基线一致。8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示完全一致，仅终止本次测试进程。

证据：DeviceCore/build-batchspan/awaiter-request-{build,test}.log、awaiter-request-negative/previous.log；本库 build/awaiter-request-build.log、awaiter-request-qmllint-direct.{log,json}、awaiter-request-smoke.{json,err,out}。本轮未重跑完整生命周期专项、Linux/ARM 或实物验证；相邻源码覆盖与远端依赖锁保持，仅本地提交，暂不推送。

## 2026-11-18：等待器构造验证（2026-11-17 用户定）

AwaiterBase 构造删除 noexcept，让 Cell 分配失败沿既有异常路径传播；单设备 RunAwaiter 改为 emplace_back 直接构造最终 Order。生产源码只改这两处，等待器合并、成功账本复制及异常诊断继续暂缓，运行、重试与取消实现保持。

- DeviceCore Windows/MSVC Release 增量构建与公开头独立编译通过，CTest 4/4（0.03 秒）。新增独立进程测试覆盖 Cell 分配失败传播、构造展开释放锁份额、协程既有异常收尾归还设备锁且未提交请求，以及含 const 成员的请求只复制一次、原值提交、拒收及析构撤单。
- 使用本轮测试源码、修改前 DeviceCoro.h 做对照：分配失败用例返回受控 terminate 退出码 86，单设备用例因多复制一次请求成员退出 1；两个用例均能检出原问题。仅在忽略的构建目录保存旧头和验证程序，未回写生产源码。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；生命周期与任务编排 CTest 8/8（89.28 秒）通过，覆盖拒收、取消、迟到回调、请求交接、重试及在线替换。各构建日志未出现编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0；46 条既有警告及完整输出与 holder-borrow 基线一致。8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示完全一致，仅终止本次测试进程。

证据：DeviceCore/build-batchspan/awaiter-construction-{build,test}.log、awaiter-construction-negative/{build,allocation,single-order}.log；本库 build/awaiter-construction-build.log、build/virtual-lifecycle/awaiter-construction-{build,test}.log、build/awaiter-construction-qmllint-direct.{log,json}、build/awaiter-construction-smoke.{json,err,out}。继续使用相邻源码覆盖，远端依赖锁未改；未执行 Linux/ARM 或实物验证，仅本地提交，暂不推送。

## 2026-11-17：onData 输入说明收尾（用户定）

纠正 DeviceBase.h 的 onData 旧注释：本层只检查 onStream 是否提供输入，空 optional 不进料；协议和内容有效性仍由型号校验。同步 DeviceCore README 与技术说明，与 RunBase 的 feed/onFeed 口径一致。

本轮仅修改一行源码注释及说明，差异检查确认没有可执行代码变化，git diff --check 通过；未重新构建或运行测试，不沿用上一轮结果作为本轮验证。RxTime、运行、重试和取消逻辑保持不变，仅本地提交，暂不推送。

## 2026-11-17：锁名称借用与进料说明（用户定）

DeviceLock::holder 改为 const & 读取，const && 重载删除；名称引用不保活令牌，调用方须保证令牌在引用使用期间存活。DeviceBase 的 optional<std::string> 按值返回保持。纠正 feed/onFeed 及测试注释：Device 只确认 onStream 提供了输入，协议与内容校验仍归型号。RxTime、运行、重试及取消函数体未改。

- DeviceCore Windows/MSVC Release 增量构建、公开头独立编译及 CTest 2/2（0.03 秒）通过。新增编译期断言分别检查普通/const 左值可调用、普通/const 右值不可调用、返回 const std::string& 及 noexcept；保留现有进料冻结、锁名与协程取消测试。
- 主程序原 build Release 增量构建通过，原启动入口指向的可执行文件已重新链接。两份构建日志未出现编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0；46 条既有警告及完整输出与上一轮 collector-params 基线一致，没有新增诊断。
- 8 秒离屏启动冒烟存活，stderr 与既有 37 字节字体提示完全一致；仅终止本次测试进程，不作为自然退出验证。

证据：DeviceCore/build-batchspan/holder-borrow-{build,test}.log；本库 build/holder-borrow-build.log、build/holder-borrow-qmllint-direct.{log,json}、build/holder-borrow-smoke.{json,err,out}。使用原相邻源码覆盖，远端依赖锁未改；本轮未重跑主程序生命周期专项，未执行 Linux/ARM 或实物验证，仅本地提交，暂不推送。

## 2026-11-17：Collector 参数持有与声明来源约束（用户定）

Collector 模板入口以 requires 禁止引用类型 ParamsT，参数继续由基类 const 成员按值持有。CollectorLike 在原 feed 声明来源检查旁补充 parameters 检查，正常继承与 using 保持可用；派生类另设同名 const、可写或静态成员均拒绝。只改变编译期约束，运行槽、进料、重试构造、完成与取消链的函数体未改；RxTime 三处别名保持并记入暂缓事项。

- DeviceCore Windows/MSVC Release 独立增量构建、公开头编译及 CTest 2/2（0.03 秒）通过，无编译或链接警告、错误。新增断言覆盖值类型/const 值类型接受、左右值及 const 引用拒绝、正常继承/using 接受和同名成员拒绝；同时确认同名成员变体仍可按参数构造，拒绝原因是声明来源。
- 同组编译期断言在无 Qt 包含及链接的独立编译中通过；对照使用改动前头文件，引用参数和同名成员的三条断言按预期失败，证明验证可以发现原约束缺口。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；生命周期和任务编排 CTest 8/8（91.05 秒）通过，覆盖收集完成、重试、拒收、在线替换和取消链。构建日志无编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0，46 条既有诊断与 constructor-parent 基线一致；8 秒离屏启动冒烟存活，stderr 与既有 37 字节字体提示相同，只终止本次测试进程。

证据：DeviceCore/build-batchspan/collector-params-{build,test}.log、collector-params-contract/{current,previous}.log；本库 build/collector-params-build.log、build/virtual-lifecycle/collector-params-{build,test}.log、build/collector-params-qmllint-direct.{log,json}、build/collector-params-smoke.{json,err,out}。继续使用相邻本地源码覆盖，远端依赖锁未改；未执行 Linux/ARM 或实物验证，仅本地提交，不推送。

## 2026-11-17：设备父对象沿构造链传递（用户定）

两个 Device 模板改为 HandleT(parent) 初始化传输基类，删除构造体内的 setParent。Handle 继承 QThread 构造函数；PcapHandle、SerialHandle、激光及亚安协议层接续继承，温控和虚拟采集卡在原初始化构造中显式传入 parent。由 QThread/QObject 在基类构造期间建立对象树，不新增父对象缓存或补接接口，原信号接线、验锁、收发、重连、预析构及同步等待链保持。

- Windows/MSVC Release：所有涉及库及主程序增量构建通过，原启动入口已重新链接；既有公开头独立编译随对应目标通过。最终构建日志无 C++ 编译或链接警告、错误。
- 既有 CTest 共 55/55 通过：HandleCore 11/11（6.23 秒）、DeviceCore 2/2（0.02 秒）、FamilyCore 15/15（6.66 秒）、激光 9/9（18.83 秒）、温控 1/1（8.02 秒）、虚拟卡 4/4（7.54 秒）、亚安 2/2（1.22 秒）、虚拟转台 3/3（1.56 秒）、主程序生命周期与任务编排 8/8（89.36 秒）。复用真实 QML 后端父对象归属和页面销毁、设备关闭/重连及任务取消验证，未新增重复测试。
- 16 项 CMake 配置的 qmllint 全部退出 0，46 条既有诊断与 mczt-speed-draft 基线一致（忽略行号）。8 秒离屏启动冒烟存活，stderr 与既有 37 字节字体提示完全相同，只终止本次测试进程。

证据：各库既有构建目录中的 constructor-parent-{build,test}.log；本库 build/constructor-parent-build.log、build/virtual-lifecycle/constructor-parent-{build,test}.log、build/constructor-parent-qmllint-direct.{log,json}、build/constructor-parent-smoke.{json,err,out}。继续使用相邻本地源码覆盖，远端依赖锁未改；未运行 Linux/ARM 或实物验证，未更新板端，仅本地提交，不推送。

## 2026-11-17：铭辰速度编辑只改 QML 草稿（用户定）

McztControl 删除水平、俯仰速度编辑时的 holder 判断及拒改日志，保留相同值跳过、草稿写入和设置日志。静态核对实际命令路径：手动定位经 GMBDevice::issueGoTo → Device::start，扇扫与循环经 McztDevice::issue → Device::send，均传空令牌并由 canEngage 验锁。未修改 C++ 发令、速度校验量化、任务快照或重试逻辑，不新增状态或接口。

- Windows/MSVC Release：McztDevice 独立构建、公开头编译及真实页面创建/销毁 CTest 1/1（0.12 秒）通过；主程序原 build 增量构建通过，原启动入口已重新链接。相关构建日志无 C++ 编译或链接警告、错误。
- 现有生命周期与任务编排 CTest 8/8（91.07 秒）通过，覆盖设备验锁、手动命令拒收、铭辰速度校验与请求快照、三任务编排及取消链；未新增复刻 QML 判断的测试。
- 16 项 CMake 配置的 qmllint 全部退出 0，46 条既有诊断与 gimbal-speed-draft 基线一致（忽略代码移动导致的行号变化）。8 秒离屏启动冒烟存活，stderr 与既有 37 字节字体提示相同；只终止本次测试进程。

证据：McztDevice/build-params/mczt-speed-draft-{build,test}.log；本库 build/mczt-speed-draft-build.log、build/virtual-lifecycle/mczt-speed-draft-{build,test}.log、build/mczt-speed-draft-qmllint-direct.{log,json}、build/mczt-speed-draft-smoke.{json,err,out}。沿用相邻本地源码覆盖，远端依赖锁保持；未连接铭辰实物或更新板端，仅本地提交，不推送。

## 2026-11-17：虚拟转台速度随定位提交（用户定）

速度编辑只更新 QML 草稿，不因在线或占用状态立即下发。手动定位带入设备页速度，任务沿用各自的启动快照；paramsFor 规范化并保存两轴速度，Collector 的 GoTo 一并携带目标与限速，最终经过 Device 验锁。删除 setSpeeds、单独 SetSpeed 命令和连接后补发；open() 只连接，运动模型、取消、重连与关闭链保持。

- Windows/MSVC Release：SimGimbalDevice 完整官邸与公开头编译通过，CTest 3/3（1.62 秒）。两种真实 QML 页面均验证离线编辑、连接不移动、运动中持锁编辑只改草稿、手动定位被锁拒绝、释放后下一次定位采用新速度，以及关闭重开清除旧运动。还覆盖速度缺失/非有限拒绝、范围与量化、目标和速度同帧、按原请求参数重建重试 Collector 时字节不变；Handle 拒绝旧调速编号与非法字段，原运动模型验证继续通过。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；生命周期探针及三个任务编排 CTest 8/8（90.96 秒）。测试连接改用无参 open，序列测试显式提交原先的 30/20 °/s 速度，不再依赖连接初值。最终构建日志无 C++ 编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0，46 条既有诊断与 holder-string 基线一致（忽略代码移动导致的行号变化）。8 秒离屏启动冒烟存活，stderr 仍为既有 37 字节字体提示；只终止本次测试进程。

验证过程：新增测试初稿引用了已删除的 makeSelf，编译失败；改为与现有重试相同的参数构造入口后重新构建并通过上述测试，未恢复旧兼容接口。

证据：SimGimbalDevice/build-params/gimbal-speed-draft-{build,test}.log（首次失败保留为 gimbal-speed-draft-build-first.log）；本库 build/gimbal-speed-draft-build.log、build/virtual-lifecycle/gimbal-speed-draft-{build,test}.log、build/gimbal-speed-draft-qmllint-direct.{log,json}、build/gimbal-speed-draft-smoke.{json,err,out}。沿用相邻本地源码覆盖，不更新远端依赖锁；未运行 Linux/ARM 或实物验证，未更新独立 simonly 交付，仅本地提交，不推送。

## 2026-11-17：占用者名称改为标准字符串（用户定）

DeviceBase::holder 返回 std::optional<std::string>，DeviceLock 的唯一名称和 LockRequest 统一为 UTF-8 标准字符串，删除 RunBase/DeviceCoro 对 QString 的直接依赖。既有 qmlHolder 在 Qt 属性边界转为 QString/QVariant；TaskBase 仅在构造锁请求时转换现有任务显示名，DAQ 测试采集直接传标准字符串，虚拟卡日志删除 toStdString。锁身份、通知、重试、取消、发送及关闭链保持，不新增状态或转发。

- Windows/MSVC Release：DeviceCore 公开头与 CTest 2/2（0.03 秒）、FamilyCore 公开头与 CTest 15/15（6.81 秒）、RayshiningDevice 公开头与 CTest 9/9（21.80 秒）、TCM232Device 公开头与 CTest 1/1（8.11 秒）、SimCardDevice 公开头与 CTest 4/4（7.56 秒）通过。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；生命周期探针构建与 CTest 8/8（91.10 秒）通过。针对性检查覆盖锁名独立所有权、复用移后请求不改变令牌、共享锁的局部释放与最终销毁，并由真实 QML 验证中文 UTF-8、未占用 undefined 与已占用空字符串的区别。最终构建日志无 C++ 编译或链接警告、错误。
- 16 项 CMake 配置的 qmllint 全部退出 0；46 条既有诊断与 onstream-span 基线逐条一致，无新增诊断。8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线相同，只终止本次测试进程。

验证过程：激光器和温控初次 CTest 因运行库搜索路径缺失报 0xc0000135，给测试进程补齐现有 Qt/libserialport/Npcap 路径后重新执行。温控随后有一次既有 burst interval（至少 75 ms）断言失败，单独复跑 1/1 通过；未据此确认原因或声称消除了间隔波动，本轮没有修改发送定时器或放宽断言。

证据：DeviceCore/build-batchspan、FamilyCore/build-core、RayshiningDevice/build-rxspan、TCM232Device/build、SimCardDevice/build-params 下 holder-string-{build,test}.log；温控首次间隔失败保存在 holder-string-test-first.log。本库 build/holder-string-build.log、build/virtual-lifecycle/holder-string-{build,test}.log、build/holder-string-qmllint-direct.{log,json}、build/holder-string-smoke.{json,err,out}。沿用相邻本地源码覆盖，远端依赖锁及此前待办不动；未运行 Linux/ARM 或实物验证，仅本地提交，不推送。

## 2026-11-17：onStream 与 onData 统一只读 span（用户定）

Device::onStream 输入改为 std::span<const unsigned char>，onData 原样转交视图，删除本层 QByteArray::fromRawData 和包含。DAQ/GMB 族实现同步适配；Collector 的 Qt 进料和型号 decodeStream 暂留，在族入口局部借用原字节。有效范围覆盖整个同步 onStream/feed 链，跨包留存由型号写入自有收集区；GMB 只排队解析后的位形和时刻。返回类型、判空、完成 CAS、消费顺序、看门狗、重连和关闭保持，无新增状态。

- Windows/MSVC Release：DeviceCore 公开头与 CTest 2/2（0.03 秒）、FamilyCore 公开头与 CTest 15/15（6.90 秒）通过。processing_contract 新增二进制输入原地址、完整长度、NUL 和高位字节检查，确认 Handle → Device → DAQ Collector 同步路径不复制原字节。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；生命周期探针完成独立构建及 CTest 8/8（90.37 秒）。探针 onStream 同步使用 span，需交主线程后读取的测试帧显式取得字节所有权。上述构建日志无 C++ 编译或链接警告、错误。
- 按现有 CMake 响应文件和工作目录执行 16 项 qmllint，均退出 0；46 条既有诊断与 collector-vector 基线逐条一致，无新增诊断。
- 8 秒离屏冒烟存活，无新增 stderr，仍为原 37 字节字体提示；只终止本次测试进程，不作为自然退出或实物测试。

证据：DeviceCore/build-batchspan、FamilyCore/build-core 的 onstream-span-{build,test}.log；本库 build/onstream-span-build.log、build/virtual-lifecycle/onstream-span-{build,test}.log、build/onstream-span-qmllint-direct.{log,json}、build/onstream-span-smoke.{json,err,out}。继续使用本地相邻源码覆盖，不改远端依赖锁；此前待办保持。本轮未运行 Linux/ARM 或设备实测，仅本地提交，不推送。

## 2026-11-17：Collector 命令集合统一为 vector（用户定）

Collector::buildStart/buildStop、型号 stopCommands、GMB 标签与集合工厂统一按值返回 std::vector<std::vector<unsigned char>>。Device::launch/teardown 直接同步发送返回集合，删除剩余两处 Qt 批次转换；铭辰、亚安及仿真转台删除上一轮官邸中的集合转换。单条 Qt 编码器保持，必要的转换只在型号集合工厂出口进行。GMB 原不可变缓存保留，构造时移动、值返回复制；新增验证确认调用方修改返回字节不影响缓存。看门狗先发后启停、重试、取消、发送顺序和空批次保持，没有新状态或包装层。

- Windows/MSVC Release：DeviceCore 公开头与 CTest 2/2（0.02 秒）、FamilyCore 公开头与 CTest 15/15（6.65 秒）通过。
- 七个型号独立 Release 构建与公开头编译通过：HfnlDevice 1/1（0.16 秒）、LidarQDevice 1/1（0.20 秒）、cdl5Device 3/3（2.75 秒）、SimCardDevice 4/4（7.66 秒）、McztDevice 1/1（0.13 秒）、SqafDevice 2/2（1.37 秒）、SimGimbalDevice 3/3（0.34 秒）。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；完整生命周期 CTest 8/8（91.00 秒），涵盖启动、重试、替换、撤单、任务序列、锁及等待器交接。上述全部构建日志无 C++ 编译或链接警告、错误。
- 按 CMake 配置的响应文件及工作目录执行全部 16 项 qmllint，均退出 0；46 条既有警告与上一轮逐条一致，没有新增诊断，不宣称全项目静态检查零警告。
- 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线一致；只终止本次测试进程，不作为自然退出或实物测试。

证据：DeviceCore/build-batchspan、FamilyCore/build-core 下 collector-vector-{build,test}.log；HfnlDevice/LidarQDevice 的 build-daq、cdl5Device 的 build-1109、SimCardDevice/McztDevice/SqafDevice/SimGimbalDevice 的 build-params 下 collector-vector-{configure,build,test}.log；本库 build/collector-vector-build.log、build/virtual-lifecycle/collector-vector-{build,test}.log、build/collector-vector-qmllint-direct.{log,json}、build/collector-vector-smoke.{json,err,out}。保留已标为历史原型的 tests/collector-data，当前行为由上述现行测试验证；不把旧原型当作通过项。

沿用相邻本地源码覆盖，未更新远端依赖锁；其他 DeviceCore 待办继续暂缓。本轮未运行 Linux/ARM、板端更新或设备实测；仅本地提交，暂不推送、不发 Release。

## 2026-11-17：Device 验锁发送直接接收 vector（用户定）

Device::send 改为 const std::vector<std::vector<unsigned char>>&，通过 canEngage 后直接调用 HandleT::send(commands)，删除此处批次分配和逐包转换。铭辰、亚安、仿真转台和国耀在现有 Qt 命令工厂出口适配；命令字节、原工厂和顺序不变，不增加兼容入口、转换包装或成员状态。Collector 的启动/重试、撤单接口和两处转换继续暂缓，其他两项 DeviceCore 待办未动。

- Windows/MSVC Release：DeviceCore 公开头编译和 CTest 2/2（0.02 秒）通过；HandleCore 既有 handle_core 回归 1/1（2.12 秒）通过，包含空批次、顺序、首败短路、Queued 及 onTX 收到原字节地址的检查。HandleCore 源码未改。
- 四个直接调用型号独立构建及公开头编译通过：McztDevice CTest 1/1（0.12 秒）、SqafDevice 2/2（1.29 秒）、SimGimbalDevice 3/3（0.30 秒）、LidarQDevice 1/1（0.19 秒）。沿用现有用例，不新增测试。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；上述构建日志无 C++ 编译或链接警告、错误。型号的本地 CMake 缓存补齐现行 FamilyCore 源码覆盖，未更新远端依赖锁。
- 依 CMake 生成的响应文件和工作目录执行全部 16 项 qmllint，全部退出 0；46 条静态警告与上一轮逐条一致，没有新增诊断，未宣称零警告。
- 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：DeviceCore/build-batchspan/device-send-{build,test}.log、HandleCore/build-virtual-all/device-send-test.log；McztDevice、SqafDevice、SimGimbalDevice 的 build-params/device-send-{configure,build,test}.log，LidarQDevice/build-daq/device-send-{configure,build,test}.log；本库 build/device-send-main-build.log、device-send-qmllint-direct.{log,json}、device-send-smoke.{json,err,out}。未执行 Linux/ARM、板端更新或设备实测；仅本地提交，暂不推送、不发 Release。

## 2026-11-17：DeviceBase 名称使用标准字符串（用户定）

DeviceBase 及 Device/Family 构造链的名称参数改为 const std::string&，displayName/subtitle 独立持有 const std::string，不保存调用方引用。具体型号的固定名称和动态规格使用 UTF-8 标准字符串；Qt MEMBER CONSTANT 属性保持直接读取。UICore 复用现有 QString 转换并登记匿名 std::string 类型，页面仅在既有 name/subtitle 绑定中显式 String(...)，不增加名称缓存或 getter。任务自身名称、锁令牌名称与 holder 不改；三项 DeviceCore 审查发现只记入待办，运行、重试、取消及关闭链未改。

- Windows/MSVC Release：DeviceCore 公开头编译及 CTest 2/2（0.03 秒）、FamilyCore 公开头编译及 CTest 15/15（6.72 秒）、UICore 构建及 CTest 4/4（2.15 秒）通过。针对性验证覆盖构造实参被覆盖/销毁后的名称所有权、空名称、中文/乘号、QML 属性读取与拼接、显式转换，以及既有跨线程日志所有权和双向 UI 转换。
- 主程序原 build Release 集成构建通过，原启动入口已重新链接；最终构建日志无编译或链接警告、错误。
- 按 CMake 生成的响应文件与工作目录执行全部 16 个模块的 qmllint，全部退出码为 0，未出现 std::string 类型或名称转换诊断。仍有 46 条其他静态警告（42 条后端对象到 QObject 的类型诊断、4 条 Qt.AlignTop 属性诊断），本轮未修复，也未据此宣称全项目静态检查零警告。聚合 all_qmllint 的嵌套构建未传 Release 配置、触发额外 Debug 构建，已停止本次聚合进程并改用上述生成参数直接检查。
- 最终 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线完全一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：DeviceCore/build-batchspan/name-string-{configure,build,test}.log、FamilyCore/build-core/name-string-{build,test}.log、UICore/build-logstring/name-string-{build,test}.log；本库 build/name-string-main-build-final.log、name-string-qmllint-direct.{log,json}、name-string-smoke.{json,err,out}。DeviceCore 本地构建缓存校正为实际使用的 LIDAR_HANDLECORE 源码覆盖键；FamilyCore 使用现行 build-core，未沿用迁名前的 build-params 缓存。沿用相邻源码覆盖，主程序远端固定提交未改；未运行 Linux/ARM 或设备实测。仅本地提交，暂不推送、不发 Release。

## 2026-11-17：资源阶段元类型声明去重（用户定）

HandleCore 删除 Q_DECLARE_METATYPE(HandleCore::ResourcePhase)，保留 Q_NAMESPACE / Q_ENUM_NS；枚举元类型由原 Q_ENUM_NS 提供。std::string 声明、UICore 的原枚举暴露和 UTF-8 转换不变。四阶段通知、收发、重连和关闭链保持，复查未发现新的实现问题。

- Windows/MSVC Release：HandleCore 增量构建、HandleBase 单头编译和 CTest 11/11（5.72 秒）通过，覆盖原枚举反射、跨线程通知及生命周期测试。
- UICore 增量构建和 CTest 4/4（2.41 秒）通过；Basic / FluentWinUI3 两种样式的 QML 测试各 25/25，包含资源枚举与旧通知回读；UTF-8 排队所有权和 QML 双向转换通过。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；上述构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线完全一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/phase-metatype-{build,test}.log、UICore/build-logstring/phase-metatype-{build,test}.log；本库 build/phase-metatype-main-build.log、phase-metatype-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定提交不变；未重复 qmllint、Linux/ARM 或设备实测。HandleCore 本地提交 d4bfc2f；暂不推送、不发 Release。

## 2026-11-17：Handle 基类析构默认化（用户定）

HandleCore 的 Handle 析构改为 protected virtual 默认实现，删除重复 wait。末端设备仍在析构首句接续预析构链，由 Device 调用 Handle::close；Bridge 仍在拆除两端前关闭回调源。停止、等待和令牌清理归 close，发送、重连及 onData 同步借用不变。修改后复查未发现新的接口或生命周期问题。

- Windows/MSVC Release：HandleCore 增量构建、HandleBase 单头编译和 CTest 11/11（5.76 秒）通过。新增受控验证分别通过具体类型和 QObject 基类指针销毁末端，确认在途回调退出早于依赖销毁、连接恰好释放一次；析构访问范围和虚析构断言通过。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；库及主程序构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线完全一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/default-destructor-{build,test}.log；本库 build/default-destructor-main-build.log、default-destructor-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定提交不变；未重复完整 Device 生命周期专项、qmllint、Linux/ARM 或设备实测。HandleCore 本地提交 63d25e0；暂不推送、不发 Release。

## 2026-11-17：连接观察口 noexcept 对齐（用户定）

HandleCore 的 Handle::isOpen 补 noexcept，增加 const 对象调用的编译期断言，现行说明补清瞬时观察、不保活及不保证随后发送成功的边界。原子弱份额、连接发布/撤销、发送、重连和关闭实现不变。复查 isOpen 及下一项单包 send 未发现需要继续修改的实现问题；未修改 send。

- Windows/MSVC Release：HandleCore 增量构建及 CTest 11/11（6.07 秒）通过，包含既有连接份额保留、关闭重开、TX 拥有字节和三种发送裁决验证。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；库及主程序构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 与既有 37 字节字体提示基线完全一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/isopen-noexcept-{build,test}.log；本库 build/isopen-noexcept-main-build.log、isopen-noexcept-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定提交不变；未重复 qmllint、Linux/ARM 或设备实测。HandleCore 本地提交 1ee9644；暂不推送、不发 Release。

## 2026-11-17：删除通用 Reject 回包裁决（用户定）

HandleCore 删除无生产用户的 RXRuling::Reject、基类专属字节复制/排队分支和 QMetaObject 包含。核心与串口探针只删除对应测试，保留 Decode/Drop、三种 TX 裁决、发送失败短路、重连和关闭等有效用例；清理随之失去用户的串口并发写计数器，保留发送记录与其他测试使用的 writesStarted。PcapHandle 及其全部专项测试源码未改。ResourcePhase 总注释与既有关闭前同步通知契约一致，验证说明改为两种 RX、三种 TX；现行说明同步，带日期的历史记录保留。

- Windows/MSVC Release：HandleCore 增量构建及 CTest 11/11（6.18 秒）通过，包含未改动的 Pcap ARP 字节所有权、原连接保活、跨重连投递和析构取消验证；既有公共 Pcap 头独立编译通过。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；库及主程序构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致；仅终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/remove-reject-{build,test}.log；本库 build/remove-reject-main-build.log、remove-reject-smoke.{json,err,out}。沿用本地依赖源码覆盖，远端固定提交不变；未重复 qmllint、Linux/ARM 或设备实测。HandleCore 本地提交 6831e8e；暂不推送、不发 Release。

## 2026-11-17：关闭前同步收尾与温控迟到通知（用户定）

HandleCore 保留主线程检查及 AboutToRelease → 停止门释放 → connBreak → wait 的既有顺序，纠正通知时资源可用的边界说明。打开中或重连间隙主动关闭仍通知，Device 不分辨底层重连阶段，运行逻辑未改。温控停表和整队清理仅响应 AboutToRelease，删除 Released 清理分支；待发字节仍自有，连接改为弱份额，发送时跳过已释放连接的旧命令，自动重连不跨连接重放。未增加状态、编号或第二条清理链，75 ms 间隔及每秒查询保持。

- 回归先在旧实现复现迟到 Released 取消新连接冷却。修改后验证立即关闭重开、旧通知到达前后排入新命令、新队列不丢失且冷却不少于 75 ms，以及自动重连中旧端口释放、旧命令不重放。
- Windows/MSVC Release：HandleCore 增量构建及 CTest 11/11（6.24 秒）、TCM232Device 完整 Device/QML 增量构建及 CTest 1/1（8.13 秒）通过。HandleCore 同时核对打开中和重连等待中关闭仍在主线程通知；既有测试验证正常连接通知内可发收尾命令，通知先于促断。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；三份构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 为原有 37 字节字体提示，与基线一致；仅终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/close-phase-{build,test}.log；TCM232Device/build/close-phase-{before-build,before-test,build,test}.log；本库 build/close-phase-main-build.log、close-phase-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定依赖不变；未重复 qmllint、Linux/ARM 或设备收发实测。仅本地提交，暂不推送、不发 Release。

## 2026-11-17：波特率统一使用整数构参（用户定）

HandleCore 删除 BaudRate；亚安 SqafConfig::baudRate 改为 constexpr int 9600 并直接构参，温控直接填写 57600。删除两处枚举转整数的中转及旧说明。其他枚举、三个 toString、SerialParams 参数语义及比较、文字输出与发送/重连/关闭保持；不增加兼容入口或状态。

- Windows/MSVC Release：HandleCore 增量构建及 CTest 11/11（6.25 秒）、SqafDevice build-params 增量构建及 CTest 2/2（1.29 秒）、TCM232Device 完整 Device/QML 增量构建及 CTest 1/1（6.56 秒）通过。复用既有测试，不新增测试。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接。四份构建日志均无编译/链接警告或错误。
- 8 秒离屏冒烟存活，stderr 为原有 37 字节字体提示，与基线一致；只终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/baudrate-{build,test}.log、SqafDevice/build-params/baudrate-{build,test}.log、TCM232Device/build/baudrate-{build,test}.log；本库 build/baudrate-main-build.log、baudrate-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定依赖不变；未重复 qmllint、Linux/ARM 或设备收发实测。仅本地提交，暂不推送、不发 Release。

## 2026-11-17：删除串口枚举项的无用比较（用户定）

HandleCore 删除 SerialPortInfo::operator==，纠正现行身份比较说明。枚举项仍持有名称和描述；SerialParams 默认比较端口名及全部线路/写超时设置。字段、枚举、发送、重连及关闭逻辑不变，不增加替代接口或状态。

- Windows/MSVC：HandleCore Release 增量构建及既有 CTest 11/11（6.23 秒）通过，包含枚举所有权、异常释放及串口生命周期回归。
- 主程序原 build Release 增量构建通过，原启动入口已重新链接；库及主程序构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致；仅终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/serial-info-{build,test}.log；本库 build/serial-info-main-build.log、serial-info-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定依赖不变。本轮未重复 qmllint、Linux/ARM 或设备收发实测；仅本地提交，暂不推送、不发 Release。

## 2026-11-17：串口枚举列表的异常释放（用户定）

HandleCore 的 availablePorts 成功枚举后立即用局部 unique_ptr 管理列表，删除末尾手动释放；结果使用 emplace_back 就地构造。字符串/vector 分配失败时仍释放枚举资源并传播异常；枚举顺序、原始文字编码、空字段/空列表及枚举失败语义保持，发送、重连和关闭逻辑不变，不新增成员状态。

- 分配异常验证先在旧实现复现泄漏（1 份列表、3 个端口结构、4 份字段字符串未释放）；修复后实测全部 7 个结果分配点逐个注入异常均正确释放，另覆盖顺序、原始字节、字符串所有权和空/失败路径。
- Windows/MSVC：HandleCore Release 增量构建及 CTest 11/11（6.23 秒）通过；新验证首先包含 SerialPort.h，按 /W4 /WX 编译。主程序原 build Release 增量构建和 LiDAR_DataACQ_qmllint 通过，原启动入口已重新链接，构建和检查日志无警告、错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致；仅终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/serial-ports-{before-build,before-test,build,test}.log；本库 build/serial-ports-{main-build,qmllint}.log、serial-ports-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定依赖不变。本轮未重复 Linux/ARM 或设备收发实测；仅本地提交，暂不推送、不发 Release。

## 2026-11-17：串口接收回调保留具体类型（用户定）

HandleCore 的 SerialConn::loop 改为 const auto& deliver，删除关联 conn 的 lambda 到第二层 std::function 的转换。基类 sink 签名和引用捕获 lambda 保持；不新增成员状态，接收分块、字节借用、发送、重连和关闭逻辑不变。接口与生命周期说明同步于 HandleCore/docs/reference.md。

- Windows/MSVC：HandleCore Release 增量构建通过，既有 CTest 10/10（6.22 秒）通过，包含分块、短尾块、时间戳、重连和同步关闭回归。
- 主程序原 build Release 增量构建通过，原入口 build/Release/LiDAR_DataACQ.exe 已重新链接；库与主程序构建日志无编译或链接警告、错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致。只终止本次冒烟进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all/serial-deliver-{build,test}.log；本库 build/serial-deliver-main-build.log、serial-deliver-smoke.{json,err,out}。沿用相邻源码覆盖，远端固定依赖不变。此次为回调转发整理，未重复 qmllint、Linux/ARM 或实物验证；仅本地提交，暂不推送、不发 Release。

## 2026-11-17：串口协议重置只清接收状态（用户定）

激光器 connOpen 删除 body_.clear()，保留半帧 bytes_ 重置；温控器 connOpen 删除 complete_.clear()，保留 body_ 和 discarding_ 重置。两份结果缓冲仅供同步交付，下次有效结果先完整覆盖或交换替换再交付。允许旧结果缓冲保留至后续更新或析构，借用契约不延长；发送、75 ms 间隔、重连和关闭链不变。

- 激光器串口验证覆盖旧半帧断链、重连后坏 CRC、先短后长主体，以及显式重开后的短帧；核对完整结果序列，不混入旧尾部或坏帧。Windows Release 增量构建、公开头独立编译及 CTest 9/9（19.69 秒）通过。
- 温控器验证覆盖旧结果保留、旧半帧重连、空行/坏校验不重交、短长结果替换，以及超长行丢弃状态在重连后重置；新连接无需先发 CR。Windows 完整 Device/QML Release 构建、Tcm232Handle.h 单头 /W4 /WX 编译及综合 CTest 1/1（6.54 秒）通过。
- Linux/GCC BridgeCore Release 增量构建及 CTest 4/4（3.34 秒）通过；运行于 ArchHFNL:~/ontx-raii-20261117，未重复 Linux 两官邸独立测试，未部署 ARM 或更新板端。
- 主程序原 build Release 增量构建与 LiDAR_DataACQ_qmllint 通过，原启动入口已重新链接；构建和 QML 检查无新增诊断。8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致，仅终止本次测试进程。

证据：RayshiningDevice/build-rxspan/rx-result-reset-{build,test}.log；TCM232Device/build/rx-result-reset-{build,test}.log、rx-result-reset-header-{configure,build}.log；本库 build/rx-result-reset-{main-build,qmllint}.log、rx-result-reset-BridgeCore-{build,test}.log 和 rx-result-reset-smoke.json。继续相邻源码覆盖，远端固定依赖不变。仅本地提交，不推送、不发 Release，未操作实物。

## 2026-11-17：SerialConn 资源交接与析构（用户定）

HandleCore 的 SerialConn 创建时用局部 unique_ptr 保管端口结构，构造成功后交接；共享控制块分配失败由既有删除器回收。关闭/释放归入私有析构，static close 仅 delete；局部 conn 不加 const，失败直接返回空、成功直接返回 conn。没有新增状态，发送、重连和同步关闭不变。

- 针对性验证先在旧代码上复现连接对象分配失败时 livePorts=1；修改后分别注入连接对象及共享控制块分配失败，端口无泄漏。共享连接最后一份释放前不关闭，最后一份恰好关闭/释放一次；外部不可直接析构的编译断言通过。原有打开/配置失败、短写、重连和回调期间关闭测试仍通过。
- Windows/MSVC：HandleCore Release 增量构建通过，CTest 10/10（6.22 秒）。主程序原 build Release 增量构建、LiDAR_DataACQ_qmllint 通过，原启动入口已重新链接。
- Linux/GCC：HandleCore Release 构建及 CTest 10/10（5.36 秒），BridgeCore Release 构建及 CTest 4/4（3.22 秒）；仅在 ArchHFNL 的既有验证目录执行，没有更新板端。
- 各构建和 QML 检查未发现编译、链接或检查警告；8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致。只终止本次冒烟进程，不作为自然退出验证。

证据：HandleCore/build-virtual-all/serial-raii-{before-build,before-test,build,test}.log；本库 build/serial-raii-{main-build,qmllint}.log、serial-raii-{HandleCore,BridgeCore}-{build,test}.log 和 serial-raii-smoke.json。继续相邻源码覆盖，远端固定版本不变。本轮仅本地提交，不推送、不发 Release；未测试 ARM 或操作实物。

## 2026-11-17：串口连接参数直接保存端口名（用户定）

SerialParams 直接持有 std::string portName，删除 SerialPortInfo 成员；三个型号的构参入口只收端口名，官邸在枚举/Qt 输入边界提取或转换，Bridge CLI 不再临时构造枚举对象。SerialPortInfo 的名称、描述展示与身份比较保持，原始端口字节不重新编码；默认比较继续覆盖全部实际线路和写超时设置。发送、温控 75 ms 队列、重连及关闭链均未改。

- Windows/MSVC Release 增量构建：HandleCore、亚安、激光、温控独立构建及其公开头编译通过；CTest 分别 9/9、2/2、9/9、1/1，主程序串口专项 1/1，共 22/22。测试保留非 UTF-8 端口身份、自定义波特率、流控、写超时、短写、重连与同步关闭，并在固定规格断言中核对端口名。
- Linux/GCC Release 增量构建：HandleCore 9/9，BridgeCore 4/4，共 13/13；桥接器覆盖串口、DMA、CLI 与进程生命周期。验证目录为 ArchHFNL:~/ontx-raii-20261117，未更新 ARM 或板端。
- 主程序原 build Release 与 LiDAR_DataACQ_qmllint 通过，原启动入口的可执行文件已重新链接。各构建日志未发现 C++ 编译、链接或 QML 检查警告。
- 8 秒离屏冒烟存活，stderr 为原有 37 字节字体提示，与基线完全一致；仅终止本次测试进程，不作为自然退出或实物验证。

证据：HandleCore/build-virtual-all、SqafDevice/build-params、RayshiningDevice/build-rxspan、TCM232Device/build 的 serial-params-{build,test}.log；本库 build/serial-params-{main-build,qmllint,pelco-build,pelco-test}.log、serial-params-{HandleCore,BridgeCore}-{build,test}.log 和 serial-params-smoke.json。

各库分别完成本地提交，继续相邻源码覆盖；远端固定版本不变。本轮不推送、不发 Release，未操作实物。

## 2026-11-17：Windows 网卡枚举缓冲省去清零（用户定）

HandleCore 的 availableInterfaces 仅将 Windows 缓冲分配改为 make_unique_for_overwrite<BYTE[]>，仅在系统调用成功后读取字段；初始容量、地址列表标志、扩容重试、筛选、文字转换和资源释放保持。Linux 及现有收发、ARP、重连、关闭逻辑不变。

- Windows/MSVC：HandleCore Release 增量构建、公开头独立编译通过；CTest 9/9 通过（6.08 秒）。实际系统仍枚举到 2 张接口，2 张接口的非 ASCII 名称/描述对照通过；原协议和生命周期回归通过。
- 主程序原 build Release 增量构建及 LiDAR_DataACQ_qmllint 通过，无编译、链接或 QML 检查警告；原入口 build/Release/LiDAR_DataACQ.exe 已重新链接。
- 8 秒离屏冒烟存活，stderr 仍为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：相邻 HandleCore/build-virtual-all/interfaces-overwrite-{build,test}.log，以及本库 build/interfaces-overwrite-main-build.log、interfaces-overwrite-qmllint.log、interfaces-overwrite-smoke.json。

HandleCore 本地提交 9f2e1e2；继续原 build 的相邻源码覆盖，远端固定依赖未改。本轮未重复 Linux/ARM 或设备收发实测，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：Windows 网卡枚举取数精简（用户定）

HandleCore 的 availableInterfaces 预分配 15000 字节局部缓冲，溢出时按系统返回大小重新分配并重试；跳过未使用的单播、任播、组播和 DNS 地址列表。筛选、UTF-8 转换和资源释放保持，Linux 枚举及收发、ARP、重连、关闭不变。

- Windows/MSVC：HandleCore Release 增量构建、公开头独立编译通过；CTest 9/9 通过（6.19 秒）。真实 Npcap 枚举到 2 张接口，与系统元信息独立对照，2 张接口的非 ASCII 名称/描述均通过 UTF-8 验证；原协议和生命周期回归通过。
- 主程序原 build Release 增量构建及 LiDAR_DataACQ_qmllint 通过；原入口 build/Release/LiDAR_DataACQ.exe 已重新链接，库及主程序编译/链接、QML 检查无警告或错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：相邻 HandleCore/build-virtual-all/interfaces-metadata-{build,test}.log，以及本库 build/interfaces-metadata-main-build.log、interfaces-metadata-qmllint.log、interfaces-metadata-smoke.json。

HandleCore 本地提交 b4d0449；原 build 继续使用相邻源码覆盖，远端固定依赖未改。本轮未重复 Linux/ARM 或设备收发实测，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：删除重复的 IPv4 EtherType 判断（用户定）

HandleCore 的 buildFilter 删除 UDP 分支开头重复的 ether[12:2] = 0x0800，保留 ip src host / ip dst host 提供 IPv4 类型与地址限定。固定偏移、四元组方向、IHL 和分片掩码、ARP 条件保持；接收截取上限、收发、ARP 暂存、重连和关闭不变。

- Windows/MSVC：HandleCore Release 增量构建、公开头独立编译通过；CTest 9/9 通过（6.11 秒）。复用真实 Npcap 离线四元组、协议编号、IPv6、DF、保留位、分片、ARP、VLAN、IP 选项及原有生命周期测试。
- 主程序原 build Release 增量构建通过，原入口 build/Release/LiDAR_DataACQ.exe 已重新链接；库和主程序编译/链接无警告或错误。
- 8 秒离屏冒烟存活，stderr 仍为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：相邻 HandleCore/build-virtual-all/filter-ethertype-{build,test}.log，以及本库 build/filter-ethertype-main-build.log、filter-ethertype-smoke.json。

HandleCore 本地提交 fee9403；继续原 build 的相邻源码覆盖，远端固定依赖未改。本轮未重复 qmllint、Linux/ARM 或实物验证，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：IPv4 地址过滤限定与逐项验证（用户定）

HandleCore 的 buildFilter 在 UDP 分支使用 ip src host / ip dst host，避免裸 host 隐含其他协议匹配。四元组方向、固定偏移、IHL 与分片掩码、ARP 条件不变；接收截取上限、实际收发、ARP 暂存、重连和关闭保持。

- Windows/MSVC：HandleCore Release 增量构建、公开头独立编译通过；CTest 9/9 通过（6.23 秒）。真实 Npcap 离线过滤新增四元组各项独立拒绝、DF 清零允许、保留位拒绝、256 个 IPv4 Protocol 编号仅允许 UDP、有效 IPv6 UDP 拒绝，原有 ARP/VLAN/选项/分片及生命周期回归保持通过。
- 主程序原 build Release 增量构建通过，原入口 build/Release/LiDAR_DataACQ.exe 已重新链接；库及主程序编译/链接无警告或错误。
- 8 秒离屏冒烟存活，stderr 仍为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：相邻 HandleCore/build-virtual-all/filter-ip-host-{build,test}.log，以及本库 build/filter-ip-host-main-build.log、filter-ip-host-smoke.json。

HandleCore 本地提交 6bc2396；继续原 build 的相邻源码覆盖，远端固定依赖未改。本轮未重复 qmllint、Linux/ARM 或实物验证，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：ARP 探测失败后的暂存说明与测试（用户定）

HandleCore 纠正 MAC 未知时 send 的返回值说明，并补充 failedArpProbeRetainsPayload 回归：ARP 探测发送失败返回 false，但已经暂存的载荷不回滚；调用方字节销毁后，收到有效应答仍由所属线程使用原连接补发原始 UDP。生产收发、ARP、重连、关闭及接收截取上限均未修改。

- Windows/MSVC：HandleCore Release 增量构建（含公开头独立编译目标）通过，CTest 9/9 通过（6.22 秒），包含新增失败路径及原有所有权、顺序、溢出、重连和关闭回归。
- 主程序原 build Release 增量构建通过，原入口 build/Release/LiDAR_DataACQ.exe 已重新链接；库和主程序编译/链接无警告或错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：相邻 HandleCore/build-virtual-all/arp-probe-failure-{build,test}.log，以及本库 build/arp-probe-failure-main-build.log、arp-probe-failure-smoke.json。

HandleCore 本地提交 822bcc3；主程序继续使用原 build 的相邻源码覆盖，远端依赖版本未改。本轮只有测试和说明变更，未重复 qmllint、Linux/ARM 或实物验证，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：Pcap 接收回调简化（用户定）

PcapHandle::connLoop 的 feed 保留具体 lambda，无捕获 C 回调按实际类型取回并同步调用，删除第二层 std::function 和原静态 onPacket。基类 sink 签名不变，不新增成员状态；接收 span 借用、截断拒收、内核时间戳、接收截取上限、收发、ARP、重连及关闭逻辑保持。

- Windows/MSVC：HandleCore Release 增量构建、公开头编译和 CTest 9/9 通过（6.10 秒）。复用现有 UDP/RxTime、截断包、回调后缓冲覆盖、排队 ARP 字节所有权/原连接保活及在途回调关闭回归。
- 主程序原 build Release 增量构建通过，原 build/Release/LiDAR_DataACQ.exe 已更新，启动脚本不变。库及主程序编译/链接无警告或错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：build/pcap-loop-lambda-handle-{build,test}.log、pcap-loop-lambda-main-build.log、loop-lambda-smoke.json。

HandleCore 本地提交 a4c519a；继续原 build 的相邻源码覆盖，远端固定依赖未改。本轮未重复 qmllint、Linux/ARM、其他设备完整专项或实物验证，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：过滤器安装返回路径（用户定）

PcapHandle::connOpen 在安装过滤器后仍先释放 BPF 程序；失败记录日志并直接返回空连接，成功直接返回 conn，删除重复判断和条件表达式中的共享份额复制。参数校验、资源交接、接收截取上限、收发、ARP、重连和关闭逻辑保持。

- Windows/MSVC：HandleCore Release 增量构建、公开头编译和 CTest 9/9 通过（5.69 秒），包含过滤器编译/安装失败释放、四阶段分配失败、ARP 及关闭重连回归。编译/链接无警告或错误。
- 主程序原 build Release 增量构建通过，原 build/Release/LiDAR_DataACQ.exe 已更新，启动脚本不变；LiDAR_DataACQ_qmllint 通过，无警告或错误。
- 8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与原基线完全一致，无新增输出；仅终止本次测试进程。

证据：build/pcap-open-return-handle-{build,test}.log、pcap-open-return-main-build.log、pcap-open-return-qmllint.log、open-return-smoke.json。

HandleCore 本地提交 5f81d65；继续原 build 的相邻源码覆盖，远端固定依赖未改。本轮未重复 Linux/ARM、其他设备完整专项或实物验证，未更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：PcapConn 固定身份与析构释放（用户定）

PcapConn 显式禁止复制/移动构造和赋值，构造从非空 pcap 句柄及连接参数建立参数快照与 MAC 种子。按用户补充，pcap_close 移入 private 析构，static close 保留为 shared_ptr 删除器但只执行 delete；最后一个份额释放时才销毁对象。临时 unique_ptr 保护构造失败、构造成功后 release/shared_ptr 交接和控制块失败清理均保持，不新增缓存或关闭链。

- 编译期断言：用 new 表达式单独验证复制/移动构造不可用，避免私有析构掩盖构造能力；复制/移动赋值与外部析构不可用，正常堆构造可用。
- Windows/MSVC 与 Linux/GCC：HandleCore Release 增量构建、公开头编译和 CTest 各 9/9 通过（5.71 / 5.35 秒）。四阶段分配失败释放，以及旧连接在关闭/重连后的排队保活、执行完毕释放和 Handle 销毁撤销队列的既有回归保持通过。
- 主程序原 build Release 增量构建通过，原入口可执行文件已更新。8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线一致，无新增异常；仅终止本次测试进程。
- 主程序、激光器与温控三个 qmllint 目标返回 0，无 Warning/Error；保留 unused-imports 信息提示。最终 C++ 编译/链接无警告或错误。

证据：build/pcap-vector-conn-handle-{build,test}.log、pcap-vector-conn-main-build.log、conn-linux-HandleCore-{build,test}.log、conn-*_qmllint.log、conn-smoke.json。Linux 使用 ArchHFNL:~/ontx-raii-20261117/build-HandleCore。

HandleCore 本地提交 84665c0；继续相邻源码覆盖，远端固定依赖未改。接收截取上限、收发、ARP、重连和关闭语义保持。未重复其他设备完整专项，未操作实物或更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：Pcap 内核缓冲与表单校验边界（用户定）

PcapHandle::connOpen 在创建 pcap 资源前统一拒绝非正 kernelBufferBytes，记录范围错误并走原连接失败路径；正值原样传给底层。不新增缓存或官邸重复检查，接收截取上限及收发、ARP、重连和关闭机制保持。PcapForm 注释明确只校验网卡下标、地址文本和端口；读取策略交给 Handle，本层解析失败与后续异步打开失败分开表述。

- 新增受控边界验证：INT_MIN、-1、0 字节均拒绝，不创建 pcap、不发包且各记录一次范围错误；1 和 INT_MAX 字节原值传入 pcap_set_buffer_size，正常关闭，并验证同一 Handle 在失败后可重启。测试只记录缓冲请求值，不申请相应大小的真实内核内存，也不保证实际平台能接受全部正值。
- Windows/MSVC 与 Linux/GCC：HandleCore Release 增量构建、公开头编译和 CTest 各 9/9 通过（6.16 / 5.35 秒）；原超时边界、ARP、收发、资源交接、重连和关闭回归通过，编译/链接无警告或错误。
- 原 build 主程序 Release 增量构建通过，公共表单实际消费方已编译，原入口可执行文件已更新。8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线一致，无新增输出；仅终止本次测试进程。
- 主程序、激光器与温控三个 qmllint 目标返回 0，无 Warning/Error；保留 unused-imports 信息提示。FamilyCore 本轮仅注释与说明变化，未重复族算法专项。

证据：build/pcap-vector-buffer-handle-{build,test}.log、pcap-vector-buffer-main-build.log、buffer-linux-HandleCore-{build,test}.log、buffer-*_qmllint.log、buffer-smoke.json。Linux 使用 ArchHFNL:~/ontx-raii-20261117/build-HandleCore。

本地依赖提交：HandleCore 2847adf、FamilyCore 8a5b6b3。继续相邻源码覆盖，远端固定依赖未改；未操作实物、更新板端、推送或发布 Release。

## 2026-11-17：Pcap 读取超时范围（用户定）

PcapHandle::connOpen 在创建 pcap 资源和转为 int 前统一检查 readTimeout 为 1～INT_MAX 毫秒，非法值记录范围错误并按原连接失败路径退出。不新增缓存或官邸重复校验；open 的 true 仍只表示异步请求已接受。接收截取上限、收发、ARP、重连和关闭机制保持。

- 新增受控边界验证：-1、0、INT_MAX+1 毫秒均拒绝，不创建 pcap、不发包；1 和 INT_MAX 毫秒原值传入 pcap_set_timeout，并正常关闭。同一 Handle 在失败后可重启。最大值只在受控 pcap 中测试，不代表真实硬件等待/关闭延迟验证。
- Windows/MSVC 与 Linux/GCC：HandleCore Release 增量构建、公开头编译和 CTest 各 9/9 通过（6.11 / 5.36 秒）；既有 ARP、收发、资源交接、重连和关闭回归通过。编译/链接无警告或错误。
- 原 build 主程序 Release 增量构建通过，原入口可执行文件已更新。8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线一致，无新增输出；仅终止本次测试进程。
- 主程序、激光器、温控三个 qmllint 目标返回 0，无 Warning/Error；保留 unused-imports 信息提示。

证据：build/pcap-vector-timeout-handle-{build,test}.log、pcap-vector-timeout-main-build.log、timeout-linux-HandleCore-{build,test}.log、timeout-*_qmllint.log、timeout-smoke.json。Linux 使用 ArchHFNL:~/ontx-raii-20261117/build-HandleCore。

HandleCore 本地提交 919a16b；继续相邻源码覆盖，远端固定依赖未改。本轮未重复其他设备完整专项，未操作实物或更新板端；仅本地提交，不推送、不发 Release。

## 2026-11-17：PcapParams 连接字段与本机 MAC 比较（用户定）

PcapParams 的 host 拆成 std::string pcapDeviceName 与地址值 hostMAC，不再携带网卡显示名称/描述。本机 MAC 参与默认比较；同一网卡标识仅修改本机 MAC 也会进入既有换参关闭/重开路径。NetworkInterfaceInfo 自身仍按标识比较身份；显示列表、枚举缓存与下标校验保持。

PcapForm、激光/温控 UDP 官邸、Bridge CLI 与相关夹具已适配，未保留兼容成员或新增包装。Handle 的接受参数与 PcapConn 的原连接快照继续分开持有，学习 MAC 不回写种子；收发、ARP 队列、重连/关闭实现及 snaplen=65536 均保持。MAC/PcapParams 待办已结束，接收截取上限仍单独暂缓。

- Windows/MSVC Release 增量构建与 CTest：HandleCore 9/9、激光器 9/9、温控完整配置 1/1、CDL5 3/3、主程序生命周期 8/8，共 **30/30**。公开头编译包含在对应配置中。
- Linux/GCC Release 增量构建：HandleCore 9/9、CDL5 UDP+DMA 3/3、BridgeCore 4/4，共 **16/16**。Linux 使用 ArchHFNL:~/ontx-raii-20261117 的既有构建目录与本轮同步源码；未启用完整 CDL5 Device/QML，pipeline 专项未运行。
- 新增/适配验证：同参数拒绝重复启动；仅更改 hostMAC 关闭旧连接并在同网卡发出新源 MAC 报文；调用方草稿改变不影响已接受快照；表单标识/MAC 提取和自动重连继续使用原种子。分配失败探针由六处改为四处，覆盖连接对象、唯一长标识字符串、待发环与共享控制块，均正确释放 pcap。
- 原 build 主程序 Release 增量链接成功，原启动入口已更新。8 秒离屏冒烟存活，stderr 为既有 37 字节字体提示，与基线完全一致，无新增异常输出。
- 主程序、激光器、温控三个 qmllint 目标均返回 0，无 Warning/Error；温控仍有原 unused-imports 信息提示。两端最终 C++ 编译/链接无警告或错误；配置阶段可选 Qt 依赖提示未作为已消除项。

证据：build/pcap-vector-params-{handle,laser,tcm,cdl5,lifecycle}-{build,test}.log、pcap-vector-params-main-build.log、params-linux-{HandleCore,cdl5Device,BridgeCore}-{build,test}.log、params-*_qmllint.log、params-smoke.json。

依赖本地提交：HandleCore 492806b、FamilyCore b4807a7、RayshiningDevice 87f0378、TCM232Device cb998e4、cdl5Device 606f4cd、BridgeCore 53890e3。继续相邻源码覆盖，远端固定版本未改；未推送、未发 Release、未操作实物或更新板端。

## 2026-11-17：ARP vector 所有权测试与旧说明（用户定）

HandleCore 的 ownerArpLearning 直接发送 vector<unsigned char>，发送后原地覆盖调用方数组，随后处理已排队的 ARP 学习事件；断言补发保留入队时的字节和顺序。删除旧 QByteArray 适配及无效的 isDetached 断言。PcapHandle 仅纠正 default 注释，reference.md 纠正“旧解析器尚未迁移”的说明。

现有收发、ARP 队列、重连和关闭逻辑不变。接收截取长度与最大协议帧的差异按用户要求暂不处理，已记入 backlog；没有调整 snaplen 或接收范围。

- Windows/MSVC HandleCore Release 增量构建、公开头编译、CTest 9/9 通过（5.73 秒）。
- 原 build 主程序 Release 增量构建通过；8 秒离屏冒烟存活，stderr 37 字节，与原字体提示基线一致，无新增输出。
- 主程序、激光器与温控 qmllint 目标返回 0，无 Warning/Error；仍保留温控 unused-imports 信息提示。最终 C++ 编译/链接无警告或错误。
- 证据：build/pcap-vector-arp-owner-{build,test}.log、pcap-vector-arp-owner-main-build.log、arp-owner-qmllint.log、arp-owner-smoke.json。

HandleCore 本地提交 401180f；相邻源码覆盖联调，远端依赖锁保持。本轮未重复其他库完整专项、Linux、ARM 或硬件验证；没有推送或发 Release。

## 2026-11-17：onTX 只读引用与 Pcap 资源交接（用户定）

onTX 统一接受 const std::vector<unsigned char>&，同步适配 Pcap、Pelco-D、激光、温控、DMA、仿真卡与仿真转台七种生产 Handle 及测试替身。RX 继续借用 span，TXRuling 继续拥有编码结果。Pcap 已知 MAC 时不再复制输入主体；ARP 补发在所属线程复用一个局部 UDPHolder，逐条 make 更新编码后发送，最后清空待发环。异步入队仍取得字节所有权。

删除 PcapHandle 无用的构造继承、默认析构和 RX 重复 IPv4 判断；生产 BPF 的 IPv4 限定保持。pcap_create 成功结果先交 unique_ptr，连接对象及参数/待发环构造完成后再交带 close 删除器的 shared_ptr，共享控制块分配失败也会释放资源。不新增成员状态或异常恢复策略；收发、ARP 32 条队列及原连接保活、重连与关闭链不变。

- Windows Release：HandleCore 9/9、RayshiningDevice 9/9、TCM232Device 完整配置 1/1、cdl5Device 3/3、SqafDevice 2/2、SimCardDevice 独立 Handle 1/1、SimGimbalDevice 独立 Handle 2/2、FamilyCore 16/16、主程序生命周期 8/8，合计 **51/51**；公开头编译包含在对应目标。
- Linux Release：HandleCore 9/9、DeviceCore 2/2、cdl5Device UDP+DMA 3/3、BridgeCore 4/4，合计 **18/18**，C++ 编译/链接无警告或错误。仅 ArchHFNL 构建与受控验证，未更新 ARM 桥接器或操作硬件。
- 新增 Pcap 分配故障探针覆盖连接对象、三份字符串、待发环和 shared_ptr 控制块六处失败，确认原始资源释放；已知 MAC 路径没有输入大小的中转分配。ARP 两份不同长度的待发主体在调用方数组销毁后仍顺序补发。原校验和、单份最终连续缓冲、失败短路、Queued、溢出、旧连接寿命及停止重启检查保留。
- 生命周期探针补齐此前协议迁移后的 MAC 断言：全零值比较替代 isNull，文本预期采用新类型的小写冒号格式。生产地址格式/验参行为未再修改。
- 原 build 主程序 Release 增量构建通过，原启动入口已更新；8 秒离屏冒烟存活，无新增 stderr，仍与原 37 字节字体提示基线一致。
- 顺序执行主程序、激光器与温控的 qmllint 目标，返回 0，无 Warning/Error；温控保留 unused-imports 信息提示。最终 Windows C++ 编译/链接日志无警告或错误，配置阶段的可选依赖提示不计作已消除。

证据：build/pcap-vector-ontx-{raii,laser,tcm,cdl5,sqaf,simcard,simgimbal,family,lifecycle}-{build,test}.log、pcap-vector-ontx-main-build.log、ontx-linux-{HandleCore,DeviceCore,cdl5Device,BridgeCore}-{build,test}.log、ontx-qmllint.log、ontx-raii-smoke.json。Linux 工作目录 ArchHFNL:~/ontx-raii-20261117。

本地依赖提交：HandleCore 3ace9e7、SqafDevice be576b5、RayshiningDevice b3b0f82、TCM232Device e75e95c、cdl5Device b231697、SimCardDevice b1c77b5、SimGimbalDevice f6bfe6b、FamilyCore f2603f6。相邻源码覆盖联调，远端锁定版本保持；未推送、未发 Release、未更新板端。

## 2026-11-17：PcapInterfaces 过滤器与 PacketProtocol 生产迁移（用户定）

buildFilter 从 PcapHandle 移到 PcapInterfaces，返回 std::string；删除旧 PcapProtocol.h、Filter/match 谓词和构建引用。PcapHandle 使用 PacketProtocol 的分类、ARP 请求/应答和 UDP Holder/bodyView；接口枚举、PcapParams、FamilyCore 表单及激光/温控/桥接调用统一新 MAC/IPv4 值类型。旧协议未留兼容别名。

ARP 队列保持容量 32、满后覆盖最旧、学习后按顺序补发，改为 vector 持有主体；排队回复仍保活原连接。发送线程、重连和关闭链不变。生产过滤器限定 Ethernet/无选项/非分片 IPv4/UDP 与本机 ARP；新解析拒绝声明长度非法或截短包，TX 超过 65507 字节先拒绝。地址文本采用新框架严格规则，IPv4 前导零/空白和混用分隔符 MAC 不再接受。

- Windows Release：HandleCore CTest 8/8、RayshiningDevice 9/9、TCM232Device 完整配置 1/1、cdl5Device 3/3，共 21/21；独立头编译包含在对应目标中。
- Linux Release：HandleCore 8/8、DeviceCore 2/2、cdl5Device UDP+DMA 3/3、BridgeCore 4/4，共 17/17。桥接进程验证含 39 项检查；本轮 Linux 未启用 CDL5 的完整 Device/QML 流水线配置。
- 新增边界验证：真实 libpcap 离线 BPF 的四元组、ARP 目标、VLAN/选项/分片拒绝；固定 ARP 请求/应答字节样本；生产 Handle 的 65507/65508 主体边界、未知 MAC 时拒绝超限入队、截短/非法 UDP 长度拒绝。原 ARP 保活、顺序、溢出、故障与关闭测试保留。
- 主程序原 build 的 Release 集成构建通过，8 秒离屏冒烟存活，无新增 stderr，与原 37 字节字体提示基线一致。主程序、激光器、温控的 qmllint 目标返回 0。
- C++ 编译/链接无警告或错误；Qt 配置阶段保留可选 TaskTree/GuiPrivate 提示。第一次 qmllint 与增量构建重叠时，生成登记报告了 25 条 foreign/base 元信息查找告警；独立保留该日志，不记作零告警。最终顺序执行的主程序构建与 qmllint 日志无 Warning/Error，温控仍有 unused-imports 信息提示。

证据：build/pcap-vector-packet-{final,laser,tcm,cdl5}-{build,test}.log、pcap-vector-packet-app-final-build.log、pcap-migration-linux-*-{build,test}.log、pcap-migration-qmllint{,-final}.log、pcap-migration-smoke.json。Linux 工作目录 ArchHFNL:~/pcap-migration-20261117。

本地依赖提交：HandleCore b2fd549、FamilyCore 0cf8c8e、RayshiningDevice a6e1644、TCM232Device 10fa777、cdl5Device 7d4eccd、BridgeCore 902973f。

本轮使用相邻源码覆盖，没有改远端提交锁、没有推送或发 Release；未操作实物、ARM 或板端镜像。源码变更范围为 HandleCore、FamilyCore、RayshiningDevice、TCM232Device、cdl5Device 测试和 BridgeCore，主程序仅同步记录。

## 2026-11-15：网卡列表改用 std::vector（用户定）

availableInterfaces() 返回 std::vector<NetworkInterfaceInfo>，追加改用 push_back，PcapInterfaces.h 删除 QList 包含。FamilyCore 的 PcapForm、激光器及温控器直接缓存 const vector；先拒绝负下标，再按 size_t 比较和访问；空列表仍给默认下标 -1。Bridge 原有范围遍历直接兼容，无需修改。枚举顺序、筛选、缓存时机、原始标识和 UTF-8 显示边界、发送及重连关闭保持不变。

- Windows Release、公开头与 CTest：HandleCore 6/6、激光器 9/9、温控完整 QML 配置 1/1，共 16/16；原有真实枚举、Unicode、原始标识及非法下标验证保留并通过。
- Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15。两平台最终 C++ 编译/链接日志无警告。
- 原 build 主程序 Release 增量构建通过，原启动入口已更新；8 秒离屏冒烟 stderr 与既有 37 字节字体提示基线一致。
- 主程序、激光器和温控三个配置的 qmllint 目标返回 0，无 Warning/Error，仍保留温控 unused-imports 信息提示；未运行全量 all_qmllint。
- 证据：build/pcap-vector-*-{build,test}.log、pcap-vector-linux.log、pcap-vector-qmllint.log、pcap-vector-smoke.json；Linux 源码与构建位于 ArchHFNL:~/pcap-vector-20261115。

本地依赖提交：HandleCore 85c3a28、FamilyCore b02928a、RayshiningDevice b58427a、TCM232Device f0a4a8a。继续相邻源码覆盖，不改远端固定版本，不推送、不发 Release、不更新板端。

## 2026-11-15：PcapInterfaces 标准字符串（用户定）

NetworkInterfaceInfo 的名称、描述和 pcap 设备标识统一改为 std::string。Windows 名称/描述从系统 UTF-16 转为 UTF-8；设备标识保存 pcap 原始字节，以 c_str() 打开，不经过 Qt 往返转换；NPF 匹配继续忽略大小写。Linux 地址匹配、MTU 查询和 pcap 使用同一份原始标识，缺描述回退名称。FamilyCore 网卡表单、激光器、温控和 Bridge 只在 UI/命令行边界转换 Qt 字符串。QList、MAC 和协议封装类型保持，收发、重连和关闭未改。

- Windows Release 与专项：HandleCore 6/6、激光器 9/9、温控完整 QML 配置 1/1，共 16/16。公开头编译通过；新增原始非 UTF-8 标识传递检查，以及 Windows 系统文字独立核对，实际覆盖 1 个非 ASCII 适配器。
- 原 build 的主程序 Release 增量构建通过；上述最终 C++ 编译/链接日志无警告。原启动入口已更新；8 秒离屏冒烟通过，stderr 仍为既有 37 字节字体提示，与基线一致。
- 主程序、激光器和温控三个配置的 qmllint 目标返回 0，无 Warning/Error，仍有温控既有 unused-imports 信息提示；没有运行全量 all_qmllint。
- Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15；C++ 构建零警告。只在 ArchHFNL 验证构建/测试，网卡只读枚举；没有更新板端或发送实物指令。
- 证据：build/pcap-string-*-{build,test}.log、pcap-string-linux.log、pcap-string-qmllint.log、pcap-string-smoke.json；Linux 源码与构建位于 ArchHFNL:~/pcap-string-20261115。

本地依赖提交：HandleCore 15d9e62、FamilyCore 02c8729、RayshiningDevice 2b49a2c、TCM232Device ba2d65c、BridgeCore 9c3e128。依赖继续使用现有本地源码覆盖；本轮仅本地提交，不推送、不发 Release。

## 2026-11-15：按半个最小帧长分块上传（用户定）

SerialHandle 使用编译期分块上限：激光器 6、Pelco-D 3、温控 1 字节。SerialConn 仍最多读取 256 字节，再顺序交付不超过上限的非空 span，不等待短块凑满。一次 onRX 最多交付一帧，长坏候选重同步后的积压严格等后续非空输入。设计考量与从空缓冲开始的反例已写入 HandleCore/docs/reference.md：分块减少调用，接受异常恢复更慢，不把单字节或半帧上限误当作永不积压的保证，也不假设只有高整体丢包率才会触发。环形容量同步增加最多一块减一的余量，保留协议最大帧长；TX、75 ms 温控节奏、重连和关闭链保持。

- Windows Release、公开头及专项：HandleCore 6/6、激光器 9/9、亚安 2/2、温控 1/1、主程序串口协议 1/1，共 19/19。覆盖分块顺序和时间、短块立即交付、54 字节坏候选恢复、无新输入不排空、最大帧末块与下一帧头及重连清理。
- 原主程序 Release 增量构建通过，无 C++ 编译/链接警告；8 秒离屏冒烟通过，stderr 与既有 37 字节字体基线一致，原启动入口已更新。
- 主程序、激光器、温控、亚安四个配置的 qmllint 目标返回 0；保留两条亚安模板设备到 QObject 的既有静态识别告警。本轮没有运行全量 all_qmllint，没有 QML 页面或业务接口修改。
- Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15；最终串口头文件同步后已重建复验。首次新目录配置漏传 DeviceCore 所用的依赖覆盖名而尝试远端拉取，补齐显式本地覆盖后通过，没有改远端版本。
- 证据：build/serial-chunk-*-{build,test}.log、serial-chunk-linux.log、serial-chunk-qmllint.log、serial-chunk-qmllint-result.json、serial-chunk-smoke.json；Linux 为 ArchHFNL:~/serial-chunk-20261115。协议专项旧 build/serial-byte-pelco 复用配置，本轮日志用 serial-chunk-pelco 前缀。

各库与主程序仅本地提交，继续原 build 相邻源码覆盖；未推送、未发 Release、未更新板端或操作实物。

## 2026-11-15：串口逐字节上传，由 onRX 成帧（用户定）

HandleCore 删除 SerialFramer 和 SerialConn/SerialHandle 的 Framer 模板参数。底层仍每次最多读取 256 字节，按原顺序将每个新字节同步交入 onRX，不使用空输入排空，不增加按最小帧长度计算的分块配置。激光、Pelco-D 和温控的半帧及重同步状态收回具体 Handle，connOpen 在每次打开前清空；结果成员存储保活同步借用。TX 只读 vector、75 ms 温控发送队列、重连和关闭链保持。

用户明确接受：激光坏帧重同步后若还有完整帧，一次只交付一帧，其余等待新字节；没有新输入就继续保留，重连清空。激光与温控使用触发交付块的时间，Pelco-D 保留帧头块时间。新增针对性测试覆盖该边界和重连时旧半帧清理。

- Windows Release、公开头及 CTest：HandleCore 6/6、RayshiningDevice 9/9、SqafDevice 2/2、TCM232Device 1/1；主程序串口协议 1/1，共 19/19。旧串口测试缓存指向迁移前路径，本轮在 build/serial-byte-pelco 重新配置，没有更改旧缓存。
- 原 build 的主程序 Release 增量构建通过，无 C++ 编译/链接警告；8 秒离屏冒烟通过，stderr 与既有 37 字节字体基线完全一致。原启动入口已更新。
- CMake all_qmllint 返回 0，日志为 build/serial-byte-qmllint.log，结果记录为 serial-byte-qmllint-result.json；仍有现有的 Qt.AlignTop、绘图基类 setData 以及模板设备到 QObject 的静态识别告警，不宣称零告警。
- Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15；验证 Bridge 的串口端点编译和转发。没有执行 Linux 激光器独立 9 项测试，也未操作实物设备。
- 日志：build/serial-byte-*-{build,test}.log、serial-byte-linux.log、serial-byte-smoke.json；Linux 源码及构建在 ArchHFNL:~/serial-byte-20261115。

依赖本地提交：HandleCore 1484df9、RayshiningDevice f6f85c0、SqafDevice 96b13d2、TCM232Device 4cef3b8。仍以相邻源码覆盖联调，未改远端固定版本；本轮不推送、不发 Release、不更新板端。

## 2026-11-14：温控发送直接检查 span（用户定）

TCM232Device::Handle::onTX 直接检查 span 是否为空及是否包含 CR/LF，删除 QByteArray::fromRawData 适配；波特率枚举转换改为 static_cast<int>。发送队列、75 ms 间隔、末条冷却、重连和关闭保持。

Windows 温控 Release 独立构建、公开头编译、serial_delivery 1/1 通过，新增 LF 拒收断言，既有空命令/CR、发送间隔及启停验证通过。主程序 Release 增量构建无 C++ 编译/链接警告；8 秒离屏冒烟通过，stderr 与既有 37 字节字体基线一致。日志 build/tcm-spancheck-*.log、tcm-spancheck-smoke.json。原启动入口构建已更新；无 QML 公开接口改动，未重复全量 qmllint。本轮未运行 Linux 或硬件验证，未推送、未发 Release。

## 2026-11-14：connSend 引用传输验证

connSend 共用虚接口及串口、Pcap、DMA、仿真实现统一使用 const std::vector<unsigned char>&，SerialHandle 直接传同一数组；温控队列持有 vector 后直接发送，ARP 回复在构造作用域内取得 vector 所有权再投递。RX 和 onTX 保持 span，发送顺序、失败短路、75 ms 节奏、重连和关闭保持。

Windows 主程序 Release 增量构建无 C++ 编译/链接警告；HandleCore 6/6、温控 1/1、激光 9/9、亚安 2/2、仿真转台 2/2、仿真采集 1/1、FamilyCore 15/15、生命周期 8/8，共 44/44。8 秒离屏冒烟通过，stderr 与原 37 字节字体基线一致，原入口构建已更新。Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15。证据 build/connsend-*.log、connsend-smoke.json 和 ArchHFNL:~/connsend-20261114；无 QML 公开接口变化，未重跑全量 qmllint。仅本地提交，不推送、不发 Release，未操作硬件。

## 2026-11-14：SerialConn 发送引用验证

SerialConn::send 使用 const std::vector<unsigned char>&；SerialHandle 在 span 虚接口与该入口之间构造临时 vector，新增一次复制。读取路径、发送顺序、失败判据、重连和关闭保持。

Windows 主程序 Release 增量构建无 C++ 警告；HandleCore 6/6、公开头编译通过。8 秒离屏冒烟通过，stderr 与原 37 字节字体基线相同，原入口构建已更新。Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15。证据 build/serialsend-*.log、serialsend-smoke.json 与 ArchHFNL:~/serialsend-20261114。无 QML 公开接口变化，未重复全量 qmllint。不推送、不发 Release，未操作板卡。

## 2026-11-14：串口成帧 span 验证

串口成帧输入、完整帧输出与 SerialConn::loop 回调统一只读 span，删除通用串口层的 QByteArray 适配。各协议仍持有半帧/连续输出缓冲，回调只在同步调用内借用。发送、75 ms 节流、校验、帧时间、重连和关闭保持。

Windows 主程序 Release 增量构建无 C++ 编译/链接警告；HandleCore 6/6、温控 1/1、激光 9/9、亚安 2/2、主程序串口 1/1，共 19/19；公开头编译通过。温控输入覆盖后的半帧续接和 Pelco-D 8192 种分片验证通过。8 秒离屏冒烟通过，stderr 与原 37 字节字体基线一致，原入口构建已更新。

Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15。日志 build/framerspan-*.log、framerspan-smoke.json 与 ArchHFNL:~/framerspan-20261114。无 QML 公开接口变化，未重复全量 qmllint。仅本地提交，不推送、不发 Release，未操作板卡。

## 2026-11-14：串口标准容器验证

availablePorts 和亚安官邸端口缓存改用 std::vector<SerialPortInfo>；SerialPort.h 清除最后一个 Qt 包含。范围遍历调用方不需改写，保留枚举顺序、缓存时机、编码、连接与关闭行为。

Windows Release 主程序增量构建无 C++ 编译/链接警告；HandleCore 6/6、温控 1/1、激光 9/9、亚安 2/2，共 18/18；公开头编译通过。8 秒离屏冒烟通过，stderr 37 字节与原字体基线一致，原入口构建已更新。

Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15。SerialPort.h 在不提供 Qt 包含路径的独立编译中通过。日志 build/serialvector-*.log、serialvector-smoke.json 及 ArchHFNL:~/serialvector-20261114。无 QML 接口变化，未重复全量 qmllint。仅本地提交，不推送、不发 Release，未操作板卡。

## 2026-11-14：串口标准字符串验证

SerialPortInfo::portName/description 与 DataBits、StopBits、sp_parity 文本转换使用 std::string；库的原始字节编码保持，Qt 转换在 QML/CLI 边界。串口列表 QList 暂留，发送、重连、关闭不改。

Windows 主程序 Release 增量构建无 C++ 编译/链接警告；HandleCore 6/6、温控 1/1、激光 9/9、亚安 2/2，共 18/18；各模块公开头编译通过。8 秒离屏冒烟通过，stderr 37 字节与原字体基线相同。原入口的 build/Release/LiDAR_DataACQ.exe 已更新。

Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，共 15/15；桥接命令行配置文本验证通过。证据 build/serialstring-*.log、serialstring-smoke.json 和 ArchHFNL:~/serialstring-20261114。无 QML 公开签名变化，未重复全量 qmllint；未操作硬件、不推送、不发 Release。

## 2026-11-14：vector 引用发送验证

Handle 单包和批量 send 改成 const vector&，内部 onTX/connSend 与上传保持只读 span。Device/激光/温控现有 Qt 命令在边界复制为 vector；本轮未迁移命令工厂，引用传参本身不复制。

Windows 主程序 Release 增量构建无 C++ 编译/链接警告；HandleCore 6/6、DeviceCore 2/2、温控 1/1、激光 9/9、Pelco-D 2/2、仿真转台 2/2、仿真采集 1/1、生命周期 8/8、主程序串口 1/1，合计 32/32。8 秒离屏冒烟存活，stderr 37 字节，与原字体提示基线一致。原启动入口指向的 build/Release/LiDAR_DataACQ.exe 已更新。

Linux Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4，合计 15/15。证据 build/vectorsend-*.log、vectorsend-smoke.json 和 ArchHFNL:~/vectorsend-20261114。本轮无 QML/对 QML 暴露的信号接口变动，未重复全量 qmllint。不推送、不发 Release，未操作硬件，远端固定声明不改。

## 2026-11-14：onData 只读 span 验证

Handle 上传虚接口改为只读 span；Device、激光、温控在既有解析入口同步借用 Qt 视图，Bridge 入队持有 vector。测试替身与说明同步；TXRuling 保留标准支持的 vector<unsigned char>，单包/批量 send 继续使用只读 span。

Windows 主程序 Release 增量构建无 C++ 编译/链接警告；生命周期 8/8；HandleCore 6/6、DeviceCore 2/2、激光 9/9、温控 1/1、Pelco-D 2/2、仿真转台 2/2、仿真采集 1/1。8 秒离屏冒烟存活，stderr 37 字节，与原字体提示基线一致。原入口指向的 build/Release/LiDAR_DataACQ.exe 已更新。

Linux x86_64 Release：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4。证据 build/ondata-*.log、ondata-smoke.json，以及 ArchHFNL:~/ondata-20261114。没有修改 QML 或对 QML 暴露的信号接口，本轮未重复全量 qmllint。未操作硬件，不推送、不发 Release，远端固定依赖声明不改。

## 2026-11-14：发送裁决所有权与收发 span（用户定）

TXRuling 改为公开继承 vector<unsigned char>，onTX 输入只读 span；其余指定收发接口与派发回调统一只读 span，连接通知补齐 Q_EMIT。异步字节仍由实际入队处取得所有权，onData/协议编解码的 Qt 边界暂留；不新增成员状态。发送顺序、重连和同步关闭保持。

验证：Windows 主程序原 build/Release 增量构建，C++ 编译/链接无警告；生命周期 8/8；HandleCore 6/6、DeviceCore 2/2、FamilyCore processing 1/1、Pelco-D 2/2、激光 9/9、温控 1/1、仿真转台 2/2、仿真采集 1/1。主程序 8 秒离屏冒烟存活，stderr 37 字节，与原字体提示基线一致（wire-smoke.json）；原启动入口仍指向 build/Release/LiDAR_DataACQ.exe。

Linux x86_64：HandleCore 6/6、DeviceCore 2/2、CDL5 DMA/UDP 3/3、BridgeCore 4/4，全端点构建和公开头验证通过。all_qmllint 完成且退出码为 0，但输出 72 条 CUSTOMBUILD 静态警告，涉及模板基类、foreign type 及绘图 setData 等识别；不是零警告结果。setData 警告也见此前 static-frames-qmllint.log，本轮不扩大到 QML 类型整理。原始日志为 build/wire-*.log，Linux 原始结果在 ArchHFNL:~/wire-20261114。未验证 ARM 或真实硬件，没有板端更新；保留本地依赖覆盖及远端固定声明，仅本地提交、不推送、不发 Release。

## 2026-11-14：批量发送嵌套 span（用户定）

Handle 批量 send 接收 std::span<const std::span<const unsigned char>>，删除原 QList 重载及直接包含。Device 保留现有验锁命令表边界；手动命令、启动/重试、撤单三处保留命令字节集合并构造局部标准描述符数组，再同步调用 Handle。工厂返回拥有字节或借用静态存储的集合，不返回局部报文视图；国实固定命令原静态存储有效。没有新增成员缓存或发送转发函数，不复制报文字节。Pcap pending 和温控入队继续取得独立字节所有权。顺序、失败短路、Queued、重连、关闭和取消链保持。

- Windows/MSVC/Qt 6.11.2：HandleCore Release/公开头构建和 CTest 6/6，DeviceCore Release/公开头构建和 2/2，温控串口/后端 1/1 通过。批次测试覆盖空表零发送、直接字节数组顺序发送、Drop/传输失败短路、Queued 后继续及空报文仍交协议；Pcap 与温控测试在批量调用后覆盖并销毁描述符/输入，异步补发仍为原字节。
- 主程序 Windows Release 增量构建通过，未见 C++ 编译链接警告；设备/任务生命周期 8/8（90.90 秒）通过。8 秒离屏冒烟存活，stderr 保持原 FT_New_Face 一行 37 字节，无额外输出，原入口仍指向本次更新的 build/Release/LiDAR_DataACQ.exe。
- Linux ArchHFNL/GCC 16.2.1/Qt 6.8.3 独立快照构建及测试通过：HandleCore 6/6、DeviceCore 2/2、CDL5 3/3、BridgeCore 4/4。没有部署 ARM 或进行实物通信验证。

证据：HandleCore/build-virtual-all/batchspan-{build,test}.log；DeviceCore/build-batchspan/{build,test}.log；TCM232Device/build-rxspan/batchspan-{build,test}.log；主程序 build/batchspan-main-build.log、batchspan-lifecycle-{build,test}.log、batchspan-smoke.json；Linux ~/batchspan-20261114/*-{config,build,test}.log。本轮保留本地依赖覆盖，仅本地提交，不推送、不发 Release。

## 2026-11-14：Handle 单条发送只读 span（用户定）

单条 send 改为 std::span<const unsigned char>，不保留 QByteArray 单条重载；QList 命令表逐条借用。局部 QByteArray 视图仅适配现有 onTX 封装；同步发送不主动复制，Pcap pending 入队取得所有权，温控补回车生成自有队列报文。激光、温控和桥接器在各自原有拥有型字节作用域内借出 span，不增加生产转发层。发送结果、75 ms 节流、重连、停止和取消链保持。

- Windows HandleCore Release/公开头构建和 6/6 通过。编译期检查单条签名，运行时验证 std::array 直传、同步子区间地址不变、Pcap 暂存后调用方改写仍不破坏报文。
- 亚安 2/2、激光器 9/9（含 QML）、温控 1/1、仿真转台 2/2、仿真卡 1/1 通过。温控新增 vector 借用入队后覆盖输入的测试，实际发送仍为原命令加回车。激光器首轮因测试进程缺少运行库搜索路径以 0xc0000135 退出；补齐本机 Qt、libserialport、Npcap 的 PATH 后全套通过，生产代码及测试断言未为此改动。
- 主程序 Windows Release 增量构建通过，无 C++ 编译链接警告；设备/任务生命周期 8/8（90.50 秒），8 秒离屏冒烟存活。stderr 仍为既有 FT_New_Face 一行 37 字节，无额外日志，与基线相同。原启动入口继续指向本次 build/Release/LiDAR_DataACQ.exe。
- 旧 tests/serial-protocol 同步适配 span；补齐 Boost.CircularBuffer 测试链接，复用既有测试 CallbackHandle 实现末端 onData，接收断言留存字节时复制拥有。独立构建及 1/1 通过，不修改生产协议或添加兼容入口。
- Linux ArchHFNL 独立源码快照构建：HandleCore 6/6、CDL5 3/3、BridgeCore 4/4 通过；证据 ~/sendspan-20261114/*-{config,build,test}.log。未核查或部署 ARM，未操作实物设备。

Windows 证据：各官邸 build-params 或 build-rxspan/sendspan-{build,test}.log（激光最终结果 sendspan-test-runtime.log）；HandleCore/build-virtual-all/sendspan-{build,test}.log；主程序 build/sendspan-main-build.log、sendspan-lifecycle-{build,test}.log、sendspan-serial-{build,test}.log、sendspan-smoke.json。本轮保留本地依赖覆盖，仅本地提交，不推送、不发 Release。

## 2026-11-14：标准二元停止门（用户定）

HandleCore 的 stopGate_ 改为 std::binary_semaphore，保持停止请求跨打开、收包和重连等待保留，以及 close 等待退出后清理旧请求的顺序；没有新增停止标志或重复状态。主程序与 CDL5 测试显式包含自身使用的 QSemaphore，不再依赖生产头间接包含。

先核查实际工具链：MSVC 14.52.37025 二元获取使用 exchange；ArchHFNL Linux x86_64/GCC 16.2.1/libstdc++ 16（20260810）选择二元 strong CAS 实现，实际编译探针为 lock cmpxchg + sete。当前单消费者路径没有令牌存在却伪失败的分支；这是实现依赖，不是 C++ 标准保证。完整路径、哈希和升级复核要求见 HandleCore/docs/reference.md；本轮未核查 ARM 工具链、未更新板端。

- Windows HandleCore Release、公开头构建及 CTest 6/6 通过；新增打开成功/失败期间停止后重开、I/O 失败和重连打开失败后及时停止等待、连续 32 轮关闭/重启和重复关闭验证。
- Linux 同批构建及测试通过：HandleCore 6/6、cdl5Device 3/3、BridgeCore 4/4。证据 ArchHFNL:~/binary-stop-20261114/*-{config,build,test}.log。
- 主程序 Windows Release 增量构建通过，未见 C++ 编译或链接警告；设备/任务生命周期回归 8/8（90.91 秒）通过。8 秒离屏冒烟存活，stderr 仍为既有 FT_New_Face 一行（37 字节），与基线一致，无额外输出。冒烟仅终止测试进程，不作为自然退出或硬件通信验证。

Windows 证据：HandleCore/build-virtual-all/binary-stop-{config,build,test}.log，以及主程序 build/binary-stop-main-{config,build}.log、binary-stop-lifecycle-{build,test}.log、binary-stop-smoke.json。原启动入口继续指向本次更新的 build/Release/LiDAR_DataACQ.exe；保留本地源码覆盖，不推送、不发 Release。

## 2026-11-14：logMessage UTF-8 标准字符串（用户定）

Handle、设备、族和任务信号统一为 const std::string&，动态日志使用 std::format。UICore 集中登记 UI 双向文本转换，无新增官邸中继。桥接控制台直接写 UTF-8。收发、重连、关闭、温控节奏、算法、保存和取消链不变；本轮未推送、未发 Release，也未部署 ARM 或操作硬件。

验证：
- Windows MSVC/Qt 6.11.2：HandleCore 全模块/公开头构建及 6/6；UICore 4/4；视强串口 1/1；激光器全部 9/9（含 QML）；温控串口/业务/QML 联合 1/1；仿真转台 2/2、仿真卡 1/1；FamilyCore processing_contract 1/1。
- 主程序全部官邸增量构建通过，无新增 C++ 编译警告；设备/任务生命周期 8/8。8 秒离屏冒烟存活、零额外 stderr；仍只有既有 FT_New_Face 一行（37 字节），与原基线相同。原启动脚本继续指向 build/Release/LiDAR_DataACQ.exe。
- 新增 UI 测试验证中文、格式化精度/十六进制、工作线程发射后改写和销毁原字符串、GUI 接收线程、QML 调用设备信号以及生产 LogSection 实际内容。队列消息保有完整字节，不借用原字符串。
- Linux ArchHFNL/GCC 16.2.1/Qt 6.8.3：HandleCore 6/6、CDL5 3/3、BridgeCore 4/4，均构建通过。证据 ~/logstring-20261114/*-{config,build,test}.log。
- 温控串口专项首次出现一次既有 burst interval（>=75 ms）断言失败；保持生产定时器和断言不变，复跑连续 5 次通过，含 QML 的联合测试另行通过。记录此计时边界波动，不将复跑描述成原首跑通过。

Windows 证据：build/logstring-{core,ui,lifecycle}-{build,test}.log、logstring-main-final-build.log、logstring-smoke.json、logstring-tcm-repeat.log；各官邸 build*/logstring-*.log。构建配置仍有既有可选 Qt TaskTree/Vulkan 查找提示，不作为新增编译警告。

## 2026-11-14：TXRuling 只读 span 与发送缓冲（用户定）

- HandleCore `671c94a`：TXRuling 同样继承 std::span<const unsigned char>。send 按值接收 QByteArray，onTX 通过可写引用将本次局部缓冲替换为封装结果，Encode 返回其全部或部分字节的视图并同步发送。调用方原始命令不变，不增加成员缓存；Queued 仍自行持有报文，Drop/发送失败返回值、线程、重连及关闭保持。
- 配套本地提交：SqafDevice `1e8f54f`、RayshiningDevice `695deee`、TCM232Device `bc06f00`、SimGimbalDevice `6c13f61`、SimCardDevice `4e10208`、cdl5Device `6b6db7a`；FamilyCore `d8af62d` 适配处理链测试。主程序生命周期探针同步新签名。Bridge 生产代码本轮无需修改。
- Windows/MSVC/Qt 6.11.2：HandleCore Release/公开头和 CTest 6/6；亚安串口 1/1、激光串口 1/1、温控后端/串口 1/1、仿真卡 1/1、仿真转台 2/2、FamilyCore processing_contract 1/1 通过。新断言确认 TX 裁决只读、封装不修改调用方、子区间地址不变且只发送指定字节；既有 ARP 学习补发、命令列表短路、失败/Queued、温控 75 ms/末条冷却/清队列验证保持通过。日志为上一轮各构建目录下 txspan-{build,test}.log。
- ArchHFNL Linux/GCC/Qt 6.8.3：HandleCore 6/6、cdl5Device DMA/UDP 3/3、BridgeCore 4/4 通过；证据 ~/txspan-20261114/*-{config,build,test}.log。串口/DMA 均用替身，本轮未做 ARM 交叉构建、硬件通信或板端部署。
- 主程序 build/virtual-lifecycle Release 增量构建及生命周期 CTest 8/8 通过（90.91 秒），覆盖设备生命周期、任务顺序、拒绝、协程约束、重试交接、DAQ 请求和在线替换，无新增编译诊断。证据 build/virtual-lifecycle/txspan-{build,test}.log。
- 主程序 build Windows Release 增量构建通过，无 C++ 编译警告或错误；8 秒离屏冒烟通过，stderr 37 字节，与原字体提示基线相同。随后仅终止测试进程，不计为自然退出或 GPU 验证。证据 build/txspan-build.log、build/txspan-smoke.{ps1,out,err,json}。原入口指向新构建；保留本地源码覆盖和远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：接收裁决只读 span 与异步所有权（用户定）

- HandleCore `ee830c0`：RXRuling 继承 std::span<const unsigned char>，同步 Decode 通过 QByteArray 视图借用原缓冲；Reject 复制字节后投递。Pcap 在同一作用域构造并捕获 ARPReply，不返回临时拥有型报文的 span。重连、关闭、原连接保活和销毁移除队列保持。
- 各 Handle 配套本地提交：SqafDevice `7ece197`、RayshiningDevice `d5ff3b7`、TCM232Device `8fd871c`、SimGimbalDevice `f5571d0`、SimCardDevice `16f73cd`、cdl5Device `92deb94`；同步上传接口仍为 QByteArray 视图，异步留存测试均显式取得所有权。FamilyCore `b0cc5aa` 仅适配处理链测试。BridgeCore `a11802c` 的设备侧转发也显式复制，DMA 测试接入现行 ADC0 夹具。
- Windows/MSVC/Qt 6.11.2：HandleCore Release/公开头构建及 CTest 6/6；亚安串口 1/1、激光串口 1/1、温控后端/串口 1/1、仿真卡 Handle 1/1、仿真转台 2/2、FamilyCore processing_contract 1/1 全部通过。日志分别为 HandleCore/build-virtual-all、SqafDevice/build-params、RayshiningDevice/build-rxspan、TCM232Device/build-rxspan、SimCardDevice/build-rxspan、SimGimbalDevice/build-rxspan、FamilyCore/build-core 下的 rxspan-{build,test}.log。独立验证复用本地源码覆盖；旧缓存中的迁移前库名和已卸载编译器路径未作为当前源码缺陷处理。
- ArchHFNL Linux/GCC/Qt 6.8.3：HandleCore 6/6、cdl5Device DMA/UDP 3/3、BridgeCore 4/4 全部通过。覆盖缓冲复用、串口帧释放后投递、DMA 整帧转发、所属线程发送及进程退出；证据 ~/rxspan-20261114/*-{config,build,test}.log。测试使用硬件替身，本轮未做 ARM 交叉构建、硬件通信或板端部署。
- 主程序 build/virtual-lifecycle 增量构建及生命周期 CTest 8/8 通过（92.02 秒），覆盖 device_lifecycle、task_sequences、run_awaiter_rejection、device_coro_contracts、run_awaiter_requests、run_awaiter_handoffs、daq_request_lifecycle、start_replacement。无 C++ 编译警告或错误；证据该目录 rxspan-{build,test}.log。
- 主程序原 build Windows Release 增量构建通过，无新增 C++ 编译警告或错误。8 秒离屏存活冒烟通过，stderr 37 字节，与上轮基线完全相同（仅 FT_New_Face 提示）；随后仅终止测试进程，不计作自然退出或 GPU/硬件验证。证据 build/rxspan-build.log、build/rxspan-smoke.{ps1,out,err,json}。原入口仍指向 build/Release/LiDAR_DataACQ.exe；保留本地源码覆盖与远端固定版本，不推送、不发 Release。

## 2026-11-14：径向风规格读取与峰位说明（用户定）

- FamilyCore `d07b48d`：删除 RadialWindCalculation::Calc 中四个仅转写 Spec 字段的局部常量，直接读取距离门数、频点数、频率起点和步进。纠正峰位 x0 为频点坐标、多普勒频移需减去零风速参考的说明。循环外派生系数、运算顺序、算法、阈值、缺测、分配和并行写入保持不变。
- FamilyCore/build-family 的 Windows/MSVC Release family_spectrum、family_family_algorithms 增量构建及 CTest 2/2 通过，覆盖规格换算、频带外参考频率及单频点空结果。证据：radial-spec-cleanup-build.log、radial-spec-cleanup-test.log。
- 主程序原 build Windows/MSVC Release 增量构建通过，未发现 C++ 编译警告或错误；8 秒离屏存活冒烟通过，stderr 与上一轮一致，仅既有 FT_New_Face 字体提示。随后仅终止本次测试进程，不计作自然退出、实物或 GPU 绘制验证。
- 证据：build/radial-spec-cleanup-build.log、build/radial-spec-cleanup-smoke.{ps1,out,err,json}。原启动入口仍指向已更新的 build/Release/LiDAR_DataACQ.exe。保留本地源码覆盖和远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：AcqSaver 字符串转义与失败诊断（用户定）

- FamilyCore `264c875`：补齐 JSON 字符串中 U+0000–U+001F 的转义，保留引号、反斜杠和 UTF-8；Writer 分别报告建目录失败的目录/目标文件，以及文件打开失败的完整路径和 Qt 错误原因，删除调用方重复的笼统日志。清理无用包含并直接引入 RxTime 声明。保存字段、顺序、精度、共享份额传输及退出不排空保持不变。
- FamilyCore/build-family 的 Windows/MSVC Release saving_contract、public_headers 构建通过，保存专项 1/1（70 项检查）通过。新增全部 32 个控制字符、引号/反斜杠/中文往返、文件阻挡目录创建、目录占据目标文件名的验证；保留并通过格式逐字节比对及 Collector 先释放的生命周期检查。证据：acqsaver-cleanup-build.log、acqsaver-cleanup-test-rebuild.log、acqsaver-cleanup-test.log。
- 主程序原 build Windows/MSVC Release 增量构建通过，未发现 C++ 编译警告或错误；8 秒离屏存活冒烟通过，stderr 与上一轮一致，仅既有 FT_New_Face 字体提示。仅终止本次测试进程，不计作自然退出、硬件或 GPU 绘制验证。
- 证据：build/acqsaver-cleanup-build.log、build/acqsaver-cleanup-smoke.{ps1,out,err,json}。原入口仍指向更新后的 build/Release/LiDAR_DataACQ.exe；保持本地源码覆盖与远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：cancelRun 取消副作用注释（用户定）

- 纠正 TaskBase::cancelRun 的说明：函数自身只重置协程持有者、不额外发通知；取消链可同步恢复协程收尾、调用设备撤单接口并产生日志或通知。末端析构先取消和禁止同步重入的契约保持，同步 FamilyCore README。
- 仅修改注释和文档，设备登记、验锁和取消链实现不变。核对差异并通过 git diff --check；本轮不重建、不重跑冒烟，不将上一轮验证计作本轮结果。仅本地提交，不推送。

## 2026-11-14：TaskBase 线程与同步通知契约（用户定）

- TaskBase 补清登记、启停、销毁的主线程约束及不泵事件要求；协程执行中的同步日志/进度接收槽不得直接重入启停或销毁当前任务，需要时排队执行。cancelRun 仅在协程挂起或结束时调用，末端析构首句取消的要求保持。
- 删除多余的默认析构声明，补齐 QList、QString 的直接包含，同步 FamilyCore README 与协作约束。设备登记、验锁、取消链及运行状态未改，不新增状态。
- 主程序原 build 的 Windows/MSVC Release 增量构建通过，覆盖任务业务、三任务及 QML 重新编译，日志未发现 C++ 编译警告或错误。8 秒离屏存活冒烟通过，stderr 与上一轮一致，仅有既有 FT_New_Face 字体提示，没有新增诊断。随后仅终止该测试进程，不计作自然退出或硬件验证。
- 证据：build/taskbase-contract-build.log、taskbase-contract-smoke.{ps1,out,err,json}。原入口仍指向已更新的 build/Release/LiDAR_DataACQ.exe。保留本地源码覆盖与远端固定版本；仅本地提交，不推送、不发 Release。

## 2026-11-14：FamilyDevice 类型约束与回调契约（用户定）

- FamilyDevice 模板入口要求 CollectorLike、Collector 派生自本族 CollectorBase、Params 与 Request 精确一致；删除构造体中的延后断言。补清 begin/stop 主线程调用、不泵事件、正常完成排队交付与撤单可同步交回空结果的契约。验锁、重试、取消链和运行状态未改。
- FamilyCore/build-family 的 module_smoke（含合法接入、同参数异族、同族异请求、抽象与无关类型的编译期断言）、public_headers Windows/MSVC Release 构建通过，CTest module_smoke 1/1 通过。证据：family-contract-build.log、family-contract-test-rebuild.log、family-contract-test.log。配置仍有既有 Qt GuiPrivate 版本绑定提示。
- 主程序原 build 的 Windows/MSVC Release 增量构建通过，日志未发现 C++ 编译警告或错误。8 秒离屏存活检查通过，stderr 只有既有 FT_New_Face 字体提示；与前轮空 stderr 不完全相同，没有新增类别的诊断或 QML 加载错误。仅终止本次测试进程，不计作自然退出、GPU 绘制或硬件验证。
- 主程序证据：build/family-contract-build.log、family-contract-smoke.{out,err,json}。原入口仍指向已更新的 build/Release/LiDAR_DataACQ.exe；保留本地源码覆盖及远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：GMB 标定与模型析构契约注释（用户定）

- 纠正 GMBDevice 标定写入注释：空令牌仅在未被锁占用时放行，手动定位存在 run 不构成拒绝条件。GimbalModel 的受保护、非虚析构说明删除与 GMBFamily 的过时类比。同步 FamilyCore README。
- 本轮仅修改注释和文档，坐标换算、标定、重试及取消链实现均未改。检查差异及 git diff --check；不重建、不重跑冒烟，不将上一轮验证记作本轮结果。仅本地提交，不推送。

## 2026-11-14：GMB 析构声明与定位注释整理（用户定）

- 删除 FamilyCore 的 GMBDevice 多余默认析构声明，末端预析构与继承清理链保持。纠正 GMBDevice、GimbalSection 的手动定位注释：编辑完成后启动运行槽和型号看门狗，页面不等待完成、不另记成功日志，底层继续验锁并报告拒绝原因。同步 FamilyCore README。
- 坐标换算、标定、重试和取消逻辑未改；按小改范围执行增量构建和冒烟，不新增测试或重跑全套专项。
- 主程序原 build Windows/MSVC Release 增量构建通过，未发现 C++ 编译警告或错误；原入口可执行文件已更新。8 秒离屏存活冒烟通过，stderr 为空，与前轮基线一致；随后仅终止本次测试进程，不计作自然退出、实物或 GPU 绘制验证。
- 证据：build/gmb-cleanup-build.log、build/gmb-cleanup-smoke.{out,err,json}。保留本地源码覆盖与远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：GMB 实测位形借用接口（用户定）

- FamilyCore 的 GMBCollector::measured 改为 const & 限定、返回 const optional<PanTiltModel>&，const && 显式删除；普通及 const 右值均不能调用。借用不保活 Collector，收集期间不得与 feed 并发读；完成交付后可在结果份额保活范围内读取冻结结果。TaskBase 同步换算使用 const 引用，不复制关节存储。
- 铭辰 McztConfig 的驻留注释纠正为出圈清空区间、再入圈重新计时。坐标换算、标定、驻留判据、重试和取消链不变。
- FamilyCore/build-family 的 gmb_collector_contract Windows/MSVC Release 构建及 CTest 1/1 通过；新增左右值调用与精确返回类型断言、原槽借用验证，保留出圈再入圈、停止回报、重试及完成冻结检查。冻结测试比较独立的期望位形，避免改为引用后变成自身比较。
- 主程序原 build Windows/MSVC Release 增量构建通过，日志未发现 C++ 编译警告或错误；原入口可执行文件已更新。8 秒离屏存活冒烟通过，stderr 为空，与前轮基线一致；随后仅终止本次测试进程，不计作自然退出、实物或 GPU 绘制验证。
- 证据：FamilyCore/build-family/measured-borrow-build.log、Testing/Temporary/LastTest.log；主程序 build/measured-borrow-build.log、measured-borrow-smoke.{out,err,json}。保留本地源码覆盖及远端固定版本，仅本地提交，不推送、不发 Release。

## 2026-11-14：DAQ 算法头直接依赖清理（用户定）

- FamilyCore 的 RadialWind.h、WindProfile.h 删除未直接使用的 ObjectPolicy.h，WindProfile.h 删除无用的 <utility>；DAQChannelSpec.h 继续自行包含对象约束。同步 FamilyCore README。
- 曲面轴配置与谱页保活范围暂缓；四束历史、算法、保存格式、共享份额和取消链保持不变。
- 主程序原 build Windows/MSVC Release 增量构建通过，未发现 C++ 编译警告。8 秒离屏存活冒烟通过，stderr 为空，与上一轮基线一致；随后仅终止本次测试进程，不计作自然退出、实物或绘图效果验证。
- 证据：build/daq-includes-build.log、build/daq-includes-smoke.{out,err,json}。按小改范围执行增量构建和冒烟，不新增测试或重跑全套专项。保留本地源码覆盖与原启动入口，不更新远端固定版本；仅本地提交，不推送、不发 Release。

## 2026-11-14：清理 Collector 元类型登记（用户定）

- HfnlDevice、LidarQDevice 两规格、SimCardDevice 共删除四条无用户的 Collector 只读份额 Q_DECLARE_METATYPE；通道结果与风廓线的 Qt/QML 登记保留，各仓 README 同步说明。
- 曲面轴配置与谱页保活范围暂缓；四束历史、算法、保存格式、共享份额和取消链不变。
- 原 build Windows/MSVC Release 增量构建通过，包含三个官邸的元对象/QML 注册和主程序链接，未发现 C++ 编译警告。8 秒离屏存活冒烟通过，stderr 为空；上一轮的 FT_New_Face 提示本次未出现，没有新增诊断。冒烟后仅终止本次测试进程，不计作自然退出或实物验证。
- 证据：build/collector-metatype-build.log、build/collector-metatype-smoke.{out,err,json}。按小改范围执行增量构建与冒烟，不新增测试或重跑全套专项。
- 保留本地源码覆盖及原启动入口；不改远端固定提交，仅本地提交，不推送、不发 Release。

## 2026-11-14：删除均匀抽稀旧重载（用户定）

- ChartCore 删除无用户的 thinUniform(const LinearArray<T>&, ...) 薄转发及 ChartThinning.h 对 LinearArray.h 的包含，注释改为按起点、步进和数量计算下标。径向风、风羽和既有测试已经使用标量入口，无需改接线；抽稀计算实现不变。同步 ChartCore README。
- 曲面轴配置和整卡通道元组的谱页保活范围暂不调整；四束历史、算法、保存格式和取消链保持不变。
- 主程序原 build Windows/MSVC Release 增量构建通过，未发现 C++ 编译警告。八秒离屏存活冒烟通过，随后仅终止本次测试进程；stderr 仅有与上一轮相同的 FT_New_Face 字体提示，未见 QML 加载错误。存活检查不计作自然退出、实际绘制或硬件验证。
- 证据：build/thinning-overload-build.log、build/thinning-overload-smoke.{out,err,json}。本轮为无用户接口清理，按既定小改范围不新增测试、不重跑全套专项；原 build/run_LiDAR_DataACQ.cmd 仍指向已更新程序。
- 沿用本地源码覆盖，不更新远端固定提交；仅本地提交，不推送、不发 Release。

## 2026-11-14：静态帧接口与保存保活整理（用户定）

- FamilyCore 径向风 Calc 仅接收 Spectrum<Spec>，换算参数统一从 Spec 读取；AcqSaver 在线程启动前取得上下文、时间和通道只读结果份额，不再捕获 Collector。ChartCore 删除 Wind2DItem::gateCells_ 占位数组，直接调用标量参数的均匀抽稀。纠正 DAQ 通道通知和 Surface 轴配置两条旧注释。四束历史、公式、保存格式及取消链不变。
- Windows/MSVC Release：FamilyCore/build-family 增量构建、公开头独立编译和 CTest 16/16 通过；ChartCore/build-current 构建、公开头及 CTest 4/4 通过。针对性验证覆盖 Spec 标定换算、拒绝运行时覆盖入口、抽稀下标一致性；保存验证确认最后一个 Collector 份额在调用线程释放后仍能完成写盘，JSON 字段及文件文本格式保持一致（仅替换测试会话名）。
- 主程序原 build 的 LiDAR_DataACQ、laser_assembly 增量构建通过，未见 C++ 编译警告。原 build/run_LiDAR_DataACQ.cmd 继续指向已更新的 build/Release/LiDAR_DataACQ.exe，不新增启动入口。
- 主程序离屏存活 8 秒通过，随后仅终止本次测试进程；laser_assembly 八秒装配验证通过并以 0 自行退出，覆盖四设备、三任务、九图页及静态帧数据传递。stderr 有 Qt 字体加载提示，装配另有离屏 No QRhi 提示；本轮不将离屏装配当作实际图形渲染或硬件验证。
- 证据：两库各自构建目录的 static-frame-cleanup-{build,tests}.log 和 Testing/Temporary/LastTest.log；主程序 build/static-frame-cleanup-build.log、static-frame-cleanup-smoke.{out,err,json}、static-frame-cleanup-assembly.{out,err}。
- 本地依赖提交：FamilyCore b7b9b77、ChartCore 139eee5。继续使用相邻源码覆盖，不更新远端固定版本，不推送、不发 Release；未操作板端或实物设备，未运行 Linux 验证。

## 2026-11-14：DAQ 静态帧贯通（用户定）

- 功率谱、径向风、CNR 分别使用 Spectrum<Spec>、RadialWind<Spec>、CNR<Spec> 固定数组；后两者每门一个 double，类型不同。国实、国耀两规格、CDL5 三路及仿真卡在最终数组中解析数值，不再先生成动态 double 向量再转存。原始字节凑帧及协议校验保持。
- DAQChannel 精确收取同 Spec 的最终谱唯一份额，构造时计算径向风/CNR，再发布三份只读共享指针；DAQChannelLike 不再接受任意字段形似对象。算法入口、四束径向风和具体 Qt 信号/图窗一路保留 Spec，删除动态轴副本及类型已保证的完整性、门数和同轴检查。QML 创建配置仍是动态边界，因此图窗保留规格匹配检查。
- channelsReady 以只读共享通道元组跨 Qt/QML；小元组复制指针，不复制数组，不为显示额外保活 Collector 原始字节缓冲。隐藏谱页只留最新份额，显示时才准备 GPU 数值；径向风/CNR 图保留最新剖面。四束 Collector 历史、风廓线、公式阈值、保存 JSON 格式及取消链不变。
- Windows/MSVC Release：FamilyCore/build-family 构建、公开头及 CTest 16/16；ChartCore/build-current 构建、公开头及 CTest 4/4；HfnlDevice/build-daq 1/1；LidarQDevice/build-daq 1/1；cdl5Device/build-1109 3/3；SimCardDevice/build-params 4/4。相关构建日志未发现 C++ 编译警告。专项覆盖原帧地址/生命周期、编译期错误类型拒绝、HOM 大端 I/Q 与 CDL 功率解码、国耀两规格全部逐包元素、CDL FP32 小端、径向风数值及四束反演、保存字段/顺序/六位有效数字/null/单频点空结果数组。
- 主程序 build/virtual-lifecycle 构建和 CTest 8/8，build-wind-history 构建和 CTest 1/1；合计 38 项专项回归通过。主程序原 build/Release/LiDAR_DataACQ.exe 和 laser_assembly 增量构建通过，原 build/run_LiDAR_DataACQ.cmd 无需改变。生产程序离屏存活 8 秒通过，随后只结束测试进程；stderr 仅已有 Qt 默认字体目录提示。laser_assembly 另完成八秒装配、自行退出和原生 Windows/D3D11 合成曲面截图，不连接硬件。
- 离屏平台的 D3D11 截图出现无曲面/控件绘制异常，不能用作视觉验收；同一测试改用 Windows 平台后曲面、坐标及界面正常，日志无异常。证据：主程序 build/static-frames-native-{workbenchWindow,tcm232}.png 与 static-frames-native.log。数据接收、图窗准备及保活另有独立断言验证。
- 构建证据：各库 build 目录的 static-frames*.log 与 Testing/Temporary/LastTest.log；主程序 build/static-frames-final.log、static-frames-smoke.{out,err,json}，build/virtual-lifecycle 与 build-wind-history 的日志。
- simonly/build-gmb 重新配置、Release 构建及 CTest 11/11 通过，包含三任务、采样、落盘和取消退出。仅适配测试的通道通知，生产源码、Docker 和交付包不变；FamilyModels 与完整 FamilyCore 共用相邻源码。
- 主程序 all_qmllint 返回 0。保留既有模板派生设备到 QObject、Qt.AlignTop 的静态识别提示；本轮 SurfaceChart/Wind2DView 另有三处 setData 提示，因为公共绘图基类不声明具体 Spec 的 Qt 入口，入口由官邸的具体图窗提供。真实 QML 通道传递与装配测试通过，不据此声称 qmllint 零告警。CDL5 配置访问补齐 root 限定，专项 qmllint 返回 0 且已无 unqualified 提示（build/static-frames-cdl-qmllint-final.log）。
- QML 限定访问收尾后，串行重建原 Release 入口及 laser_assembly 成功（static-frames-qml-final-rebuild.log，无 C++ 警告），再次完成装配与生产程序 8 秒冒烟，最终 stderr 为空（static-frames-final-assembly.log、static-frames-final-smoke.{out,err}）。此前同时启动构建和 qmllint 引发同一 obj 文件占用 C1083；停止并行构建后串行复测通过，没有为该环境冲突修改代码。
- 本地配套提交：FamilyCore a953275、ChartCore f73f3e1、HfnlDevice dfdf38b、LidarQDevice 0fb4eca、cdl5Device 8804bce + 594f3ff、SimCardDevice be8c4db、simonly 测试 e6fd3ce。
- Linux DMA pipeline 测试已适配静态类型，本轮未运行 Linux、板端、实物采集或远端干净拉取。联调继续使用相邻源码覆盖，暂不更新远端固定提交、不推送、不发 Release。

## 2026-11-14：任务 QML 登记头包含整理（用户定）

- FamilyCore/optional/qml/TaskQmlTypes.h 删除 DeviceBase.h、GMBFamily/GMBDevice.h、DAQFamily/DAQDevice.h 三条多余包含；ChartTypes.h 保留。同步 FamilyCore README，UICore 依赖拆分继续暂缓，算法和数据传输不变。
- 主程序原 build Windows/MSVC Release 增量构建通过，包含 TaskUI 的 AUTOMOC、QML 类型登记与编译；未见 C++ 编译警告。沿用相邻源码覆盖和原启动入口，不更新远端固定版本。
- 8 秒离屏冒烟通过，stderr 为空，与上一轮基线一致；随后仅终止该测试进程，不视为自然退出验证。证据：build/task-qml-includes-build.log、build/task-qml-includes-smoke.{out,err,json}。
- 本轮仅本地提交，不推送、不发 Release；没有操作板卡或实物设备。

## 2026-11-14：FamilyCore 双入口一致性与归档验证指向（用户定）

- FamilyModels 在 CMake 配置阶段比较库源码指纹（相对路径及 SHA256，覆盖公开头、可选模块和构建文件），完整入口复用同一检查；不同源码或缺少来源标记的目标立即拒绝。文档与测试不参与指纹，不依赖 Git。源码变化会触发增量重新配置；不同目录的相同源码可接入。依赖固定提交约定保持，不新增运行时状态。
- 删除完整 FamilyCore 重复的 Algorithm/Boost 准备分支，保留实际使用的 Boost 链接。UICore 对 HandleCore 的依赖暂不拆分；算法、四束历史和共享份额传输代码未改。
- 标明 sim-surface 的试用与验证步骤均为历史，移除其现行运行指向；collector-data 与 wind-profile 说明指向 FamilyCore、ChartCore 和现行装配验证，修正新风廓线帧的归属。历史结果保留，不恢复兼容类型。
- Windows/MSVC Release：FamilyCore/build-models 构建/单头及 1/1；build-family 构建/单头及 16/16（含两种加载顺序、相同副本、不同头文件、不同构建文件、未知目标、增量修改拒绝七项）；ChartCore/build-current 构建/单头及 4/4。
- 主程序原 build Release 增量构建、CTest 8/8（沿原入口补齐 DLL PATH）、8 秒离屏存活冒烟通过；stderr 为空，随后只终止测试进程，不据此宣称自然退出或硬件测试。沿用原启动入口和本地源码覆盖，不更新远端固定提交。
- 证据：FamilyCore/build-family/entry-{build,all-tests}.log、build-family/tests/entry-*/configure.log 与 incremental.log；FamilyCore/build-models/entry-build.log；ChartCore/build-current/entry-{build,test}.log；主程序 build/entry-{build,test}.log 与 entry-smoke.{out,err,json}。未见 C++ 编译警告。本轮未做 Linux、硬件或远端拉取验证；仅本地提交，不推送、不发 Release。

## 2026-11-14：族算法迁移与轻量绘图依赖（用户定）

- FamilyCore 接收 DAQFamily/DAQChannelSpec、RadialWind、WindProfile，GMBFamily/GimbalModel、SiteCalibration；SimCardDevice 接收 LidarForward。Algorithm 保留通用数学、拟合、数组、对象约束及墙钟历史，CMake/测试/工作流不再查找 Qt 或 OpenMP。旧头与对应旧测试入口删除，测试按职责迁入。
- 新增 FamilyCore/models 独立入口和 Lidar::FamilyModels INTERFACE 目标，仅传递 Algorithm。ChartCore 使用此目标，不引入 DeviceCore、完整 FamilyCore 或 OpenMP；UICore 原有 ResourcePhase 到 HandleCore 的依赖保留。模型入口与完整入口复用同名目标，独立 FetchContent 名避免抢占完整库加载。
- 六个迁移头剔除 include/注释/空白后与迁移前主体一致。四束历史、公式、阈值、数据布局、共享只读份额、保存格式、采样与取消链保持。具体官邸与任务头仅调整族路径。
- Windows/MSVC Release：Algorithm/build-core 新目录构建及单头通过，CTest 4/4；FamilyCore/build-models 无 Qt/Device/Handle/OpenMP 的独立构建与单头通过，CTest 1/1；FamilyCore/build-family 构建、单头与 CTest 9/9；ChartCore/build-current 构建、单头与 CTest 4/4；SimCardDevice/build-params 构建、单头与 CTest 4/4，新增前向投影目标补齐严格编译后复测 1/1。
- 主程序原 build Release 增量构建通过，沿用 build/run_LiDAR_DataACQ.cmd；8 秒离屏存活检查通过，随后只终止该测试进程。stderr 仅既有 Qt 默认 fonts 目录提示，不作为自然退出或硬件验证。主程序 CTest 首轮 7/8；laser_assembly 缺运行库路径而未启动，按原入口补齐 PATH 后复测 1/1 通过。
- build/virtual-lifecycle 增量构建与 CTest 8/8，覆盖三任务、等待器、取消和替换；build-wind-history 更新为显式引用 SimCardDevice，构建及 CTest 1/1，验证实际反演、历史、共享帧与仿真正向投影。
- 证据：各构建目录 migration-*.log、Testing/Temporary/LastTest.log；主程序 build/migration-smoke.{out,err,json}，build/virtual-lifecycle/migration-test.log。编译日志未发现 C++ warning/error；配置保留 Qt GuiPrivate/Vulkan 等环境提示。不运行板端、Linux、远端干净拉取或新一轮 qmllint。
- 仅本地提交，不推送、不发 Release。FamilyCore 远端仍暂名 TaskCore；本轮各消费方联调使用配套源码覆盖，主程序现行远端快照不会自动获得这些未发布接口，发布时须一起更新固定版本。

## 2026-11-14：FamilyCore 按设备族整理 include（用户定）

- DAQDevice.h、DAQCollector.h、AcqSaver.h 移入 include/DAQFamily；GMBDevice.h、GMBCollector.h 移入 include/GMBFamily。FamilyBase.h 留在 include 根目录；不保留旧路径转发头，不添加兼容包含目录。
- 同步 FamilyCore 的 CMake/AUTOMOC、可选任务与 QML 入口，以及七个官邸和主程序测试的包含路径。类型、运行、保存、重试与取消逻辑不变。
- FamilyCore/build-family 重新配置、Windows/MSVC Release 构建和公开头独立编译通过，CTest 5/5 通过；主程序原 build Release 增量构建通过，沿用原启动入口。
- 主程序两次离屏存活 8 秒通过，随后只终止各自测试进程，不计为自然退出验证。首次提示 Qt 默认字体目录不存在；指定 Windows 字体目录后仍有 FT_New_Face 字体提示，未发现 QML 加载错误。不把离屏存活检查计作实际图形或硬件验证。
- 证据：FamilyCore/build-family/folders-{configure,build}.log、Testing/Temporary/LastTest.log；主程序 build/family-folders-build.log、family-folders-smoke{,-final}.{out,err,json}。本轮未运行 Linux、板端或全量 qmllint。仅本地提交，不推送、不发 Release。

## 2026-11-14：协程下移与 FamilyCore 本地更名（用户定）

- DeviceCoro.h 整体迁入 DeviceCore；仅将等待器的 FamilyLike 约束改为自身实际消费的 AwaitableDevice 契约，删除 FamilyBase 头依赖。协程帧、完成回调、锁与取消逻辑未改。原 TaskCore 本地目录、CMake 主目标/选项和 FetchContent 名称改为 FamilyCore；设备族、保存、可选任务参考业务/UI 仍在本库，不新增仓库或运行时包装层。
- DeviceCore/build-params：Windows/MSVC Release、公开头独立编译与 CTest 2/2 通过。独立测试不包含 FamilyCore/Algorithm，覆盖正常完成、外部撤锁、拒收、销毁后排队完成；配置拒绝向上层或 GUI/QML 反向依赖。
- FamilyCore 新目录配置：build-core 纯业务构建/CTest 4/4；build-family 启用 QML 和网口表单，构建及公开头编译/CTest 5/5。验证 GMB/DAQ 族均符合 AwaitableDevice。
- 主程序原 build 重新配置并完成 Release 构建；原启动入口仍指向 build/Release/LiDAR_DataACQ.exe。8 秒离屏存活检查通过、stderr 为空，随后仅终止该测试进程，不计作自然退出或实物验证。
- build/virtual-lifecycle：首轮 7/8，综合项的两个旧夹具用 [now, now] 查询历史，与已有“必须和实际历史相交”语义冲突。仅改夹具为最近一秒窗口后，该项 1/1 通过；其余七项（含三个任务与等待器/取消/替换专项）在首轮全部通过。生产历史与采样语义不改。
- simonly/build-gmb：重新配置和 Release 构建通过，CTest 10/10，包含三任务、采样、落盘及退出。仅调整源码依赖名称；未更新 Docker、镜像或既有交付包。
- 主程序 all_qmllint 返回 0，日志为 build/family-qmllint.log；仍有既有 Qt.AlignTop 与模板派生设备到 QObject 的静态识别告警，不宣称零告警。实际 QML 测试和主程序冒烟通过。
- DeviceCore 本地提交 0863713，FamilyCore 473ff99；消费方同步新名称并本地提交。GitHub 尚未改名或推送，原远端 URL TaskCore.git 和旧固定提交暂留；本轮验证均用配套相邻源码覆盖，不宣称远端干净拉取通过。
- 证据：DeviceCore/build-params/coro-build.log、FamilyCore/build-{core,family}/family-build.log 和各 Testing/Temporary/LastTest.log；主程序 build/family-build.log、build/family-smoke.out/err/json、build/virtual-lifecycle/family-{test,recheck}.log；simonly/build-gmb/family-{build,test}.log。未执行 Linux、板端或硬件验证。不推送、不发 Release。

## 2026-11-14：仿真真值改用标准风廓线帧，删除 WindField（用户定）

- 删除 Algorithm/include/WindField.h。SimCardDevice 的生成、场景历史、采样和真值绘图直接共享 VerticalWindProfileUnit<SimCardChannelSpec>；90° 高度角保留原 0 m 起点、60 m 步长和 450 层真值网格。匀强/线性剪切生成并入 WindFieldSource，网格检查与 ENU 插值进入 WindProfile.h。固定累积窗口、请求号、随机序列、四束历史、反演和保存格式未改。
- Windows/MSVC Release：Algorithm、TaskCore、ChartCore、SimCardDevice 构建及公开头独立编译通过；CTest 分别 6/6、5/5、4/4、3/3。补迁移验证覆盖缺测邻点、精确小数节点、端值延拓、单层静风、非法投影网格、真值网格、匀强/剪切 ENU 计算、全部时域类型、原数组同址与末份额释放、相同随机序列及缺输入不推进随机状态。
- HfnlDevice、LidarQDevice 的页面目标构建与各 1/1 页面测试通过；cdl5Device 构建与 CTest 3/3 通过。三者仅删除测试里的无用旧头依赖。主程序 build-wind-history 的真实反演/采样/历史验证 1/1 通过。
- LiDAR_DataACQ 与 laser_assembly 增量构建通过；装配程序 8 秒自然退出通过，四设备/三任务/九图窗检查通过；主程序离屏存活 8 秒后只终止本次冒烟进程，stderr 为空。上述最终构建日志未发现编译器 Warning/Error。原 build/Release/LiDAR_DataACQ.exe 已更新，不新建入口。
- LiDAR_DataACQ-simonly 用相邻源码覆盖重新构建，CTest 10/10 通过，含三任务运行、采样、落盘和退出。simonly 源码、固定依赖、Docker 和交付包不改。
- 生产与现行测试均已清除旧 WindField 类型；已标明停用的 prototypes/sim-surface 历史快照保留当时接口，不作为本轮编译/验证入口。旧 device-lifecycle/module-boundaries 的对应源码已迁移，未将其整套未运行测试计为通过。
- 证据：各 build 目录 windfield-remove-build.log 与 Testing/Temporary/LastTest.log；主程序 build/windfield-assembly.log、windfield-smoke.out/err。Algorithm 删头后重新配置了 build-1110，移除旧生成单头目标。未运行 Linux、板端或实物测试；未修改 QML，未重复全量 qmllint。不推送、不发 Release，远端固定版本保持。

## 2026-11-14：风廓线只读接口与头文件整理（用户定）

- DAQDevice::invert 补 const；WindProfile.h 删除无用的 cstddef，WindBarbItem.h 删除 QDateTime/QVector，直接包含 QList、chrono、cstddef、optional。四束历史、算法、保存格式和共享指针传输保持。
- Windows/MSVC Release 增量构建及公开头独立编译通过：Algorithm/build-1110、TaskCore/build-params、ChartCore/build-current；CTest 分别 6/6、5/5、4/4，共 15/15。主程序 LiDAR_DataACQ 与 laser_assembly 增量构建通过，构建日志未发现编译器 Warning/Error。
- laser_assembly 8 秒装配验证通过并正常退出；stderr 有离屏字体目录及 No QRhi 提示，不计作实际图形渲染验证。主程序离屏存活 8 秒后仅终止本次测试进程，stderr 为空，不计作自然退出或实物采集验证。
- 原启动入口对应 build/Release/LiDAR_DataACQ.exe 已更新；沿用本地源码覆盖，不修改远端固定版本。无 QML 改动，未重跑全量 qmllint；未做 Linux 或板端测试。不推送、不发 Release。
- 证据：各库 profile-const-build.log、Testing/Temporary/LastTest.log；主程序 build/profile-const-build.log、profile-const-assembly.out/err、profile-const-smoke.out/err。

## 2026-11-14：风廓线分配与保存收尾（用户定）

- ChartCore 删除构造时随即被实际配置替换的历史环分配；TaskCore 保存端直接遍历原帧，不分配三组风向/风速数组，线程只捕获已有 DAQParameters、同步时间和结果元组。Algorithm 纠正四束业务下限注释。四束历史、数学算法、JSON 格式与 detached 退出边界保持，无新包装层。
- Windows/MSVC Release 增量构建及公开头独立编译通过：Algorithm/build-1110、TaskCore/build-params、ChartCore/build-current；CTest 分别 6/6、5/5、4/4，共 15/15。saving_contract 21 项断言通过，新增 Collector 在调用线程释放、原帧独立保存、同步时间区别于结果时间、完整上下文与 JSON 字段顺序/数值/缺测/静风格式检查。
- 主程序 LiDAR_DataACQ、laser_assembly 增量构建通过，以上构建日志未发现编译器 Warning/Error。laser_assembly 8 秒自行正常退出，四设备、三任务、九图页及原帧传递验证通过；主程序离屏存活 8 秒后仅终止本次冒烟进程，两份 stderr 为空。不将存活测试计作主程序自然退出或实物采集验证。
- 原启动入口对应 build/Release/LiDAR_DataACQ.exe 已更新。无 QML 修改，未重复全量 qmllint；未做 Linux、板端或实物测试。不新增保存排空，既有待办保持。
- 本地依赖提交：Algorithm 530bd5f、ChartCore 10e5b77、TaskCore 7e92765。主程序继续使用既有本地源码覆盖，不修改远端固定版本；不推送、不发 Release。
- 证据：三个库 build 目录 profile-save-build.log、Testing/Temporary/LastTest.log；主程序 build/profile-save-build.log、profile-save-assembly.out/err、profile-save-smoke.out/err。

## 2026-11-14：风廓线原帧跨库直传（用户定）

- Algorithm 删除 WindProfileView、shareWindProfile 和旧共享指针类型。DAQDevice 按通道 Spec 传递具体只读原帧元组，官邸直接以 Qt 信号实现；图表历史只持本通道原帧，保存线程持同一原帧。不增加数据包装、四束缓存或算法变更，保存 JSON 格式保持。
- Windows/MSVC Release 构建通过：Algorithm/build-1110、TaskCore/build-params、ChartCore/build-current、HfnlDevice/build-daq、LidarQDevice/build-daq、cdl5Device/build-1109、SimCardDevice/build-params；对应 CTest 为 6/6、5/5、4/4、1/1、1/1、3/3、3/3。已配置的公开头独立编译随各库构建执行。
- 主程序 LiDAR_DataACQ 与 laser_assembly 构建通过；laser_assembly 自行正常退出，四设备、三任务、九图页及原帧 QML 传递验证通过，每张图仅多持本通道一份。主程序离屏存活 8 秒后仅终止本次冒烟进程，stderr 为空，不将其计作自然退出验证。build-wind-history CTest 1/1 通过。
- simonly/build-gmb 本地源码覆盖 Release 构建与 CTest 10/10 通过，包含 simonly_runtime、三任务页面和仿真采样。删除旧全局元类型登记，未更新 Docker 交付。
- CMake all_qmllint 执行结束，返回 0，但输出仍含 QObject 模板基类识别、Qt.AlignTop 和未使用导入等告警，不宣称零告警；日志未出现本轮 profilesReady、appendProfiles 或 WindBarbChart 新入口告警。实际 QML 页面测试另行通过。
- 新增/适配验证覆盖：排队期间原帧保活、数据地址不变、历史覆盖与最后份额释放、缺测 nullopt 与有效静风、保存通道名称/高度/ENU 转换以及空首通道跳过后的 JSON。
- 旧 prototypes/sim-surface 是早期处理器和信号接口快照，不纳入当前构建，不为它恢复兼容层；README 已标明替代验证入口。tests/device-lifecycle 只适配新信号声明，未重跑该旧整套。
- 原启动入口对应 build/Release/LiDAR_DataACQ.exe 已更新，依赖继续使用本地源码覆盖；未更新远端固定版本，未推送、未发 Release。未做 Linux、板端或实物验证。
- 证据：各上述构建目录 direct-profile-build.log（若有）和 Testing/Temporary/LastTest.log；主程序 build/direct-profile-smoke.out/err、direct-profile-assembly.log、direct-profile-qmllint.log。

## 2026-11-13：仿真直接持有风场帧（用户定）

- SimSceneStamp/SimSamplingInput 直接保存 shared_ptr<const WindField::Frame>；合成器复用原帧 hasValidGrid/windAt。只有 truthReady 和 publishTruth 在绘图边界包装视图。DAQ、绘图、保存接口、四束历史和算法保持。
- 新增测试：场景环覆盖后采样输入仍持有同一数组，最后份额释放后原帧销毁；插值及相同随机种子下原帧/旧视图路径的谱完全一致；无效网格和空帧拒绝；真实 QML 页面 captureScene/publishTruth 交付相同时间和数组，页面销毁后绘图份额仍可读取。原累积窗口、随机序列及重连验证保留。
- Windows/MSVC Release：SimCardDevice build-params 增量构建、公开头独立编译通过，CTest 3/3；Algorithm build-1110 回归 6/6；主程序及 laser_assembly 增量构建通过，无编译器警告。
- 主程序离屏存活 8 秒后仅终止本次测试进程；laser_assembly 自行正常退出，四设备、三任务及九图页装配通过，两份 stderr 为空。
- 主程序旧 device-lifecycle 及 sim-surface 原型适配源码但未重跑整套；未做 Linux、板端、实物或主程序自然退出验证。SimCardDevice 本地提交 4dcdb73，继续沿用本地源码覆盖与原启动入口，未修改远端固定版本，不推送、不发 Release。
- 证据：SimCardDevice/build-params/direct-field-build.log、Testing/Temporary/LastTest.log；Algorithm/build-1110/Testing/Temporary/LastTest.log；主程序 build/direct-field-build.log、direct-field-smoke.out/err、direct-field-assembly.out/err。

## 2026-11-13：风廓线高度接口整理（用户定）

- Algorithm：删除 VerticalWindProfileUnit::heightAt；测试直接验证高度起点 15 m、步进 7.5 m。构造函数按 Spec 默认构造补条件 noexcept，编译期同时验证不抛异常和可能抛异常的规格；清理 DAQChannelSpec.h 无用的 <utility>，测试显式包含自身所需的该头。
- 数据布局、四束历史和算法不变。Windows/MSVC Release：Algorithm build-1110 增量构建及公开头独立编译通过，CTest 6/6；主程序 LiDAR_DataACQ、laser_assembly 增量构建通过，构建日志无编译器警告。
- 主程序离屏存活 8 秒后仅终止本次测试进程；laser_assembly 自行正常退出，四设备、三任务及九图页装配通过，两份 stderr 为空。未验证实物、Linux 或主程序自然退出。
- Algorithm 本地提交 9b65e74；主程序继续使用本地源码覆盖，原启动入口不变，未改远端固定版本，不推送、不发 Release。
- 证据：Algorithm/build-1110/profile-interface-build.log、Testing/Temporary/LastTest.log；主程序 build/profile-interface-build.log、profile-interface-smoke.out/err、profile-interface-assembly.out/err。

## 2026-11-13：通道规格与行视图借用（用户定）

- Algorithm：Spectrum::row 仅允许左值调用，const 右值重载删除；DAQChannelSpec 要求 default_initializable 且非 final。数据布局、四束历史和算法不变。
- 编译期验证新增普通/const 左值可借用、普通/const 右值拒绝，以及删除/私有默认构造和 final 规格拒绝；原数组尺寸、行边界、constexpr/noexcept 与数值验证保留。
- Windows/MSVC Release：Algorithm build-1110 增量构建及公开头独立编译通过，CTest 6/6；主程序 LiDAR_DataACQ 与 laser_assembly 增量构建通过，构建日志无编译器警告。
- 原主程序离屏存活 8 秒后仅终止本次测试进程；laser_assembly 自行正常退出，装配验证通过，两份 stderr 为空。未做实物、Linux 或主程序自然退出验证；本轮无 QML 修改，不重复 QML 全量检查。
- Algorithm 本地提交 3035759，主程序沿用本地源码覆盖和原启动入口；未修改远端依赖版本，不推送、不发 Release。
- 证据：Algorithm/build-1110/spec-contract-build.log、Testing/Temporary/LastTest.log；主程序 build/spec-contract-build.log、spec-contract-smoke.out/err、spec-contract-assembly.out/err。

## 2026-11-13：数组传输收尾（用户定）

- 仿真首段谱移动接管；角度窗口改为只读共享份额跨 QML 和采样边界；风场工厂直接收时间和网格参数；WindProfile::Calc 合并实现；Surface 轴配置直接构造。DAQChannelSpec.h 按 Spectrum → RadialWind → VerticalWindProfileUnit 排列。四束历史、算法、随机序列和取消链不变。
- Windows/MSVC Release 增量构建及公开头独立编译通过。Algorithm build-1110 CTest 6/6、ChartCore build-current 4/4、SimCardDevice build-params 3/3、TaskCore build-params 5/5、主程序 build-wind-history 1/1，共 19/19。新增仿真专项验证时变角度/风场、细分累积、缺数据、随机序列和重连；QML 测试验证真实历史返回、队列保活、源图销毁后同一数据地址及最后份额释放。
- 原 build/Release/LiDAR_DataACQ.exe 已重新构建，离屏存活 8 秒后只终止本次测试进程；laser_assembly 8 秒自行正常退出，四设备、三任务和图页装配通过。两份 stderr 为空。存活测试不代表实物采集或主程序自然退出验证。
- all_qmllint 完成，退出码 0；19 条 Info，零 Warning/Error。Release 构建日志无编译器警告。
- 本地配套提交：Algorithm e7a172a、ChartCore e0cac10、SimCardDevice 923f529。
- 旧 device-lifecycle 仅适配源码，未重跑整套旧测试。原启动入口不变，仍用 CMake 本地源码覆盖；本轮未验证 Linux、板卡和远端干净拉取，不推送、不发 Release。
- 证据：各库构建目录 transport-build.log、Testing/Temporary/LastTest.log；ChartCore 的 transport-qml-build.log；主程序 build/transport-build.log、transport-qmllint.log、transport-smoke.out/err、transport-assembly.out/err。

## 2026-11-13：对象操作策略与旧数组跨库迁移（用户定）

- Algorithm 新增 DISABLE_COPY / DISABLE_MOVE / DISABLE_COPY_MOVE、ValueObject / StationaryObject；concept 检查操作能力，不反射函数体或证明 default 写法。新旧大数组、风场帧和历史禁止复制移动，普通数学值接入编译期断言。
- TaskCore、ChartCore、国实、国耀、仿真卡和 CDL5 的谱/径向风/CNR 传输同步改为只读共享份额；QML 元类型在边界登记。保存仍读取原字段，格式、算法、重试和取消行为不变。风廓线视图保活具体帧并借用数据，历史通过所有者指针替换。
- Windows/MSVC Release：Algorithm build-1110 CTest 6/6；TaskCore build-params 5/5；ChartCore build-current 4/4；HfnlDevice build-daq 1/1；LidarQDevice build-daq 1/1；SimCardDevice build-params 2/2；cdl5Device build-1109 3/3；主程序 build-wind-history 1/1，共 23/23。各库公开头独立编译通过。新增验证覆盖禁复制/移动、排队消息和隐藏图页保活同一数据地址、替换后释放旧帧。
- 主程序 LiDAR_DataACQ 与 laser_assembly Release 增量构建通过。原 build/Release/LiDAR_DataACQ.exe 离屏运行 8 秒存活后由测试终止；laser_assembly 8 秒自行正常退出，确认四设备、三任务、九个平铺图页和唯一后端；两者 stderr 均为空。主程序存活测试不证明自然退出或真实硬件采集。
- all_qmllint 完成，退出码 0；19 条 Info（如未使用 import），零 Warning/Error。最终构建日志未出现编译器警告。
- 本地配套提交：Algorithm cc89cc9、TaskCore 86d0672、ChartCore 1564eac、HfnlDevice c03c49a、LidarQDevice b49f9fe、SimCardDevice 4d8159e、cdl5Device 6998eb0。
- 使用 build/CMakeCache.txt 的本地源码覆盖，原启动脚本及固定远端提交不变。旧 device-lifecycle、module-boundaries、sim-surface 原型仅适配源码，本轮未声明其完整构建通过；实际执行范围以上述测试为准。未验证 Linux、远端干净拉取或板卡，不推送、不发 Release。
- 证据：各库构建目录 object-policy-*-build.log、Testing/Temporary/LastTest.log；主程序 build/object-policy-build.log、object-policy-smoke.out/err、object-policy-assembly.out/err。

## 2026-11-12 Vec3 缺测外置与数值运算（用户定）

- Algorithm：Vec3 删除有效位、Empty 和 bool 转换；缺测由风廓线层的 optional<Vec3> 表达。补齐向量减法/取负与矩阵右数乘。
- ChartCore、TaskCore、SimCardDevice 及相关官邸/主程序测试同步适配；缺测不参与插值、不画风羽，保存为 JSON null；有效静风保持零。
- MSVC Release：Algorithm build-1110（/W4 /WX、公开头）CTest 2/2；TaskCore build-params CTest 5/5；ChartCore build-vec3-optional（重新配置当前编译器）CTest 3/3。绘图专项验证缺测透明占位与有效静风图元；保存专项验证各缺测字段 null。
- 本地依赖覆盖：主程序 build/virtual-lifecycle 增量构建、CTest 8/8；tests/wind-profile 在 build/vec3-wind-profile 独立构建、CTest 1/1。没有连接实物或执行硬件命令。
- 主程序运行包/启动入口和固定远端依赖未更新；官邸独立 smoke 与历史原型仅同步源码，未分别构建。不推送。

## 2026-11-04：Device 简单类型别名整理（CollectorType 按用户裁定暂留）

删除 HandleType、FeedType，OnStream 直接使用 CollectorT::Feed；qmlHolder 未改。尝试删除 CollectorType 并让 DAQ/GMB 显式接收 Collector 类型时，MSVC 在国耀/CDL5 的结构体配置模板与协变 device() 返回组合报 C2062；无 Qt 最小复现保留于 build/covariance-probe.cpp。恢复 CollectorType、族接口及全部官邸，失败实现未保留。用户随后确认暂留 CollectorType，避免扩大改动；本次仅同步裁定说明，源码不变，不重复构建或冒烟。

最终版本：DeviceCore Windows Release 构建、公开头编译和 CTest 1/1 通过；主程序增量构建通过，保留 12 条既有 Qt C4702 警告。八秒离屏冒烟存活，仅原有 FT_New_Face 提示，新增 stderr 为零。原启动入口可执行文件已更新；未测试 Linux、真实连接或自然退出。证据：build/build-device-aliases.log、build/smoke-device-aliases.json；DeviceCore/build/build-device-aliases.log。本地固定 DeviceCore f7406c0，使用相邻源码覆盖，不声称远端可拉取，未推送、不发 Release。

# 维护操作

## 2026-11-12：核心库与配套依赖按固定版本推送（用户定）

- 按依赖顺序推送 DeviceCore `2686df4ad1da92fcc4b4bde582cbeffc46a30040`、Algorithm `001c3250b393ea32cb919591b2fbfb5ec421eedf`、TaskCore `6433d81c793cee227adce7ca2e355197e4965202`。主程序已固定引用的七个设备仓库（CDL5、国实、国耀、铭辰、亚安、仿真转台、仿真采集卡）及三个任务仓库也有未推送的配套提交，本轮一并推送，确保远端依赖闭合；其余五个依赖无需新推送。
- 主程序原 build 清除全部自有依赖的 FETCHCONTENT_SOURCE_DIR 覆盖及旧 TCM232_SOURCE_DIR，关闭缓存中的断网更新限制；保留 Boost 第三方缓存。18 项自有依赖均由 GitHub 地址检出，逐项核对完整提交与声明一致；不依赖相邻官邸源码。
- 两库 Windows Release 增量构建、公开头独立编译通过，CTest 分别 1/1、5/5。主程序现行生命周期探针构建及 CTest 8/8 通过，覆盖三个任务序列、在线替换、等待器、请求重提与取消；这些专项使用现有本地测试构建，远端集成以原 build 的构建为准。
- 主程序原 build 使用上述远端检出完成 Windows Release 构建，无编译警告；配置仍有既有 Qt6TaskTree / Qt6QmlAssetDownloaderPrivate 可选组件提示。8 秒离屏冒烟存活，指定系统字体目录后仅有既有 `FT_New_Face failed with index 0 : 2`，新增 stderr 为零；只结束本次冒烟进程，不涉及实物连接或自然退出验证。原启动脚本仍指向已更新的 build/Release/LiDAR_DataACQ.exe。
- 本轮不修改运行逻辑、不发布 Release。此前“手动运动切换残留定位重试”和“收包线程计算耗时余量”两项待办保持；板卡、板端 PS 源码、simonly、旧 sim-ui 与交付包均未操作。
- 证据：DeviceCore、TaskCore 的 build-params/publish-20261112-build.log、publish-20261112-test.log；主程序 build/publish-20261112-configure.log、publish-20261112-remote-audit.json、publish-20261112-build.log、publish-20261112-smoke.json 及 stdout/stderr，build/virtual-lifecycle/publish-20261112-build.log、publish-20261112-test.log。

## 2026-11-12：直接依赖与等待器、完成冻结说明整理（用户定）

- DeviceCore 删除 RunBase 未使用的 optional 包含；TaskCore 删除 GMBCollector 的 memory、DAQDevice 的 QVector 包含，DAQDevice 显式包含 FamilyBase.h。纠正等待器复制请求参数/结果份额及 Collector::feed 完成冻结的旧注释，同步两库 README 和技术说明。
- 四个生产头去除包含、行注释和空白后，与各仓修改前提交一致。运行、保存、重试与取消逻辑不变，之前两项待办未改；未新增测试或运行状态。
- Windows Release：DeviceCore、TaskCore 增量构建及公开头独立编译通过，CTest 分别 1/1、5/5。主程序原 build 增量构建通过，三份构建均无编译警告；配置保留既有 Qt 可选组件缺项提示。
- 原启动入口的 build/Release/LiDAR_DataACQ.exe 已更新。8 秒离屏冒烟存活，仅有既有 `FT_New_Face failed with index 0 : 2`，新增 stderr 为零；只结束本次冒烟进程，未做自然退出、Linux 或实物验证。
- 本地依赖顺序：DeviceCore `2686df4ad1da92fcc4b4bde582cbeffc46a30040` → TaskCore `6433d81c793cee227adce7ca2e355197e4965202` → 主程序固定版本。使用相邻源码覆盖，未验证远端拉取；未推送，不发 Release。
- 证据：两库 build-params/header-contract-cleanup-build.log、header-contract-cleanup-test.log；主程序 build/header-contract-cleanup-build.log、header-contract-source-audit.json、smoke-header-contract-cleanup.json 及 stdout/stderr。

## 2026-11-12：删除驻留派生值和重复保存判断（用户定）

- TaskCore 删除 GMBCollector 的 hold_，settled 直接以 max(parameters.hold, kMinHold) 判定，保留最小驻留约束。DAQDevice 的两个保存调用不再重复判断 saveRoot，AcqSaver 入口判断保持。
- 纠正 FamilyBase 请求提交时机、TaskBase 参数校验两条旧注释，并同步保存边界说明。运行、保存、重试与取消逻辑不变，之前两项待办未改。
- Windows Release：TaskCore 增量构建及公开头独立编译通过，CTest 5/5；既有测试覆盖最小/较长驻留、重试与重新进圈计时、停止回报和完成冻结，以及处理消费、JSON 保存和 QML。主程序原 build 增量构建通过，两份构建均无编译警告；配置保留既有 Qt 可选组件缺项提示。
- 原启动入口的 build/Release/LiDAR_DataACQ.exe 已更新。8 秒离屏冒烟存活，仅有既有 `FT_New_Face failed with index 0 : 2`，新增 stderr 为零；只结束本次冒烟进程，未做自然退出、Linux 或实物验证。
- 本地固定 TaskCore `01c1a9b2d97149720e904d5f5414144ccbc6f4af`，继续相邻源码覆盖，不声称新提交可从远端拉取。未推送，不发 Release。
- 证据：TaskCore/build-params/hold-save-cleanup-build.log、hold-save-cleanup-test.log；主程序 build/hold-save-cleanup-build.log、build/smoke-hold-save-cleanup.json 及 stdout/stderr。

## 2026-11-12：完成帧保存入口与头文件整理（用户定）

- TaskCore 的 AcqSaver::saveFrame 改为 `shared_ptr<const C>`，直接移交只读份额给保存线程；删除 remove_const、Collector 别名和多余转换。保存测试在收齐后转交只读份额，并在编译期检查只读调用可用、可写份额不能直接推导调用。
- 清理 AcqSaver.h 的 span、type_traits、QVector 与 GMBDevice.h 的 cmath、QVariantMap，补齐元组、字节、IO、Qt 列表等直接依赖，保存测试同步补齐依赖。保存格式、独立线程、重试和取消逻辑均不改，之前两项待办保持。
- Windows Release：TaskCore 增量构建及公开头独立编译通过，CTest 5/5（包括帧与风廓线 JSON、处理消费链、驻留及 QML）；主程序原 build 增量构建通过，两份构建均无编译警告。重新配置仍有既有 Qt6TaskTree / Qt6QmlAssetDownloaderPrivate 缺项提示，不影响本次构建。
- 8 秒离屏冒烟存活，stderr 只有原有 FT_New_Face 提示，新增为零。原入口仍指向本次更新的 build/Release/LiDAR_DataACQ.exe；没有新增启动入口。
- 主程序固定本地 TaskCore `6e2ab390987eec3b3f3cd6638ba483104775395e`，继续相邻源码覆盖，未验证远端拉取。证据：TaskCore/build-params/readonly-save-build.log、readonly-save-test.log；主程序 build/readonly-save-build.log、smoke-readonly-save.json 及 stdout/stderr。
- 未做 Linux、实物或自然退出验证；本轮仅本地提交，不推送、不发 Release。

## 2026-11-12：GMB 私有配置与生命周期测试名称整理（用户定）

- TaskCore 的 GMBCollector 将容差、驻留时间、启动命令、停止命令和看门狗时限五个 const 成员收为 private；型号继续在构造时交入，未改判定、重试或取消逻辑。
- 主程序生命周期测试统一请求参数命名：run_awaiter_rejection / --rejected-requests、run_awaiter_requests / --request-resubmission、daq_request_lifecycle / --daq-request-lifecycle；相应函数名、断言文案、连接关闭负例参数和 README 同步。构造负例改名 reject_missing_arguments，准确说明其检查的是测试夹具的必填参数。保留全部有效场景及断言条件；去除注释、字符串并对齐已声明的标识符改名后，probe.cpp 的执行代码与本轮前一致。
- Windows Release：TaskCore 增量构建及公开头编译通过，CTest 5/5；主程序生命周期探针增量构建通过，CTest 8/8（含三种真实任务序列）；主程序原 build 增量构建通过。三份构建日志均无编译警告。
- 两个编译拒绝用例均命中预期原因：reject_missing_arguments 为 ProbeCore 缺少构造参数的 C2512，reject_missing_decode 为 MissingDecode 未实现纯虚接口的 C2259，无其他编译错误。8 秒离屏冒烟存活，仅原有 FT_New_Face 提示，新增 stderr 为零。
- 主程序固定本地 TaskCore bc27e03ffdb1b69e73ff6c89b10ef8176a3e11a0，沿用相邻源码覆盖；新提交未推送，不称远端可拉取。原启动入口仍指向已更新的 build/Release/LiDAR_DataACQ.exe。之前“手动运动切换残留定位重试”和“收包线程计算耗时余量”两项待办不动。
- 证据：TaskCore/build-params/private-config-build.log、private-config-test.log；主程序 build/virtual-lifecycle/private-config-build.log、private-config-test.log、private-config-negative.json，build/private-config-build.log、build/smoke-private-config.json 及 stdout/stderr。未做 Linux、实物或自然退出验证；不推送、不发 Release。

## 2026-11-12：Device / Task 审查收尾（用户定）

- 任一参与设备被外部促停即结束整项协程是既定设计；TaskBase 的 cancelRun、锁/完成链和销毁登记逻辑均不改。此前“手动运动切换残留定位重试”和“收包线程计算耗时余量”两项待办保持。
- DeviceCore 删除无用户的 CollectorType；TaskCore 删除 GMBCollector::target，调用方直接读 parameters.target。单卡 runTest 接收已校验的 DAQParameters；驻留首末时刻合为 optional<pair>，保持连续驻留、重试和完成冻结语义。
- GMB 旧原型测试迁入 TaskCore 的 gmb_collector_contract，使用当前参数构造接口，删除主程序旧 GMB 测试及 --gmb-dwell 入口。主程序 collector-data 剩余 DAQ 原型测试仍为旧接口，README 已明确不属于本轮验证入口；未声称该历史套件通过。
- Windows Release 验证：DeviceCore 增量构建、公开头编译及 CTest 1/1 通过；TaskCore 增量构建、公开头编译及 CTest 5/5 通过（含驻留 4.22 秒、单卡有效参数连续采集与取消）。主程序原 build 增量构建通过，以上构建均无编译警告；8 秒离屏冒烟存活，仅保留原有 FT_New_Face 提示，无新增 stderr。
- 本地依赖顺序：DeviceCore 37ccc279505f75390c92eefef960675ccff37307 → TaskCore d1792a82b3112a3e03cba3217c83e2164bd8678a → 主程序固定版本。使用相邻源码覆盖；这些新提交尚未推送，不称远端可拉取。
- 证据：两个库 build-params/review-cleanup-build.log、review-cleanup-test.log；主程序 build/review-device-task-build.log、build/smoke-device-task-review.json 及 stdout/stderr。原启动入口及其 build/Release/LiDAR_DataACQ.exe 已原地更新。未做 Linux、实物或自然退出验证，不推送、不发 Release。

## 2026-11-12：纠正结构注释并登记审查待办（用户定）

- 本地库提交：DeviceCore 14c4ed5、TaskCore 20b6715；只改注释和 README，不修改主程序固定依赖或本地源码覆盖。
- 整理 DeviceCore、TaskCore 的现行注释和 README：族模板继承 Device、onStream/onConsume 使用虚函数、请求参数直接构造 Collector、DAQ 在收包线程计算径向风/CNR，主线程发显示信号并提交独立线程保存。旧阶段记录归入历史区；同步主程序入口和技术说明。
- 两项仅列待办：手动运动切换残留旧定位重试，以及收包线程处理耗时余量。前者离线假传输复现 `goto → scan → goto`；后者仍为待负载验证的时序风险，不称已复现故障。本轮未修改两条运行链路。
- 验证：六个修改的 C++ 头文件去除注释及空白后与原提交代码一致；DeviceCore、TaskCore Windows Release 增量构建（含公开头编译）通过，无编译警告；CTest 分别 1/1、4/4 通过。离线运动切换复现再次运行通过；三个仓库 `git diff --check` 通过。
- 证据：DeviceCore/build-params/comment-review-build.log、DeviceCore/build-params/Testing/Temporary/LastTest.log；TaskCore/build-params/comment-review-build.log、TaskCore/build-params/comment-review-test.log；离线复现程序位于本机临时目录 lidar-review-motion-20261112/build/Release/motion_review.exe。
- 仅注释和说明修改，不重建主程序或更新原启动入口；未做实物、Linux 验证，未推送、不发 Release。

## 2026-11-12：通道改为概念、收集器持有通道元组（用户定）

- 提交：TaskCore 8e0b9e1、cdl5Device 4378870、HfnlDevice 488d9ef、LidarQDevice 1b4dd23、SimCardDevice 0cbab42；三个云台与三个任务只更新固定版本。
- 验证（MSVC 19.52.37029）：TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-12：通道规格收紧为类型（用户定）

- 提交：TaskCore 6b42580、cdl5Device 0ff70c4、HfnlDevice bd82ab8、LidarQDevice 71c2165、SimCardDevice 4265f2f；三个云台与三个任务只更新固定版本。
- 平台变化：本机 Visual Studio Build Tools 在会话中升级，MSVC 工具集由 14.51.36231 换为 14.52.37025（cl 19.52.37029），旧目录已删除。需要重新配置的构建目录会找不到旧 cl.exe 而失败；处理为把各构建目录的 CMakeFiles/4.3.1-msvc1 改名为 .bak-14.51，让 CMake 重新探测编译器，缓存里的源码覆盖保持不变。
- 验证（MSVC 19.52.37029，全部重建）：Algorithm 1/1、DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：删除零风速参考在带内的运行时判断（用户定）

- 提交：Algorithm 001c325、TaskCore c554c7b、cdl5Device e35e616、HfnlDevice 047f4a9、LidarQDevice 6a9272a、SimCardDevice 2e93ea2；三个云台与三个任务只更新固定版本。
- 验证：Algorithm 1/1、TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，wind-profile 1/1，all_qmllint 0 警告 0 错误 19 Info，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：Device::start 直接收请求参数（用户定）

- DeviceCore e5ede7d、TaskCore 8ba73dd；下游官邸与任务只更新固定版本。start 内部以参数构造收集器，删除空收集器判断；生命周期探针改为直接交请求参数。
- 验证：DeviceCore 1/1、TaskCore 4/4、七个官邸与三个任务全过，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：速度改为两个 double 参数（用户定）

- 提交：TaskCore 89f1511、McztDevice 4f18621、SqafDevice 99053c2、SimGimbalDevice f30a288、FixedTask d16ebb0、CycleTask f898ece、SnakeTask 07ca36f；四张采集卡只更新固定版本。生命周期探针与 editor-submit.qml 同步新签名。
- 验证：TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，all_qmllint 0 警告 0 错误 19 Info，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：begin 收归 FamilyDevice（用户定）

- TaskCore ebb865f；下游官邸与任务只更新固定版本。
- 验证：TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：机制专项改用 DeviceCore 层测试设备（用户定）

- 生命周期探针删除 RoutingSetting（参数之外的静态输入）；RoutingCollector 回到“参数 + 型号常量”（不设看门狗、无闸门）。在线替换、旧完成与看门狗、排队完成、陈旧尝试、同步断联清理、重连前排队状态六个专项改用 TimedCore = Device<ProbeHandle, TimedCollector>，时限、进料闸门与随帧上下文都在 TimedRequest 参数里，看门狗按同一参数另造的重试斗与首斗一致。
- 验证：virtual-lifecycle Release /W4 零警告，CTest 8/8。只改测试，生产代码未动。未推送。

## 2026-11-11：参数下放到 Collector，删除 makeSelf（用户定）

- 提交：DeviceCore 5a9a420、TaskCore 114e28e、McztDevice 762d3c1、SqafDevice 26f298b、SimGimbalDevice 54c2ae8、cdl5Device f289bfe、HfnlDevice 2fa9902、LidarQDevice 18dde20、SimCardDevice 0f13274、FixedTask f6dba0f、CycleTask 35ade58、SnakeTask 89aab0f。生命周期探针：ProbeCollector 以 ProbeRequest（停机命令表）为参数；RoutingCollector 的看门狗时限与进料闸门改由作用域内的 RoutingSetting 设定，首斗与看门狗另造的重试斗读同一份设定；接入约束测试改为检查“能由本族参数构造”。
- 验证：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：谁消费谁判断——onData 判空，onFeed 收有效值（用户定）

- 提交：DeviceCore cfb885c、TaskCore 35d6a73；下游官邸与任务只更新固定版本。生命周期探针 ProbeCollector 改签名。
- 验证：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：GMBParameters 改名与到位须连续在圈内（用户定）

- 提交：TaskCore d2555b6、McztDevice 2711306、SqafDevice a80f86a、SimGimbalDevice 752418a、FixedTask 3a4bc95、CycleTask 759c444、SnakeTask 46a84d2、cdl5Device 1983480、HfnlDevice 404deb2、LidarQDevice 994c69d、SimCardDevice fd74a91。tests/collector-data 是旧原型接口（createPrototype）的历史专项、早已不在构建入口内，其“出圈不重置起点”的断言与新判据相反，未改。
- 验证：TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未连实物。未推送。

## 2026-11-11：Device::stop 返回 bool，issueStop 去掉重复准入（用户定）

- DeviceCore 0a6bd8d、TaskCore e6c06b8；下游官邸与任务只更新固定版本。设备页停止：被任务占用时 Device 验锁拒绝、返回 false；未连接时返回 true 但不发停机命令（QML 会记“已下发：停止”）。生命周期探针相应改为断言不记日志。
- 验证：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：无条件停机、断联促停与手动前往走运行槽（用户定）

- 提交：DeviceCore 5a36bf0、TaskCore 2a37a90、McztDevice e114e54、SqafDevice 6795bd9、SimGimbalDevice 320a56c、cdl5Device e38482d、HfnlDevice 5c96d07、LidarQDevice 8980fd3、SimCardDevice d1cc445、FixedTask 1a316f7、CycleTask 4a038ce、SnakeTask d721169。生命周期探针的 ProbeCore / RoutingDAQ 以空 stopCommands 保持原有停机计数；探针云台删除旧覆写。
- 验证：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未连实物，云台与 CDL5 的停机命令实际下发未经硬件验证。未推送。

## 2026-11-11：参数只能经 paramsFor 造出（用户定）

- 提交：TaskCore fd02f36、McztDevice 95c7c88、SqafDevice 0b86cac、SimGimbalDevice a4c9962、cdl5Device 1351a2c、HfnlDevice c978d14、LidarQDevice f6fed33、SimCardDevice 7a8938d、FixedTask 31a0f75、CycleTask edd3b14、SnakeTask d640213。生命周期探针以派生通行证的 daqParams 造测试参数；原“参数不合型号由 begin 拒收”的批量拒收用例改为由被他人占用的设备触发 begin 拒收；云台越界改为检查 paramsFor 造不出参数。
- 验证：TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-11：族基改名为 GMBFamily / DAQFamily（用户定）

- 提交：Algorithm a7a3b8a、TaskCore db8e54b、McztDevice 0056a4c、SqafDevice 7e898f1、SimGimbalDevice 0ba62a5、cdl5Device 7815f6f、HfnlDevice 22cb2e4、LidarQDevice f7383b4、SimCardDevice 3ba3b45、FixedTask fa0530a、CycleTask e55787c、SnakeTask 7d4f912。代码与描述现状的文档统一改名；带日期的裁定与验证记录、prototypes/ 历史原型保留原名。改动的官邸与任务仓库同时把自身固定的依赖更新到当前提交。主程序 36831fe 只含改名，固定版本与本记录在其后一条提交（首次提交时 1Password 签名失败中断了依赖提交）。
- 验证：Algorithm 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：Windows Release 2.4.0（用户定，移植测试）

- 版本升为 2.4.0（用户定：架构未重新设计，按次版本）。按 Algorithm → HandleCore → ChartCore → DeviceCore → TaskCore → 四采集卡的顺序推送依赖，主程序与 simonly 随后推送。
- 全新 `build/r240` 配置 MSVC x64 / Qt 6.11.2，无 FetchContent 源码覆盖；18/18 项依赖的 GitHub 地址、检出提交与声明一致且工作区干净（`remote-pins.json`；Boost 归档目录无独立 .git，不计入）。Release 构建零警告，版本资源 2.4.0；laser_assembly 通过；all_qmllint 0 警告 / 0 错误 / 19 Info。
- make_dist 输出到新目录 `dist/LiDAR_DataACQ-2.4.0-win64`（1865 个文件、82.3 MB；原 `dist/LiDAR_DataACQ` 为旧 1.1.0 产物，未改动）；check_dist 干净 PATH 8 秒存活、无额外 stderr，DIST OK。第三方源码包由 2.3.0 材料更新：module-commits.json 换为本版 18 项提交，HandleCore THIRD_PARTY_NOTICES 与 cdl5Device README 换为本版，重算 SHA256SUMS；ZIP 条目统一用 / 分隔。
- 本版所有 DAQ 改造均未连接实物验证，用于移植测试。证据：`build/r240/` 内 configure.log、build.log、remote-pins.json、assembly.*、lint-release.log、package.log、package-smoke.log。

## 2026-11-10：凑帧缓冲与状态归官邸（用户定）

- 提交：TaskCore 67f454b、cdl5Device 800cf66、HfnlDevice 653ae7a、LidarQDevice 24a539d、SimCardDevice a2284ab。生命周期探针 RoutingCollector 改为 assemble。
- 验证：TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。未改 QML，未重跑 all_qmllint。未推送。

## 2026-11-10：DAQ 收包与解析分离（用户定）

- 提交：TaskCore 5eb2f2c、cdl5Device e2f0451、HfnlDevice fcc673d、LidarQDevice e721a21、SimCardDevice 205a7c6。生命周期探针 RoutingCollector 改为一字节一帧、decode 给出一路最小通道。verify-wind-profile 与 verify-module-boundaries 两个构建目录补上 HandleCore 源码覆盖（主程序已固定只在本地的 HandleCore 提交，原目录拉取失败）。
- 验证：TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，8 秒冒烟与基线一致；simonly 9/9。本次未改 QML，未重跑 all_qmllint。未推送。

## 2026-11-10：抽取 FamilyBase 与 FamilyDevice（用户定）

- TaskCore 584185b：新增 FamilyBase.h；云台 device() 改为返回 DeviceBase&，生命周期探针与 simonly runtime 改为直接在设备对象上调用 open/close/property 与连接信号。
- 验证：TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2、三个任务各 1/1，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：DAQ 判齐改由通道产物长度判断（用户定）

- TaskCore 4628fdc：删除 processed_；生命周期探针的 RoutingCollector 补一路最小通道（一门 × 四频点），收料时填谱再 complete。功率谱网格无效、处理不出结果的帧不再判齐，交由看门狗重试。
- 验证：TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：删除 DAQChannel::calibrated 转发（用户定）

- TaskCore f7defff、cdl5Device 322dfd6：调用处直接用 RadialWind::inBand。
- 验证：TaskCore 4/4、cdl5Device 3/3；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致。未推送。

## 2026-11-10：收包与消费改为虚函数钩子（用户定）

- DeviceCore 4dfa8b4、TaskCore 4f5fb88：删除 OnStream/OnConsume 回调与 setOnConsume；生命周期探针 ProbeCore 覆写 onStream 转给测试闭包，RoutingDAQ 覆写 onConsume 审计完成次序。
- 验证：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、cdl5Device 3/3、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：launch 收状态份额原物（用户定）

- DeviceCore a6d9dfa、TaskCore 3077cdc（只更新固定版本）：launch 收 shared_ptr<const State>，start/restart 直接交份额。
- 验证：DeviceCore（HandleCore 本地源码覆盖）1/1；主程序原 build Release 零警告，生命周期 8/8，8 秒冒烟与基线一致。未推送。

## 2026-11-10：类外 inline 成员定义移入类内（用户定）

- 提交：Algorithm c42cff8、HandleCore 7ad9b38、DeviceCore a7c15dd、ChartCore 903d72c、TaskCore 00a9701（只更新固定版本）。共 29 处：27 处直接搬入；ChartLabelLayer 与 SurfaceRenderer 两处互相依赖改用回调。全仓复查无剩余类外成员定义。
- 验证：Algorithm 1/1、HandleCore 6/6、DeviceCore 1/1、ChartCore 3/3、TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，all_qmllint 0 警告/0 错误/19 Info，8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：看门狗重试复用 launch（用户定）

- DeviceCore bdcc0b5、TaskCore b6d6588（只更新固定版本）：launch 只发启动命令并按时限设看门狗；start 先 store、restart 先 CAS 再调用它。
- 验证：DeviceCore CTest 1/1、TaskCore 4/4；主程序原 build Release 零警告，生命周期专项 8/8（含看门狗重试），8 秒冒烟与基线一致；simonly 9/9。未推送。

## 2026-11-10：功率谱改为二维线性数组，显示真实斜距与频率（用户定）

- 提交：Algorithm 733d0e7、ChartCore a4cd765、TaskCore 4149454、cdl5Device 4ff1b13、HfnlDevice 458bd67、LidarQDevice 6d12971、SimCardDevice 8bc5acb；下游固定版本逐项核对。prototypes/rhi-spectrum 与 sim-surface 仍用旧曲面接口，未适配、未运行。
- 验证：Algorithm 1/1、ChartCore 3/3、TaskCore 4/4、cdl5Device 3/3（含初始轴标注与功率谱信号类型）、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，all_qmllint 0 警告/0 错误/19 Info，8 秒冒烟与基线一致；simonly 9/9。未连接实物、未在 Linux 验证。未推送。

## 2026-11-10：激光波长进族基、抽稀改收线性数组（用户定）

- 提交：Algorithm fde7608、ChartCore 60fd8a1、TaskCore 1d12d27、cdl5Device 3996fec、HfnlDevice 5bc68e4、LidarQDevice fb1b1b9、SimCardDevice d51b240；下游固定版本逐项核对。LidarQ 与仿真卡的风速系数由占位 1.0 变为 0.775 m/s/bin（按 1.55 μm）。
- 验证：Algorithm 1/1、ChartCore 3/3、TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告；主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries 1/1，all_qmllint 0 警告/0 错误/19 Info，8 秒冒烟与基线一致；simonly 9/9。未连接实物、未在 Linux 验证。未推送。

## 2026-11-10：线性数组 LinearArray（用户定）

- 提交：Algorithm e036f07、ChartCore fe35c37、TaskCore aa0201c、cdl5Device a55e7a6、HfnlDevice 5aad1e5、LidarQDevice f93c1ba、SimCardDevice f91395a；下游固定版本（含 TaskCore optional/qml 对 ChartCore）逐项核对指向新提交。
- 验证：Algorithm CTest 1/1、ChartCore 3/3（含错网格拒收与 QML 转交线性数组）、TaskCore 4/4、cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告。主程序原 build Release 零警告，laser_assembly 通过，生命周期 8/8，wind-profile 1/1，module-boundaries（新建 build/verify-module-boundaries，相邻源码覆盖）1/1 且后端头 /W4 /WX 单头编译零诊断，all_qmllint 0 警告/0 错误/19 Info，8 秒冒烟与基线一致；simonly 9/9。未连接实物、未在 Linux 验证。未推送。

## 2026-11-10：通道轴改为起点 + 步长，修复 Hfnl/LidarQ/仿真卡风羽回归（用户定）

- 发现的回归：2026-11-09 DAQ 第一步把族层风廓线改成非均匀帧，Hfnl、LidarQ、仿真卡页面的均匀 WindBarbItem 收不进（风羽图无数据）；同时这三张卡的通道斜距由原 RangeGate 的 (k+1)·门距 变成 k·门距。原冒烟与页面测试都不发风廓线信号，未能发现。现各页面测试经族信号推送数据并要求无 QML 警告；反向验证（Hfnl 页面故意传错类型）测试失败，还原后通过。
- 提交：Algorithm a877748、ChartCore 296a52b、TaskCore 5c75a25、cdl5Device 5c02e05、HfnlDevice 612c5a6、LidarQDevice 36b8970、SimCardDevice 5d2f43a（各含一条补固定版本的 build(deps) 提交）。
- 验证：Algorithm build-1110 CTest 1/1；ChartCore build-current CTest 3/3；TaskCore 4/4；cdl5Device 3/3、Hfnl 1/1、LidarQ 1/1、SimCard 2/2，均 Release 零警告。主程序原 build Release 零警告，laser_assembly 通过，生命周期专项 8/8，wind-profile 1/1，all_qmllint 0 警告/0 错误/19 Info 与基线一致，8 秒冒烟与基线一致；simonly 9/9。未连接实物、未在 Linux 验证。未推送。

## 2026-11-10：CDL5 只保留 ADC0 三门宽规格（用户定）

- cdl5Device 760573b：删除旧规格与两个旧页面，拍平为 Cdl5Device/Cdl5Module/Cdl5Collector；主程序 Workbench 改装配 `Cdl5Module`，laser_assembly 同步改名。
- 验证：cdl5Device build-1109 Release 零警告、CTest 3/3；主程序原 build Release 零警告，laser_assembly 通过，all_qmllint 0 警告/0 错误/19 Info 与基线一致，8 秒冒烟与基线一致。Linux DMA/pipeline 未运行；未连接实物。未推送。

## 2026-11-10：DAQ 参数合并与 paramsFor（用户定）

- TaskCore ed8bd51、cdl5Device b0e048c、HfnlDevice 4412416、LidarQDevice 4748888、SimCardDevice 3750101；主程序生命周期探针与 cdl5 测试改用合并后的参数，越界检查从 Collector 移到 paramsFor。
- 验证：各库独立构建零警告，TaskCore 4/4、cdl5Device 3/3、HfnlDevice 1/1、LidarQDevice 1/1、SimCardDevice 2/2；主程序增量 Release 零警告，laser_assembly 通过，8 秒冒烟与基线一致；生命周期专项 8/8；simonly 9/9。未推送。

## 2026-11-09：族改造系列推送与远端拉取验证（用户定）

- 用户指示推送。fetch 确认 14 个仓库均无远端新提交后，按依赖顺序推送 master：DeviceCore 040ee20..6196f25、TaskCore b42445a..dc1de03、McztDevice 6bc6ab5..4f16e9c、SqafDevice f8f0a65..09ed965、SimGimbalDevice a0fc76d..1064b7d、SimCardDevice 1eb3eca..27a33e3、cdl5Device b485887..c3f4882、HfnlDevice e96cdcc..a7eb3ca、LidarQDevice 3812076..b525a49、FixedTask 2a90053..7d80faf、CycleTask d872361..5b802dc、SnakeTask 7971e0e..05ac68b。
- 全新 build/r-1109b 无源码覆盖，18 项依赖从 GitHub 检出、逐项与声明一致，Boost 由固定哈希归档下载；Release 零警告，8 秒离屏冒烟 stderr 与基线一致。随后推送主程序。不发 Release，dist 不动。

## 2026-11-09：定位并修复 retiringBorrowedDevice 偶发崩溃

- 方法：在仿真卡与 DAQ 模板层预析构、任务的采集卡 destroyed 回调及用例各步插入临时 stderr 追踪（已全部删除）。预析构与回调均完整走完，中止发生在 card.reset() 之后以旧指针调用 task.start 的断言内。
- 原因与修复见待办同日条目（TaskCore dc1de03）。验证：TaskCore 独立 4/4；生命周期专项 8/8，device_lifecycle 连跑 5 次通过；主程序增量 Release 零警告；simonly 9/9。未推送。

## 2026-11-09：DAQ 请求改为按值参数（用户定，第二步）

- 改动：DeviceCore 6196f25（删除只读原型 start 重载）、TaskCore 5748915（DAQParameters、begin 经型号 create 造斗、删除 collectorFor 与验型）、cdl5Device c3f4882 / HfnlDevice a7eb3ca / LidarQDevice b525a49 / SimCardDevice 27a33e3（createPrototype → create）。生命周期探针：特制超时/闸门的机制用例直接调 Device::start；测试型号约定累积时间为负即造不出斗，用于拒收与回滚用例；复用输入专项改为参数请求下的撤单、批次完成次序与部分拒收；工厂概念用例改为 create 形制。
- 验证：各库独立构建零警告，DeviceCore 1/1、TaskCore 4/4、cdl5Device 3/3、HfnlDevice 1/1、LidarQDevice 1/1、SimCardDevice 2/2；simonly 9/9；主程序增量 Release 零警告，laser_assembly 通过，8 秒冒烟与基线一致；生命周期探针零诊断，除 device_lifecycle 外 7/7 通过。
- 发现：device_lifecycle 约 3/4 次在 retiringBorrowedDevice 第二轮（任务运行中销毁仿真卡）静默中止（0xc0000409）；暂存第二步改动、以第一步代码重建后同样复现，记入待办待查。本轮无 QML 改动，未重跑 all_qmllint。未测 Linux/实物，均未推送。

## 2026-11-09：DAQ 族去处理线程与通道归一（用户定，第一步）

- 改动：TaskCore ed49620（DAQChannel 与 DAQCollector 继承通道 vector、complete() 收包线程标准处理、DAQDeviceBase 纯 C++、DAQDevice<HandleT, CollectorT> 继承 Device、主线程消费与四束环、AcqSaver 并入核心并改为帧/风廓线 JSON）；cdl5Device b9568a8、HfnlDevice 84a840c、LidarQDevice 4dc2346、SimCardDevice 4fcf0f5 删除处理线程、中间 Core 与处理 lambda，只给通道规格；页面改接族信号。主程序 Workbench 采集卡名单改为 list<QtObject> 并删去不再使用的 Lidar.TaskUI 导入。
- 各库独立构建（相邻源码覆盖）均零警告：TaskCore 4/4（新 processing_contract 覆盖收包线程处理、主线程按通道信号与四束反演；saving_contract 覆盖帧/风廓线 JSON 字段、通道顺序、null 缺测与风向）；cdl5Device 3/3、HfnlDevice 1/1、LidarQDevice 1/1、SimCardDevice 2/2；simonly 9/9（运行时测试改接 spectrumReady）。
- 主程序：增量 Release 零警告；laser_assembly 通过；all_qmllint 0 警告 0 错误 19 Info（与基线一致）；8 秒冒烟 stderr 与基线一致。tests/device-lifecycle 零诊断、CTest 8/8：删除处理线程三项（workerOwnership/workerShutdown/workerConstructionFailure 与 BlockingDAQ），新增 daqTestShutdown；RoutingDAQ 直接继承族模板并以 setOnConsume 审计设备层完成次序；汇总专项删去 settled 计数钩子。
- MSVC 对结构体非类型模板实参（CDL5 规格）与协变 device() 组合报 C2062，DAQ 的 device() 改返回 DeviceBase&。
- 用户定（同日）：删除 tests/spectrum-save（旧二进制谱格式专项，新格式由 TaskCore saving_contract 覆盖）；tests/wind-profile 保留反演、虚拟插值与只读历史检查，删去旧存盘调用，不再依赖 TaskCore，/W4 /WX 零诊断、CTest 1/1。未执行：cdl5 的 pipeline 测试只在 Linux 登记，未在 Windows 运行；sim-surface 原型状态同前；未测 Linux/实物。均未推送。
- 证据：build/verify-daq/、build/virtual-lifecycle/life-*.log、各仓 build-daq / build-params / build-1109。

## 2026-11-09：paramsFor 改为由原始量构造参数（用户定）

- 用户指出 `paramsFor(const GMBMoveParameters &draft)` 构造依赖自身、循环。改为 `paramsFor(target, hold, speeds)`；QML 边界只解析速度表 `speedsFromQml`（取代 fromQml），TaskBase 交停稳与速度快照，协程逐束以原始量调用；模板层 issueGoTo 先 paramsFor 再直发，官邸直发不再重复校验。TaskCore 5e2decd、Mczt 9a2ea8b、Sqaf f9eaf34、SimGimbal 0009ba9、Fixed bd76239、Cycle 02552dd、Snake f3e2e1f、SimCard bb006db（仅固定版本）。
- 验证：主程序增量 Release 与生命周期探针零诊断，生命周期专项 8/8（31.83/55.43 秒）；TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、三个任务各 1/1，均零警告；8 秒冒烟 stderr 与基线一致。simonly 见其 VALIDATION。未推送。

## 2026-11-09：云台瘦身——运动参数取代 Collector 原型（用户定）

- 改动：DeviceCore 3b2716e（start 新增可写新斗重载）、TaskCore fa52571（删除 collectorFor，GMBMoveParameters 入 GMBCollector.h，begin 收参数直接造 Collector，RunOrder 拆 request/result）、McztDevice 9b4a417 / SqafDevice 1bbc7be / SimGimbalDevice ca8d096（paramsFor）、SimCardDevice 38660e2、FixedTask ef4a33e / CycleTask 7f96bf0 / SnakeTask ce39ac2（协程按束保存参数）。
- 各库独立构建（相邻源码覆盖）均零警告：DeviceCore 1/1、TaskCore 4/4、Mczt 1/1、Sqaf 2/2、SimGimbal 3/3、SimCard 2/2、三个任务各 1/1。
- 主程序 tests/device-lifecycle 零诊断、CTest 8/8（生命周期 32.40 秒、任务序列 55.59 秒）。测试随新语义调整：删除云台型号错配用例（结构上不可能），改为静态断言 begin 只收参数；空原型拒收改为越界参数拒收；启动快照改在 paramsFor 预验时逐束记录；单设备账本请求保留到等待器销毁；析构不再询问 settled。DAQ 原型测试显式使用只读原型重载。
- 主程序增量 Release 零警告；laser_assembly 通过；8 秒离屏冒烟 stderr 与基线一致。未跑 all_qmllint（本轮无 QML 改动）。未测 Linux/实物，均未推送。
- 证据：build/verify-params/、build/virtual-lifecycle/params-*.log、各仓 build-params/。

## 2026-11-09：云台族官邸直接继承 Device（用户定）

- 改动：TaskCore `1ded68f`（GMBDeviceBase 去 QObject，`GMBDevice<HandleT, CollectorT>` 继承 Device 与族基，TaskBase/任务 QML 收 QObject 交叉转换验族）；McztDevice `cf4ff32`、SqafDevice `29efd33`、SimGimbalDevice `76adba5` 删除中间 Core，末端直接继承；SimCardDevice `6231dfc` 适配借用；simonly `e190270` 对齐全部依赖。主程序 Workbench.qml 云台名单改为 `list<QtObject>`。
- 各库独立构建（相邻源码覆盖）均零警告：TaskCore 全选项 CTest 4/4；McztDevice 1/1、SqafDevice 2/2、SimGimbalDevice 3/3（新增 family 即后端且可交叉转换到族基）；SimCardDevice 2/2；simonly 9/9（运行时 35.05 秒）。
- TaskCore 的 task_ui_smoke 原本就失败（只发 clicked，双按钮行的 Action 不执行）；改为触发实际 Action 后通过，已用改动前代码复现原失败。
- 主程序 `tests/device-lifecycle`（build/virtual-lifecycle）零诊断，CTest 8/8，生命周期 31.88 秒、任务序列 55.44 秒。另修两处早已过时的测试文案："Handle stop must run…"→"Handle close must run…"（11-04 改名）、阶段"云台前往"→"转台前往"（11-05 改称）。新增"非云台对象不能当云台登记或启动任务"断言。
- 主程序原 build 增量 Release 零警告；laser_assembly（build/Release）通过：4 设备 1 窗、3 任务、每任务登记 1 GMB 与 1 DAQ 族、后端唯一；`all_qmllint` 0 警告 0 错误 19 Info（与基线一致）；8 秒离屏冒烟 stderr 与基线一致。原启动入口已更新。
- 未执行：`prototypes/sim-surface` 只同步了云台相关源码。其构建目录仍指向迁移前的 Documents 路径，源码中 `findChildren<DeviceBase *>` 等自 11-03 起就编不过，本轮没有修复或运行。未测 Linux/实物，各仓均未推送。
- 证据：build/verify-gmb/、build/virtual-lifecycle/gmb-*.log、各仓 build-gmb/。

## 2026-11-09：推送与远端拉取验证（用户定）

- 用户指示推送。先 fetch 确认五仓均无远端新提交，再按库→主程序顺序推送 master：HandleCore 4b2479b..7c42906、RayshiningDevice d0b3433..c582b7f、cdl5Device 2a18dcb..b485887、TCM232Device 8f15a73..ecd5c96。cdl5Device 的 `codex/board-ps-local` 未推送，远端仍只有 master。
- 全新 `build/r-1109` 无任何 FETCHCONTENT 源码覆盖，18 项依赖从 GitHub HTTPS 检出，逐项与声明提交一致；Boost 1.88.0 由 HandleCore 的固定哈希归档下载。Release 构建零警告，8 秒离屏冒烟 stderr 与基线一致。不发 Release，dist 与旧运行包不动；BridgeCore 与 simonly 的既有未推送提交不在本次范围。
- 证据：build/r-1109/configure.log、build.log、smoke.err.txt。

## 2026-11-09：CDL5 零风速参考硬编码与警告基线清零（用户定）

- cdl5Device `b485887`：零风速参考改为 Configuration.h 的型号常量 80 MHz，所有规格与通道共用；删除 `docs/cdl5-wind.ini`、打包脚本对它的复制及读取代码。首 bin 15 时频带覆盖 80 MHz，现行规格风速均参与换算。qmlcache 生成文件局部豁免 C4702。
- TCM232Device `ecd5c96`：Tcm232Types 开启 `/W4` 并加同样豁免，与其他官邸一致；随之修正 Tcm232Protocol.h 一处 C4018。
- 原 build 此前没有覆盖 TCM232Device（`FETCHCONTENT_SOURCE_DIR_LIDAR_TCM232DEVICE` 为空，`TCM232_SOURCE_DIR` 是旧接线残留），实际构建的是远端 8f15a73；本次补上覆盖。
- 主程序 Release `--clean-first` 整编**零警告**，原 12 条 C4702 基线消除。cdl5Device 新建 build-1109 独立构建零警告、CTest 3/3；TCM232Device 独立构建零警告、serial_delivery 1/1。固定新提交后增量构建零警告，LidarCdl5Device_qmllint 与 Tcm232Types_qmllint 均 0 警告，8 秒离屏冒烟 stderr 与基线一致，原启动入口已更新。
- 证据：build/verify-20261109/（build-clean-1109.log、cdl5-*.log、tcm-*.log、build-incr-1109e.log、*_qmllint.log）。未连接实物、未改板卡、未推送；`dist/` 内既有运行包仍带旧 ini，不改。

## 2026-11-09：接手基线验证、网口暂存与激光关光（用户定）

- 接手基线：原 build 对 17 个相邻仓库源码覆盖，各仓 master 与固定提交一致。Release `--clean-first` 整编成功，12 条 C4702（cdl5Device 三个 Module.qml 的 qmlcache 各 4 条；该仓 CMake 缺少其他仓都有的 qmlcache `/wd4702` 局部豁免）。单头 1/1、主程序 qmllint 0 条、`all_qmllint` 0 警告 0 错误 19 条 Info、8 秒离屏冒烟 stderr 与基线一致。未跑各仓 CTest 及跨官邸专项。
- HandleCore `7c42906`：MAC 未知时按序暂存 32 条，ARP 后从旧到新补发，send 仍返回成功。全模块独立构建零诊断，CTest 6/6；见 HandleCore docs/ci.md。
- RayshiningDevice `c582b7f`：断开前关光由后端直连 AboutToRelease，页面只停表。独立构建零诊断，CTest 9/9，新增已连接后端析构发一帧关光；见该仓 VALIDATION。
- 主程序固定两个本地提交，增量 Release 构建通过（仍为 12 条基线 C4702），`RayshiningDevice_qmllint` 0 警告，8 秒离屏冒烟 stderr 与基线一致。原启动入口已更新。
- AGENTS.md 重构为现状快照与长期规则（约 10 KB），旧全文迁入本页末尾附录，逐行核对 320/320 一致。
- 证据：build/verify-20261109/（build.log、build-incr-1109.log、all_qmllint.log、smoke*.err.txt、headers.txt）。未连接实物、未发出光命令、未推送。

## 2026-11-06：Windows Release 2.3.0（用户定）

- 按 HandleCore → DeviceCore/UICore → ChartCore → TaskCore → 各官邸的顺序发布依赖。TCM232Device 新建公开仓库，采用 MIT，署名 2026 周涛（ZHOU TAO）。CDL5 板端 PS 交付源码及历史保存在本地 `codex/board-ps-local` 分支，公开桌面分支的文件树及历史均无 `support/ps-service`。
- 在全新 `build/r230` 配置 MSVC x64 / Qt 6.11.2。18 项依赖的 GitHub 地址和检出提交逐项匹配声明，无 FetchContent 源码覆盖。主程序和装配探针 Release 编译完成，CDL5 的 Qt 生成代码保留既有 C4702；16 组 qmllint 返回 0，保留 25 条静态属性诊断。
- 温控串口与设备专项 CTest 1/1。装配探针在 Windows Direct3D 11 下确认四设备三任务、唯一后端、任务族登记，以及 6/15/30 m 各自的图签和径向风逐门悬停。验证使用模拟输入，未连接实物。
- 版本资源为 2.3.0。两个 ZIP 通过完整性与 SHA256 核对，温控许可和 18 项依赖清单随附。解压运行包以干净 PATH 运行离屏冒烟，并经 `启动.cmd` 启动 Windows 图形界面。运行库来自包内，Npcap 来自系统安装，正常关闭时程序及启动脚本均退出 0。
- 证据：`build/r230/` 内 configure.log、build.log、remote-pins.json、lint-release.log、tcm232-check-test.log、assembly.stdout.log、extracted-smoke.log、desktop-result.json。ADC0 零风速参考继续留空。


## 2026-11-04：释放锁去除重复幂等判断（用户定）

releaseLock 保留 lockMatches，删除空槽预判，直接调用 dropLock；空槽不摇铃、不发 Released 仍由后者保证。同步声明处注释及“不为幂等函数重复判空”的协作约定。固定本地 DeviceCore db204cd，使用相邻源码覆盖，未推送。

DeviceCore 公开头和增量构建、既有测试 1/1 通过；Windows 主程序 Release 增量构建与八秒离屏冒烟通过，原入口已更新。仍有 CDL5 Qt 头文件 C4702 编译警告，运行仅 FT_New_Face 基线提示，无新增诊断。日志为 DeviceCore build/build-release-lock.log、build-identity/Testing/Temporary/LastTest.log 和主程序 build/build-release-lock.log、smoke-release-lock.{ps1,json,stdout.log,stderr.log}。冒烟只结束自身进程，不代表实物或自然退出验证；其他仓库、板卡和交付包不动。

## 2026-11-04：简化 tryLock 判断（用户定）

- DeviceCore 删除 canEngage 之后冗余的 !lock 判断，统一由 lock_ == lock 覆盖同一令牌及双方为空；缩短注释并纠正 releaseLock 中的交叉引用。验锁顺序、实际加锁通知和释放逻辑不变。
- DeviceCore 公开头及增量构建通过，既有 module_smoke 1/1 通过；未新增测试。主程序固定本地 DeviceCore 81ad5d8，Windows Release 增量构建及八秒离屏冒烟通过，原入口已更新。保留 CDL5 生成代码的 Qt C4702 编译警告；运行仅有既有 FT_New_Face 提示，无新增诊断。
- 证据：DeviceCore build/build-trylock.log、build-identity/Testing/Temporary/LastTest.log；主程序 build/build-trylock.log、smoke-trylock.{ps1,json,stdout.log,stderr.log}。仅终止自己启动的冒烟进程，未做实物通信验证。
- 相邻源码覆盖、固定本地提交，未推送、不发 Release；其他依赖库、simonly、板卡及交付包不动。

## 2026-11-04：设备身份常量与单一占用查询（用户定）

- DeviceBase 构造传入 public const displayName/subtitle，删除虚 getter、Device 重复成员；激光器两种传输同样构造传入。Qt 用 MEMBER CONSTANT，不复制名称。任务自身名称接口保持。
- holder() 统一返回 optional<QString>，删除 isLocked；无值为空闲，有值为空名称也仍然占用。Qt 边界只转为无效 QVariant 或 QString；所有官邸、状态点和速度编辑适配，不新增状态、锁或信号。
- Windows Qt 6.11.2 / MSVC 原 build Release 增量构建及八秒离屏冒烟通过，原入口已更新。仅终止本次探针，不代表真实设备通信；stderr 仅 FT_New_Face 既有提示。编译保留 CDL5 Qt 头文件 C4702，不关闭警告或宣称零警告。
- DeviceCore 新建 build-identity，公开头独立编译及测试 1/1 通过，覆盖身份 const 类型、空闲、空名称占用、错误令牌归还、释放和空令牌。原 build 缓存仍指向迁移前 Documents，未复用；新目录配置成功。UICore 构建及测试 3/3 通过，含空名称不误判的状态点验证。
- 证据：主程序 build/build-device-identity.log、smoke-device-identity.{ps1,json,stdout.log,stderr.log}；DeviceCore build/build-identity.log 与 build-identity/Testing/Temporary/LastTest.log；UICore build-phase-header/Testing/Temporary/LastTest.log。
- simonly Windows Release 增量构建及 CTest 9/9（43.03 秒）通过；新增真实设备 Qt 属性验证：无锁为无效 QVariant、空名称锁仍有值、归还后恢复无值，设备名称与成员一致。证据在 simonly build/{build,test}-device-identity.log。
- 固定本地提交后 CMake 重新配置通过，见 build/configure-device-identity-final.log；编译使用相同相邻源码覆盖。未做远端拉取验证，不推送、不发 Release，不改板卡或交付包。

## 2026-11-04：删除设备日志源自引用（用户定）

- DeviceBase 删除 logSourceObject，Device 删除 logSource()。所有官邸移除设备 logSource 属性；QML 直接监听具体 Core/激光器后端的日志与连接阶段。公共日志组件的 logSource 输入保留。
- GMB 族基仅保留安装标定契约，模板层保存唯一标定、验锁写入并直接发 Handle.logMessage；不再使用字符串 invokeMethod。GMB/DAQ 的既有 device Qt 属性由模板层直接交出 Core，未新增对象、状态缓存或日志转发。同步官邸、simonly 与验证接线。
- Windows Qt 6.11.2 / MSVC 原 build Release 增量构建成功；八秒离屏冒烟存活，无新增运行诊断，仅 FT_New_Face 基线提示。只终止本次创建的冒烟进程，不代表自然退出或真实设备通信验证。CDL5 生成代码编译出现 Qt 头文件 C4702 不可达代码警告，本次不宣称零编译警告，也不关闭警告。
- UICore 构建及 CTest 3/3 通过，含 Basic/Fluent 下直接设备连接/锁事件刷新状态点。固定本地依赖后再次增量构建与八秒冒烟通过；日志见 build/build-direct-device-logs-final.log、build/build-direct-device-logs.log、build/build-direct-logs-uicore.log、build/test-direct-logs-uicore.log、build/smoke-direct-device-logs.{ps1,json,stdout.log,stderr.log}。
- simonly Windows Release 增量构建及 CTest 9/9 通过（43.06 秒），验证直接连接信号后的就绪启动、设备及任务页面。证据在其 build/{build,test}-direct-device-logs.log。
- 依赖仍使用相邻源码覆盖及本地固定提交；未推送、不发 Release、不改板卡或已交付 Docker。

## 2026-11-03：跨仓库平铺 include（用户定）

- 17 个仓库迁移 123 个文件，BridgeCore 同步消费路径，共 18 个仓库提交改动。HandleCore、UICore 已符合目录要求，保留原结构。可选模块仍独立构建；所有运行实现与原版比较，仅包含路径变化，QML 模块名和着色器资源地址保持。
- Windows Qt 6.11.2 / MSVC：Algorithm 1/1、DeviceCore 1/1、TaskCore（含可选模块）4/4、ChartCore 3/3；主程序临时集成的五个实物官邸及装配测试 8/8；simonly 9/9。公开头独立编译、Release 构建通过。
- QML：直接使用当前 CMake 生成的响应文件检查 15 个模块（45 个响应文件入口），全部返回 0；日志 qmllint-direct.log/json。all_qmllint 聚合目标会额外触发 Debug 重编译，因此停止该聚合构建后改用上述响应文件，不把中断的聚合目标记为通过。
- 激光器初次 8/9，定位为旧测试仍读取已经删除的 UI 连接参数；改为检查实际 UDP 发包及固定地址，单项重跑 1/1 通过，其余八项此前通过。没有修改生产收发逻辑。
- ArchHFNL 隔离目录，GCC 16.2.1 / Qt Core 6.8.3：BridgeCore 4/4、CDL5 DMA 2/2、虚拟云台 Handle 2/2、虚拟卡 Handle 1/1，构建和测试通过。未触碰板卡或实物设备。
- 主程序最终固定版本重新配置、Release 构建通过；八秒离屏冒烟存活，最终 stderr 为空（初轮仅既有 FT_New_Face 提示）。原 build/run_LiDAR_DataACQ.cmd 保持。临时集成测试 CMake 入口仅用于本次验证，提交前删除；冒烟仅终止自身探针，不作为自然退出测试。
- 本轮所有验证采用本地源码覆盖，依赖固定到对应本地提交；未推送，不声称完成远端拉取验证。旧 sim-ui、已发布运行包和 Docker 交付保持原样。
- 证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-11-03-flatten-includes/`；包含原 HEAD 备份、迁移清单、各仓构建测试日志。Linux 证据在 `~/.cache/lidar-flatten-includes-20261103`，主程序冒烟在 `build/smoke-flatten-includes.json` 和 `build/smoke-flatten-final.json`。


## 2026-11-03：仿真 Handle 归属迁移（用户定）

SimGimbalHandle、SimGimbalProtocol、GimbalMotion 迁入 SimGimbalDevice；SimCardHandle、SimCardProtocol 迁入 SimCardDevice，原测试主体一并迁移。五个生产头和三个测试主体与迁移前逐文件比对一致，运行、重连、取消及关闭逻辑未改。官邸 handle/ 提供仅 Qt Core 的独立入口，完整官邸与无界面探针共用同一目标。HandleCore 删除仿真选项、目标与 CI 配置，仅保留 Core/Serial/Pcap。

验证：
- Windows MSVC / Qt 6.11.2：HandleCore 剩余全模块与公开头构建通过，CTest 6/6；两官邸独立 Handle 入口分别 2/2、1/1。
- Linux GCC 16.2.1 / Qt Core 6.8.3：Core 1/1、虚拟云台 2/2、虚拟卡 1/1，构建无编译警告；ldd 确认两个仿真探针只依赖 Qt Core，不涉及 QML。Linux 未启用串口/Pcap，未测试 ARM 或实物。
- Windows 两官邸完整 Release 与公开头独立编译通过，页面及随迁测试分别 3/3、2/2。
- 主程序 Release 增量构建通过，无 C++ 编译诊断；两官邸 qmllint 完成，保留 12 条既有 QObject 属性等静态分析提示。8 秒离屏冒烟存活，仅既有 FT_New_Face 字体提示。
- 跨官邸生命周期、三个任务序列、等待器及处理器所有权回归 7/7（89.10 秒）；无界面 Collector/驻留测试 2/2（4.26 秒）。

固定版本：HandleCore e662bb4、SimGimbalDevice 160e76b、SimCardDevice fb6e35b。更新固定提交后重新配置原 build、增量构建并再次通过八秒冒烟。

证据：build/build-sim-move.log、configure-sim-move-final.log、build-sim-move-final.log、smoke-sim-move.json、lifecycle-sim-move-{build,test}.log、collector-sim-move/；库的 build-virtual-all/*-sim-move.log 与官邸 build-handle/；Linux ~/.cache/lidar-sim-handle-move-20261103/。首次生命周期并行自动重配置时 libserialport 检查失败，结束该构建后显式单次配置成功、重建及上述测试通过；未修改依赖或生产逻辑规避。

本次更新固定本地提交，当前构建显式覆盖相邻源码；尚未推送，不代表 GitHub 可拉取新提交。独立 simonly、旧 sim-ui、Docker/Release、板卡与 eMMC 均未改。

## 2026-11-03：清理无调用方的串口选项表（用户定）

- SerialPort.h 删除 availableBaudRates、availableDataBits、availableStopBits、availableParities、optionTexts、toString(BaudRate) 及 QStringList 头，清理旧 UI 档位注释。Bridge 的数据位/停止位/校验转换保持，枚举、端口枚举和连接参数保持。
- 固定本地 HandleCore 1b5d138d69962ce5e6f5ee23a76288b2d0504ef1，继续相邻源码覆盖。Windows 库全模块增量 Release、公开头编译及 CTest 9/9（12.51 秒）通过；主程序增量构建及八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示。
- 证据：库 build-virtual-all/{build,test}-serial-options.log；应用 build/build-serial-options.log、build/smoke-serial-options.{json,stdout.log,stderr.log}。仅终止自身冒烟进程，不代表自然退出验证。原启动入口已更新；未重编 Bridge，未测 Linux、ARM 或实物，仅本地提交，不推送、不发 Release。


## 2026-11-03：删除串口页面线路规格说明（用户定）

- SqafDevice 删除 connectionParameters 中的 description 组装及 QML Label；RayshiningDevice 删除 connectionDescription 函数、Qt 属性和串口页面 Label。连接区只保留端口选择和连接/断开，实际串口构参、UDP 页面及业务行为保持；Bridge 的规格枚举继续使用原转换函数。
- 固定本地 SqafDevice ac84442ceeba02c72e239d907441912a72ed78c7、RayshiningDevice a63cd36a8bd73a5a34b43137e6a6a35038d4edfb，继续相邻源码覆盖。Windows 增量 Release、两串口页面 qmllint 和八秒离屏存活通过，只有既有字体提示；更新固定号后再次增量构建通过。证据 build/build-serial-ui.log、build/build-serial-ui-pin.log、build/smoke-serial-ui.json。
- 当前主程序装配 UDP 激光器；本轮串口页面做编译与静态 QML 检查，未连接实物，未测 Linux。原启动入口已更新，仅本地提交，不推送、不发 Release。


## 2026-11-03：串口发送删除冗余互斥（用户定）

- SerialConn::send 删除 lock_guard、writeGate_ 及 mutex 头，主动发送和排队回复均由所属主线程串行执行；不改收包、重连、关闭和布尔返回语义。HandleCore 当前说明和维护约束同步删除写互斥要求。
- 固定本地 HandleCore 337dc97f67c74da3d55e27a9fd2578194fdfe70a，继续相邻源码覆盖。Windows 库增量全模块 Release、公开头编译及 CTest 9/9（12.51 秒）通过，包含回复主线程发送、串行写和重连关闭检查；主程序增量 Release 和八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示。
- 证据：库 build-virtual-all/{build,test}-serial-no-lock.log；应用 build/build-serial-no-lock.log、build/smoke-serial-no-lock.{json,stdout.log,stderr.log}。冒烟只终止自身探针，不代表自然退出验证。原启动入口对应程序已更新，未测 Linux、ARM 或硬件，未推送、不发 Release。


## 2026-11-03：串口发送删除详细错误输出（用户定）

- SerialConn::send(data) 只返回 bool，完整写入成功，短写和底层错误返回 false。删除 QString 错误输出参数，Handle 失败时只记录一次“串口发送失败”；替代下方上一轮的详细诊断接口。接收、重连、写互斥和关闭行为保持。
- 固定本地 HandleCore 7451a3a8beb67901b88ca38437a864a97d6ad678，继续相邻源码覆盖。Windows 库全模块 Release、公开头编译及 CTest 9/9（12.52 秒）通过；主程序增量构建和八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示。证据：库 build-virtual-all/{build,test}-serial-bool.log，应用 build/build-serial-bool.log、build/smoke-serial-bool.{json,stdout.log,stderr.log}。冒烟只终止自身探针，不代表自然退出验证。
- 原启动入口对应可执行文件已更新；未测 Linux、ARM 或硬件，未推送、不发 Release。


## 2026-11-03：串口发送返回布尔结果（用户定）

- SerialConn::write 改为 bool send(data, error)，由连接层判断完整写入、负错误码和短写；失败原因经 QString 输出参数交 Handle 推送一次日志。connSend 不再判断字节数，保留空连接检查；loop/breakLoop、收发线程、写互斥和关闭行为不变，不新增错误缓存或回调。
- 固定本地 HandleCore 3d0bf05831a545dcbbb5b4a886242847e10cb17a，继续相邻源码覆盖。Windows 库全模块 Release、公开头编译与 CTest 9/9（12.50 秒）通过，覆盖完整写入、短写、零字节超时、负错误码及单次日志；主程序增量构建和八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示。证据：库 build-virtual-all/{build,test}-serial-send.log，应用 build/build-serial-send.log、build/smoke-serial-send.{json,stdout.log,stderr.log}。探针只终止自身进程，不代表自然退出验证。
- 原启动入口对应可执行文件已更新；未测 Linux、ARM 或硬件，未推送、不发 Release。


## 2026-11-03：串口别名及循环命名整理（用户定）

- SerialHandle 删除 Base 同义别名和继承构造声明，SerialConn::receive 改为 loop，connLoop 调用同步更新；不改变成帧、收发、重连及关闭行为。固定本地 HandleCore 9f571ab421a7d41f317ecfbcae85cdc79b8d07c8，继续相邻源码覆盖。
- Windows/MSVC/Qt 6.11.2 库全模块 Release、公开头编译及 CTest 9/9（12.52 秒）通过；主程序增量构建与八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示。证据：库 build-virtual-all/{build,test}-serial-loop.log，应用 build/build-serial-loop.log、build/smoke-serial-loop.{json,stdout.log,stderr.log}。探针只终止自身进程，不代表自然退出验证。
- 原启动入口对应可执行文件已更新；未测 Linux、ARM 或硬件，未推送、不发 Release。


## 2026-11-03：资源枚举合入 Handle 基类头（用户定）

- HandleCore 把 ResourcePhase 及 Q_NAMESPACE/Q_ENUM_NS/元类型登记移到 HandleBase.h 的模板外，删除独立头及 CMake/单头验证旧引用。静态 Core 目标仍唯一生成元对象，枚举名称、四个值和阶段行为不变；UICore 登记头改为包含 HandleBase.h，QML 状态接线不变。
- 固定本地 HandleCore 753f884cd2644ac423e1feb4004bdcb14b233ad9 与 UICore 17ec443437bf4f3b4f5ac4df8bde2ec6707e7e66；两者通过相邻源码覆盖接入，未推送。HandleCore Windows 全模块 Release、公开头编译及 CTest 9/9 通过；UICore Windows Release 和 CTest 3/3 通过，验证 QML 枚举及状态回读。库证据分别为 build-virtual-all/{build,test}-phase-header.log 与 build-phase-header/{configure,build,test}.log。
- 主程序最终配置及增量 Release 构建通过，无 C++ 编译诊断；八秒离屏存活通过，stderr 仅既有 FT_New_Face 提示。证据 build/configure-phase-header-final.log、build/build-phase-header-final.log、build/smoke-phase-header.{json,stdout.log,stderr.log}。首轮构建期间修改固定号触发并行重新配置，已停止该次构建并按先配置、后构建顺序重跑；最终结果来自重跑。冒烟只终止自身探针，不代表自然退出测试。
- 原 build/Release 可执行文件已更新，启动入口不变。未测 Linux、ARM 或硬件，不发 Release。


## 2026-11-03：下发数据保留隐式共享（用户定）

- 删除 Pcap pending.detach()，主线程下发交入可按 QByteArray 值语义保活的数据；worker 借用字节在异步投递前取得所有权，Reject 的 r.detach() 保留。替代前一轮 pending 接受临时借用视图的契约，不改重连、关闭或裁决逻辑。
- 固定本地 HandleCore f8d030f8d99be26ff21142649492b0ee7aa21403，保留相邻源码覆盖。库 Windows 全模块 Release、公开头编译与 CTest 9/9 通过，覆盖 pending 仍共享、源改写不影响补发及 worker 借用回复；主程序增量构建与八秒离屏冒烟通过，stderr 仅既有 FT_New_Face 提示。证据 build/build-pending-share.log、build/smoke-pending-share.{json,stdout.log,stderr.log}。冒烟仅终止自身探针，不代表自然退出测试。
- 原 build/Release 可执行文件已更新，原启动入口不变；未测 Linux、ARM 或实物，未推送、不发 Release。


## 2026-11-03：ARP 学习与补发归所属线程（用户定）

- PcapConn 直接存 deviceMAC/pending，删除 ArpState、原子共享指针和 CAS；创建时初始化 MAC 种子，发布后两字段仅所属线程访问。worker 解析 ARP 回应后捕获原连接/MAC 排队，所属线程更新 MAC 并取空 pending 补发。未知 MAC 仅留最新报文，detach 保证借用字节有效。
- 保留单句柄、所属线程发送、原连接排队保活、停止/重连不撤销旧队列及析构取消队列；不改 HandleBase、重连与关闭链。
- 固定本地 HandleCore 60b73ad6451f1120ed5f461aec9fb7adb71921f4，继续相邻源码覆盖。Windows/MSVC/Qt 6.11.2 全模块 Release、公开头编译、CTest 9/9 通过；新增验证覆盖排队学习期间替换 pending、借用缓冲复用、重复回应、停止/重连与析构。主程序增量构建及八秒离屏存活通过，无 C++ 编译诊断，stderr 仅既有 FT_New_Face 提示；探针只终止自己的进程，不代表自然退出验证。
- 原启动入口不变。证据：HandleCore/build-virtual-all/{build,test}-arp-owner.log；本仓 build/build-arp-owner.log、smoke-arp-owner.ps1/json 与 stdout/stderr。未测 Linux、ARM 或实物；仅本地提交，未推送、不发 Release。

## 2026-11-03：Pcap 启动入口收敛（用户定）

- 删除 PcapHandle::start，统一由基类既有 isRunning 拒绝分支报告失败；删除要求更换参数先手动断开的错误提示，自动重启、重连和关闭流程保持。
- 主程序固定本地 HandleCore 0e65ee221ca1e2f5ada310c32e8ae199e20e7eed，继续相邻源码覆盖。Windows/MSVC/Qt 6.11.2：HandleCore 全模块 Release、公开头编译和 CTest 9/9 通过；主程序增量构建通过，无 C++ 编译诊断。
- 原可执行文件八秒离屏存活，stderr 仅既有 FT_New_Face 提示，无新增诊断；探针只终止自己创建的进程，不代表自然退出验证。原启动入口不变。
- 证据：HandleCore/build-virtual-all/{build,test}-start-entry.log；本仓 build/build-start-entry.log、smoke-start-entry.ps1/json 与 stdout/stderr。本轮未测 Linux、ARM 或实物；仅本地提交，未推送、不发 Release。

## 2026-11-03：排队回复直接使用捕获连接（用户定）

- 删除 HandleBase Reject 队列中的连接身份判断，保留 detach 和 conn/r 按值捕获，所属线程直接 connSend。停止或重连后仍尝试通过保活的原连接发送，不改发新连接；Handle 销毁移除排队调用。替代下方上一轮的旧回复丢弃策略，重连、关闭和裁决其余逻辑保持。
- HandleCore 固定本地 018c939a1afb078b763742523f893c88dd81cfce，主程序继续相邻源码覆盖。Windows/MSVC/Qt 6.11.2 全模块 Release、公开头编译、CTest 9/9 通过；主程序原 build 增量构建通过，两仓均无 C++ 编译诊断。
- 原可执行文件八秒离屏存活，stderr 仅既有 FT_New_Face 提示，新增诊断为零。探针只终止自己创建的进程，不作为自然退出验证；原启动脚本不变。
- 证据：HandleCore/build-virtual-all/{build,test}-captured-reply.log；本仓 build/build-captured-reply.log、smoke-captured-reply.ps1/json 与 stdout/stderr。本轮未重跑 Linux、ARM 或实物通信；仅本地提交，未推送，不发 Release。

## 2026-11-03：HandleBase 回复统一排队（用户定）

- Reject 在基类捕获 conn/r，取得裁决字节所有权后排队到 Handle 所属线程直接调用 connSend，不重复 onTX。Pcap 删除自身二次投递；串口回复也回到所属线程，DMA 仍由命令槽交 worker 执行硬件操作。
- 执行时以既有 conn_ 核对原连接身份，停止/重连后的旧回复丢弃；Handle 销毁移除上下文绑定队列项。队列强持原连接，最终资源释放可能延后到队列项执行/销毁；不新增状态或回复排空，不改重连、促断和 wait 流程。
- Windows/MSVC/Qt 6.11.2：HandleCore 全模块 Release、公开头编译及 CTest 9/9 通过，无 C++ 编译警告；核心/串口/Pcap 验证所属线程发送、借用缓冲复用后字节正确、无二次封装、旧回复丢弃及连接最终释放。
- 主程序固定 c0f136e31c075b7adf861a7a16c2cd0febe488ca，继续相邻源码覆盖；原 build 重新配置及 Release 增量构建通过，C++ 诊断为零。原可执行文件八秒离屏存活，无新增 stderr，仅既有 FT_New_Face 提示；探针只终止自身创建进程，不作为自然退出验证。原启动脚本不变。
- 证据：HandleCore/build-virtual-all/{build,test}-queued-reply.log；本仓 build/build-queued-reply.log、smoke-queued-reply.ps1/json 及 stdout/stderr。本轮未重跑 Linux、ARM、qmllint 或实物通信；依赖和应用仅本地提交，未推送、不发 Release、不动板卡或既有交付包。

## 2026-11-03：HandleBase 重复声明与头文件清理（用户定）

- HandleCore 删除 Q_DISABLE_COPY(Handle)、显式默认构造及未使用的 concepts、utility 包含；默认构造由编译器生成，不可复制/移动沿用 QThread/QObject 基类约束。智能指针参数和全部重连、关闭、收发裁决函数保持。
- Windows/MSVC/Qt 6.11.2：HandleCore 既有全模块 Release 增量构建及公开头编译通过，无 C++ 编译警告，CTest 9/9 通过。主程序固定 1e41150a4d2a45c83ecdef9044ceb744f8f7ae8e，继续相邻源码覆盖，原 build 重新配置和 Release 增量构建通过，C++ 诊断为零。
- 原主程序八秒离屏存活，stderr 仅既有 FT_New_Face 提示，新增诊断为零。探针只终止自己创建的进程，不将强制终止退出码当作自然退出验证。原 build/Release/LiDAR_DataACQ.exe 已更新，run_LiDAR_DataACQ.cmd 不变。
- 证据：HandleCore/build-virtual-all/{build,test}-base-cleanup.log；本仓 build/build-handle-base-cleanup.log、smoke-handle-base-cleanup.ps1/json 及 stdout/stderr。按小改范围未重跑 Linux、qmllint、完整设备专项或实物通信。
- 依赖和应用仅本地提交；未推送、未验证远端拉取，不发 Release，不动其他交付和板卡。

## 2026-11-03：删除 Sink 和 DataCallback（用户定）

- HandleCore 与串口/DMA/仿真使用方直接声明 std::function，删除两项别名；更新协议成帧器、测试和固定依赖，没有新增替代别名，回调持有、字节所有权和运行逻辑不变。
- Windows Qt 6.11.2：HandleCore 全模块 Release/公开头、CTest 9/9；激光器 Release/公开头、CTest 9/9；Pelco-D 16411 项检查通过。原主程序和装配探针增量构建通过，无新增 C++ 警告；固定提交更新后 CMake 重新配置通过；八秒离屏冒烟通过，保留既有字体目录与 Null RHI 提示。此轮仅类型声明整理，未重跑完整生命周期专项或 qmllint。
- Linux Qt Core 6.8.3：HandleCore 9/9、DeviceCore 1/1、TaskCore 2/2、CDL5 3/3、BridgeCore 4/4 通过，无编译警告。未运行 ARM 或连接硬件。
- 证据：build/build-callback-alias.log、build/callback-alias-assembly.log、build/virtual-protocol/build-callback-alias.log；各库对应构建目录的 build-callback-alias.log 和 CTest LastTest.log；ArchHFNL 的 virtual-upload-20261103/build-各库/callback-alias-{build,test}.log。
- 更新原 build/Release/LiDAR_DataACQ.exe，原 run_LiDAR_DataACQ.cmd 不变。依赖和应用仅本地提交，继续用源码覆盖验证；未推送或验证远端拉取，不发 Release，不动 simonly、旧交付包和板卡。

## 2026-11-03：裁决值继承 QByteArray，删除参数 concept 与同义别名

- RXRuling/TXRuling 的字节直接由 QByteArray 基类持有；act 改为匿名枚举成员，聚合初始化按字节、动作、时刻排列。Handle 上传/发送直接传裁决自身，不增加拷贝。删除 HandleParameters、ParamType/ConnType、四项旧参数 concept 专属负向测试；实际串口/DMA/仿真连接类型和通用入口全部适配。
- Windows / Qt 6.11.2：HandleCore 全模块 Release、独立头 /W4 /WX 与 CTest **9/9**；主程序 Release 无 C++ 警告；设备/任务/协程专项 **7/7（89.06 秒）**；四设备三任务的八秒离屏装配通过。仅保留既有 Null RHI 与字体目录提示，没有新 QML 报错。本轮无 QML 改动，未重复 qmllint。
- Linux / GCC / Qt Core 6.8.3：HandleCore **9/9**、DeviceCore **1/1**、TaskCore **2/2**、CDL5 DMA/UDP **3/3**、BridgeCore **4/4**。双向转发、SIGINT/SIGTERM 和关闭测试保持；未连接实物或部署板卡。
- 证据：本仓 build/ruling-final-build.log、ruling-assembly.log、ruling-lifecycle-{build,test}.log、ruling-final-linux.log；HandleCore/build-virtual-all/ruling-final-{build,test}.log；Linux virtual-upload-20261103/ruling-final-*-{build,test}.log。
- 原 build/run_LiDAR_DataACQ.cmd 保持，目标程序已更新。固定版本与本地源码覆盖延续上一轮，依赖和应用仅本地提交；未推送、未验证远端拉取、不发 Release，不动 simonly、交付包及 ARM。

## 2026-11-03 Handle 上传虚函数与 Device 继承接入

用户定：Device 同时继承具体 Handle 与 DeviceBase，直接实现上传。Handle 不再保存上传回调，DeviceBase 移除 QObject；具体 Core 末端提供 Qt 属性和 lockChanged 信号，保留官邸对 Core 的唯一所有权。最终析构先关停收包，运行取消仍由完成/锁链完成；QObject 销毁通知只移除登记，不再使用 retiring。

本地验证（不连接实物）：

| 环境/范围 | 结果 |
|---|---|
| Windows / MSVC / Qt 6.11.2，HandleCore 全可选模块及公开头 | Release /W4 /WX，CTest 13/13 |
| Windows 主程序四设备三任务 | Release 编译无 C++ 警告，15 组 qmllint 通过 |
| Windows 设备生命周期、三个任务、等待器、DAQ 所有权 | 7/7，89.27 秒 |
| Windows 激光器协议、串口/UDP、解析、命令、QML、公开头 | 9/9，19.96 秒 |
| Windows Pelco-D 生产 Handle 与串口替身 | 16411 断言，通过半帧/粘包/重同步/重连 |
| Linux GCC / Qt Core 6.8.3 | HandleCore 13/13、DeviceCore 1/1、TaskCore 2/2、CDL5 DMA/UDP 3/3、BridgeCore 4/4 |

主程序八秒离屏装配通过，检测四设备、三个任务、九图平铺和非均匀数据；Null RHI 下的 No QRhi、Qt 字体目录提示与既有离屏基线一致。未将离屏验证当作真实通信或 GPU 视觉验收。原 `build/run_LiDAR_DataACQ.cmd` 与 `build/Release/LiDAR_DataACQ.exe` 保持唯一入口。

证据：主程序 `build/virtual-{final-build,assembly,lifecycle-build,lifecycle-test,linux-final}.log`；最终集成构建 `build/virtual-integrated-final.log`；HandleCore `build-virtual-all`；RayshiningDevice `build-virtual-upload/final-{build,test}.log`；Linux 主机 `~/virtual-upload-20261103/`。DeviceCore 独立验证明确覆盖正确的 `FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLECORE`；TaskCore 和应用使用既有 `LIDAR_HANDLE_CORE` 声明。

库和应用仅本地提交，新固定版本见 modules/README。原 build 对本轮 11 个升级库启用相邻源码覆盖；远端尚无这些提交，不声称远端拉取已验证。后续推送时按 HandleCore → DeviceCore → TaskCore → 官邸/BridgeCore → 主程序顺序，再移除覆盖复验。未推送、未发 Release、未更新 ARM 服务、驱动或 FPGA；simonly、旧 sim-ui 和交付包不变。


## 2026-11-03：Windows 2.2.0 笔记本测试 Release

- 版本升为2.2.0，业务代码与17项固定依赖沿用已验收 master。独立 build/r220 从 GitHub HTTPS 获取全部自有模块，逐项核对 origin、HEAD、干净工作区，与第三方源码包的 module-commits.json 一致；无 FETCHCONTENT_SOURCE_DIR 覆盖。Qt6.11.2、VS18/MSVC、Windows x64 Release 构建主程序及 laser_assembly 成功，无 C++ 编译警告。最初尝试原 build 因正在运行的 exe 被锁而出现 LNK1104，改用独立目录后成功，未中断用户程序。
- 按 CMake 生成的响应文件运行15组 qmllint，全部退出0，无 Warning/Error，保留既有 unused-import Info。D3D11 的 laser_assembly 使用生产 Workbench，四设备三任务、两DAQ登记、唯一后端、九个同级图窗、三路非均匀数据与历史验证通过；8秒自然退出0，stderr为空，截图 assembly.png。未连接实物设备。
- make_dist 收集1854个文件、82.4 MiB，Qt/VC/OpenMP/libserialport随包，Npcap不捆绑。运行包压缩后31925045字节；解压后1854个文件逐项SHA256一致，两个zip的CRC验证通过；第三方源码包内部清单与17模块版本再次核对通过。未覆盖历史运行包或源码包。
- 原始便携目录及zip解压目录分别运行清洁PATH离屏8秒检查，均DIST OK，无额外stderr；该检查由探针结束自身进程，不代表自然退出。另由解压包的“启动.cmd”启动Windows/D3D11，8秒后存活，31个Qt/VC/串口运行模块均来自包内，wpcap来自系统Npcap；向该测试PID投递WM_CLOSE，应用与启动脚本均正常退出0。最初验证脚本经Windows PowerShell5读取无BOM临时脚本，中文启动路径识别失败；改由UTF-8的PowerShell7执行原测试后通过，交付脚本与产物未改。
- 更新部署README：10 kHz/Profile7/240×240、九图平铺、实际帧头换算、风速参考配置、门宽归一化待办与单通道460800字节原谱。程序仍不自动连接；笔记本须自行安装Npcap，用户负责现场通信测试。本轮没有板卡、eMMC、Linux、simonly或旧Docker交付操作。
- 证据位于 build/r220：configure.log、build.log、remote-pins.json、lint-release.log/lint-results.json、assembly.*、package.log、package-smoke.log、extracted-smoke.log、archive-verification.log、zip-verification.json、desktop-result.json、desktop-modules.json及各启动日志。发布附件为 dist/LiDAR_DataACQ-2.2.0-win64.zip、LiDAR_DataACQ-2.2.0-third-party-sources.zip、LiDAR_DataACQ-2.2.0-SHA256SUMS.txt；按用户要求提交master、标记v2.2.0并发布GitHub Release。

## 2026-11-03：发布四采集卡图窗整理

- 已推送 GitHub master：cdl5Device `71b0ec552c7f62f5adaaa60c43e9ba697924a90e`、HfnlDevice `c6f64dd17cbef9222aead17551fa07cbf6337526`、LidarQDevice `89fdb14007c9c9a01f48350045275114dd676169`、SimCardDevice `c7ab92b73ac7ef67758a89adb26fa5dc30bb7576`。远端分支核对一致，四库工作区干净；CDL5 同时包含此前已提交的 10kHz 板卡验证说明，未新增硬件操作。
- 主程序 ResidenceDependencies.cmake 保持 GitHub HTTPS 地址并改为上述完整 SHA；原 build 清空四库源码覆盖，核对全部 FETCHCONTENT_SOURCE_DIR 均为空。实际 build/_deps 检出的 HEAD、origin 与声明一致且无修改，记录于 build/remote-pins-flat-charts.json。
- 原 Qt6.11.2/MSVC Release 的 LiDAR_DataACQ、laser_assembly 重建通过，未发现 C++ 编译警告。重新用 CMake 生成参数检查上述四库 qmllint，4/4 退出0；仅保留虚拟卡旧 unused-import Info。配置仍有既有可选 QtTaskTree/private API/Vulkan 提示。
- 远端版 laser_assembly 使用生产 Workbench，Direct3D11 运行8秒自然退出0、stderr为空，四设备三任务、两 DAQ 登记、唯一后端、九个同级图窗和三 ADC 数据/历史验证通过。截图 build/publish-flat-charts.png 确认九标签、缩短副标题和完整侧栏。未连接硬件；本轮没有声称 Linux 或 GitHub Actions 已通过。
- 证据：build/configure-publish-flat-charts.log、build/build-publish-flat-charts.log、build/lint-publish-flat-charts.json 及四个 lint-publish-flat-*.log、build/assembly-publish-flat-charts.stdout.log / stderr.log。更新原 build/Release/LiDAR_DataACQ.exe，原 build/run_LiDAR_DataACQ.cmd 不变。
- 按用户要求完成本地验证后推送主程序 master；不创建标签或 Release，不改 simonly 应用固定版本、旧 sim-ui、交付包、板端和 eMMC。

## 2026-11-03：采集卡图名统一、CDL5 九图平铺

- CDL5 三规格取消内层通道 TabPane，主区直接接入九个常驻 Page，依次 ADC0/1/2 的功率谱、径向风、风廓线。国实的 HOM/CDL 也用“通道·图名”；国耀两规格与虚拟卡使用三种无通道图名，虚拟卡的额外风场真值页保留。径向风页仍有风速/CNR，两类风廓线数据接口与所有采集链路不变。
- CDL5 副标题改为网口·UDP·对应频率；当前装配显示10kHz。顶部标签继续按最大自然宽度等宽，无需更改 UICore。截图确认完整标签及侧栏均在本机单屏宽度内，九图只有一排标签。
- 原 build 通过 FETCHCONTENT_SOURCE_DIR_LIDAR_CDL5DEVICE/HFNLDEVICE/LIDARQDEVICE/SIMCARDDEVICE 使用相邻本地源码，正式远端 SHA 不变。Qt6.11.2/MSVC Release 主程序和 laser_assembly 增量构建通过，无 C++ 编译警告；按 CMake 生成的响应文件检查四个模块的 qmllint，均退出0，只保留虚拟卡既有 unused-import Info。配置中的可选 QtTaskTree/private API/Vulkan 提示未变。
- laser_assembly 使用生产 Workbench 与 Direct3D11，验证四设备三任务、两 DAQ 登记、唯一后端、九页面及三通道非均匀数据接线/历史；合成谱运行8秒自然退出0，stderr为空。截图 build/flat-charts.png 已目视检查。未连接实卡；未运行 Linux 或另行重复独立模块全套测试。
- 证据：build/configure-flat-charts.log、build/build-flat-charts.log、build/lint-flat-charts.log、build/assembly-flat-charts.stdout.log / stderr.log。原 build/Release/LiDAR_DataACQ.exe 已更新，build/run_LiDAR_DataACQ.cmd 路径不变。仅本地提交，未推送/发 Release，未修改板端、eMMC、simonly应用固定版本及现有交付包。

## 2026-11-03：板卡 10 kHz 逻辑重启验证

已按用户要求双份备份旧 BOOT.BIN，仅更新其中 PL 分区及名称，保留其余启动组件。板卡重启后寄存器 Geometry=0x7600f0f0、Period=25000，确认 Profile7/10 kHz/三路240×240；DMA 驱动、采集桥接、激光器桥接自动恢复。Windows 经原物理网卡下发一次1秒采集，真实返回1843232字节完整帧，三ADC各57600点，小端FP32解码全部有限、非负；采后硬件空闲。现有Cdl5TenKModule与活动逻辑已匹配，无需再次改应用依赖或构建。

内核、boot.scr/image.ub/root-home、驱动和程序哈希未变，没有操作eMMC或发送激光器命令。本轮是实际传输/帧验证，未重复运行UI绘图、风速标定或多秒稳定性测试。SD备份为 `/media/sd-mmcblk1p1/codex_fpga10k_backup_20261103_161849`；本机证据与旧镜像在相邻 `cdl5Device/out/fpga-10k-20261103`。详细哈希、Bootgen分区核验、回退步骤及SD未正常卸载提示见该库VALIDATION。此轮只同步文档，不推送、不发Release。

## 2026-11-03：CDL5 三规格官邸与 10kHz 装配

- cdl5Device 已发布 00bee6b26bdd9aa5531dc8271e67e194d0e6c3cc，主程序使用 HTTPS 固定依赖，无该库源码覆盖，重新配置后核对实际依赖HEAD一致。应用仅换为Cdl5TenKModule，不增加页面或任务层。公开类型检查及Collector三规格验证已在官邸库完成，证据见其VALIDATION。
- Qt6.11.2/MSVC Release，主程序和laser_assembly构建成功，最终日志无C++警告；按CMake生成的qmllint响应文件检查主程序及Cdl5三页面，两者通过。首轮构建曾在更新依赖配置前启动，装配引用新类型而旧头仍在，失败不计通过；重新配置取得远端新提交后完整构建通过。
- laser_assembly使用D3D11运行8秒自然退出0，无stderr；核对4设备3任务、两张DAQ登记、唯一类型后端、三路非均匀图与Collector类型，合成谱显示240×240，截图build/cdl5-profiles.png。注入数据仅在验证程序，未连接实物设备。
- 生产exe启动8秒后仍存活且stderr为空；其隐藏窗口不响应Process.CloseMainWindow，改向同一测试PID的窗口投递标准WM_CLOSE后已退出，无强杀。此探针未取得退出码，不将其表述为退出码0；自然退出0由上述装配程序单独验证。原启动脚本仍指向当前新构建，不新增入口。
- 证据：build/configure-cdl5-profiles-final.log、build/build-cdl5-profiles-final.log、build/lint-cdl5-profiles.log、build/assembly-cdl5-profiles.*、build/app-cdl5-profiles*。未修改旧发布包、simonly、sim-ui或Docker。板卡活动逻辑仍是5kHz，10kHz真实采集需用户刷入后验证。

## 2026-11-02：Windows 2.1.0 与 CDL5 非均匀风图

- build/r210 独立发布配置，从 GitHub 按完整 SHA 获取 17 个自有模块，无源码覆盖，逐项核对 HEAD/origin，记录见 remote-pins.json。Algorithm 7351b50、cdl5Device c82b7cd。
- Algorithm 的均匀与非均匀入口共用四束求解。Windows 严格公开头编译和 CTest 1/1。CDL5 Release、qmllint、CTest 3/3 完成，已知峰位测试覆盖真实首 bin、参考频率和 CNR。两份既有实机帧离线回放，各有三路 450 门；Profile 8、首 bin 15、斜距 0..26850 m。现场零风速频率与径向符号需按台架确认；未现场连接硬件。
- 主程序 Release、laser_assembly 通过。按 CMake 生成的全部 15 组 Release qmllint 参数分别检查，15/15 零警告（lint-release.log）；聚合目标会额外反复构建 Debug 插件，改用相同 qmllint 工具与参数完成发布检查。装配测试验证生产页面常驻三组实际非均匀图，每列风廓线只由目标 ADC 图窗保留。Null RHI 冒烟 8 秒自然退出 0，保留已知字体、无 QRhi 提示。
- 由 dist 压缩包解压后测试，清洁 PATH 离屏 8 秒 DIST OK；Windows 平台 D3D11 8 秒启动、进程模块路径核查和包内“启动.cmd”启动通过。Qt/VC/串口随包，Npcap 由系统提供。冒烟只结束测试创建的进程。归档完整性检查通过，第三方源码及 SHA256SUMS 同版提供。构建日志、启动与 DLL 清单见 build/r210。


## 2026-11-02：连接与锁的资源阶段通知（用户定）

- HandleCore 定义 `ResourcePhase`（AboutToAcquire / Acquired / AboutToRelease / Released）；核心唯一编译枚举元对象，仍仅依赖 Qt Core。连接使用一个枚举信号；显式 stop 在所属线程促断前同步发 AboutToRelease。Device 在此撤单/释锁，激光器在此尝试关光并停表，不等待关光回报；后续 Released/Acquired 只供回读现状。自动重连不发 AboutToRelease，继续保留原任务与重试策略。
- DeviceBase 的 lockChanged 只在锁槽实际改变后发 Acquired/Released；删除 statusChanged、finished 中转和页面 isOpen/isLocked/holder 转交属性。只读状态不另设缓存或异型 NOTIFY；CollectionTab 在完成阶段读取现有 DeviceBase。UICore 仅登记 HandleCore 原枚举的 QML 名称，不引入 DeviceCore、Serial/Pcap 或具体业务。
- 三个独立协程退出时排队调用现有运行信息刷新，不再监听设备状态推断结束；仍保留取消、锁与消费链。simonly 取消由布尔绑定形成的 ready，Acquired 后回读实际连接；初始化不再在 open 返回“请求接受”后提前尝试启动，避免早于连接后的速度同步。没有新增阶段状态、锁或转发层。
- Windows Qt 6.11.2 / MSVC：HandleCore 全模块 Release/公开头与 CTest 13/13 通过；补充 ResourcePhase/HandleBase 独立头后 core 1/1 再通过。UICore CTest 3/3（Basic/FluentWinUI3 均包含阶段回读、忽略 before 事件及迟到 Released 场景）；激光器 9/9；主程序生命周期 7/7，新增三种任务强制断开后的独立收尾通知后 device_lifecycle 1/1 再通过。simonly 三任务桌面/无窗口启动、采样、落盘、取消及页面 6/6 通过。初轮 simonly 因提前启动出现失败，修正后全套通过，保留前后日志，不将初轮计为通过。
- 主程序最终 Release 与 laser_assembly 构建通过，未见 C++ 编译警告；CMake all_qmllint 通过，无新增 QML 诊断，保留旧 unused-import Info 以及可选 Qt6TaskTree/private API/Vulkan 配置提示。旧 sim-surface 原型的信号接口适配已编译通过，本轮没有运行其整套图形/硬件页面验证，不据此声称原型全套通过。
- 最终 laser_assembly 验证四设备、三任务、两 DAQ 族登记、唯一后端、三 ADC 和非均匀图接口，8 秒自然退出 0；生产 exe 8 秒持续运行，探针仅结束自己创建的进程（退出码 1 不代表自然关闭）。生产 stderr 仅已有 FT_New_Face 提示；装配在 null RHI 下另提示无 QRhi，只验证对象/接口和事件循环，不作为曲线渲染验证。证据 `build/resource-assembly.{stdout,stderr}.log`、`resource-smoke.json` 与 `resource-smoke.{stdout,stderr}.log`。
- Linux ArchHFNL / GCC 16.2.1 / Qt Core 6.8.3：HandleCore 核心与两个仿真模块 9/9、DeviceCore 1/1、TaskCore（保存/任务支持）3/3、CDL5 DMA 连接/采集替身 2/2 通过。源码及日志在 `~/resource-phase-20261102`；本轮未重跑 Linux 图形界面、Linux Serial/Pcap 或 ARM 实物通信，未操作板卡与服务。
- 本轮各库和应用只做本地提交；CMake 仍为 HTTPS 完整 SHA，但新提交尚未推送，当前构建显式使用相邻仓库的 FETCHCONTENT_SOURCE_DIR 覆盖。具体版本见 modules/README；后续发布须先按依赖顺序推送，再清空覆盖验证远端拉取。原 Windows 启动入口不变，未发 Release，未更新旧 sim-ui 或 Docker 交付包；simonly 只作源码兼容调整。
- 证据：应用 `build/resource-{configure,build,lifecycle-configure,lifecycle-build,lifecycle-test,lifecycle-final,qmllint-final,prototype-build,release-final}.log`；HandleCore、UICore、RayshiningDevice 对应 `build/resource-*`；simonly `build/resource-{build-final,test-final}.log`。生命周期涵盖同步收尾与回调退出、旧完成消息/新看门狗、连接中/重连中关闭、锁寿命、已完成帧在失败/取消时保留及三种任务编排。

## 2026-11-01：发布非均匀绘图与保存依赖（用户定）

- Algorithm `224c784117b775177a52d69fe0d61858b39ee867`、ChartCore `91b9b6dd37bf943217725318d98c245e3bb08aa5`、TaskCore `fce557a503db8c9a3db45efee4c0ca87dd8eb332` 已按依赖顺序推送 GitHub master。后两库相比前轮本地集成版本仅补发布验证说明，生产代码未变；均取消 Algorithm 源码覆盖，实际从 GitHub HTTPS 获取指定提交。
- 三库本轮 Windows / MSVC / Qt 6.11.2 Release 和公开头构建通过，无 C++ 编译警告；CTest 分别为 Algorithm 1/1、ChartCore 3/3、TaskCore 3/3。ChartCore QML lint 通过，保留原两处 unused-import Info。证据在各库 `build/publish-{configure,build,test,lint}.log`（Algorithm 仅 build/test，TaskCore 无 lint）。
- 应用 `ModuleDependencies.cmake` 恢复三库 HTTPS 地址并固定上述完整 SHA；原 build 核查全部 FetchContent 源码覆盖为空，三库实际 origin/HEAD 与声明一致、检出工作区干净。其余依赖、设备名单、三个独立协程与现有接收/保存链不变。
- 原 `build/Release/LiDAR_DataACQ.exe` 与 `laser_assembly` Release 构建通过，无 C++ 编译警告；装配探针 8 秒后自然退出 0，检查四设备、三个任务、两 DAQ 族登记、唯一后端、三 ADC 图及非均匀 QML 类型和数据提交。生产程序 8 秒离屏存活，无新增诊断；只结束验证自身启动的进程，不宣称自然退出验证。保留原字体 `FT_New_Face` 提示，装配 Null RHI 的 `No QRhi` 提示仍存在，未将离屏检查当 GPU 画质验证。
- `tests/spectrum-save` 从同一远端固定版本重新配置、严格警告编译及 CTest 1/1 通过，继续覆盖原文件字节、持有期和写入故障处理。本轮未改 QML 源码，应用全量 qmllint 的通过记录见前轮；本轮实际重跑的是 ChartCore lint。
- 证据：`build/configure-publish-nonuniform.log`、`build/build-publish-nonuniform.log`、`build/assembly-publish-nonuniform.stdout.log`/`stderr.log`、`build/smoke-publish-nonuniform.json`、`build/saving-publish-{configure,build,test}.log`。程序 SHA256 为 `F91A161820B59576A213DCC8F4EDB000F0C314ACCCFC8B06E16743DBBA673CCE`，启动仍使用 `build/run_LiDAR_DataACQ.cmd`。
- 在线检查快照：Algorithm 本提交的 [Windows/Linux Actions](https://github.com/Lateef-ZHOU/Algorithm/actions/runs/41316054146) 已通过；[ChartCore](https://github.com/Lateef-ZHOU/ChartCore/actions/runs/41316183222) 和 [TaskCore](https://github.com/Lateef-ZHOU/TaskCore/actions/runs/41316146727) 本提交检查仍在运行，不据本地 Windows 验证宣称其 Linux 已通过。
- 数据通道统一仍仅为待讨论方向；不改接口或文件组织。未主动连接硬件、未操作板端/eMMC、simonly、旧 sim-ui 或交付包。本轮只推送源码 master，不创建标签或新 Release。

## 2026-11-01：Windows 接入非均匀绘图及保存（用户定）

- 原 `build/Release/LiDAR_DataACQ.exe` 与 `build/run_LiDAR_DataACQ.cmd` 更新，未新增运行入口。Algorithm 固定本地 Git `224c784117b775177a52d69fe0d61858b39ee867`、ChartCore 固定 `80394d6fa4cfae9fa574f466d2a42b2d6852665c`、TaskCore 固定 `c71d53b5248ec72c8109fd7df07103df7dd6a2c4`；核对 FetchContent 实际检出与声明一致，三个源码覆盖均为空，其余依赖不变。新提交未推送，不声明可从远端拉取。
- AcqSaver 旧径向风入口只有 ws/CNR，不记录斜距；旧风廓线入口仅接均匀帧。新增非均匀径向风通道和非均匀只读风廓线重载，分别保存 Range 数组与真实 High。提交时检查等长及位置有限递增，不重采样、不截短或补齐，非法整组不触碰文件。均匀文件、共享数据持有和 detached 不排空策略保留。
- TaskCore Windows / MSVC / Qt 6.11.2 Release 与公开头 `/W4 /WX` 通过，CTest 3/3，通过新增 59 项保存检查。主程序 `tests/spectrum-save` 从同一新固定版本构建，严格警告编译及 CTest 1/1 通过：原 binary64/text 字节、共享快照/生命周期、建目录/打开/短写/零写/写入/流刷新/文件刷新故障验证均保持。没有借助设备日志回调或生产保存等待接口。
- 首次应用装配编译暴露 Windows.h 的 near/far 宏与新图表局部变量重名，修复在 ChartCore 原仓库完成并固定新提交；专项先包含 Windows.h 防止遗漏该包含顺序。ChartCore Release 与公开头严格编译、CTest 3/3 再通过，旧图表回归及非均匀专项保持。
- 主程序及 `laser_assembly` 最终 Release 构建通过，无 C++ 编译警告。装配探针正常退出 0，核查四设备、三个任务、两 DAQ 族、三 ADC 图页，并新增在同一 QML 引擎中创建非均匀风速/CNR 与风羽、提交不等间距样本的检查。生产程序 8 秒离屏存活，stderr 只有既有 `FT_New_Face` 提示；结束的仅为探针自己创建的进程，不把它当自然退出验证。装配的 Null RHI 仍有已知 No QRhi 提示，离屏检查不作为 GPU 画质验证。
- 按 CMake 配置执行 `all_qmllint` 通过，保留旧组件 unused-import 的 Info，无新增图表诊断；记录在 `build/lint-nonuniform.log`。该目标首次补建 Debug 插件类型信息，未改生产入口。CMake 仍报告已有可选 Qt6TaskTree/Vulkan 依赖提示，非本轮新增。
- 证据：应用 `build/configure-nonuniform-final.log`、`build/build-nonuniform-final.log`、`build/assembly-nonuniform.stdout.log`/`stderr.log`、`build/smoke-nonuniform.json`、`build/saving-regression-{build,test}.log`；TaskCore `build/saving-{build,test}.log`；ChartCore `build/windows-integration-{build,test}.log`。生产程序 SHA256 为 `E39D4C6414E92B431239215DEB7521E5353BF09BDD3957DE1BB0E0A4A8EF7B24`。
- CDL5 仍只输出三路原谱，物理风速/CNR、风廓线待标定参数及官邸接线；本轮图表/保存接口可用不等于实卡处理链已经完成。未操作硬件、板端、eMMC、simonly 或交付包；未推送或发 Release。Linux 本轮未验证。

## 2026-11-01：独立绘图库的均匀与非均匀位置支持（用户定）

- 修改限于相邻 Algorithm/ChartCore 的数据类型、抽稀、图窗和验证；应用仅同步维护说明，固定依赖、C++/QML 装配及原运行入口不变。CDL5 的谱解析/换算、板端服务、镜像与科学数据未改。
- Algorithm Windows / MSVC / Qt 6.11.2 Release 严格警告构建及公开头检查通过，CTest 1/1 通过，验证均匀类型保留、非均匀整帧共享、环容量内填充和覆盖释放。提交 224c784117b775177a52d69fe0d61858b39ee867；证据 Algorithm/build/nonuniform-build.log 及 Testing/Temporary/LastTest.log。
- ChartCore Windows Release /W4、严格公开头编译通过，无 C++ 编译警告；CTest 3/3，通过旧组件装配、94 项激光趋势检查及 2437 项新增检查。新增项覆盖 600 组选点对照、20 亿隐式均匀点、位置/值入口约束、拒收保留旧帧、整帧历史覆盖、QML 只读份额转交、纵轴和悬停联动、隐藏恢复以及 8 秒运行。
- qmllint 通过，新组件无诊断；旧 SurfaceChart/Wind2DView 的 unused-import 和离屏 FT_New_Face 提示保留。Windows 平台 Direct3D11 合成数据截图检查曲线、实际斜距、风羽历史及图例；第一次 offscreen 截图仅有文字、没有 GPU 图元，未作为通过证据，改用 Windows 平台后确认实际渲染。证据 ChartCore/build/nonuniform-{build,test,lint,render}.log、nonuniform.png。
- 本轮 ArchHFNL 已无 Qt 开发头/包配置，未执行 Linux 构建；没有实卡采集或物理值验证。ChartCore 本地提交 b19fad2，固定本轮 Algorithm 提交，本地构建通过源码覆盖使用该提交；未推送，不声称新提交已能从远端拉取，发布时须先推送 Algorithm。

## 2026-10-31：推送本轮所有修改仓库（用户定）

- 本轮范围为 HandleCore、RayshiningDevice、cdl5Device、BridgeCore、LiDAR_DataACQ 与 LiDAR_DataACQ-simonly。用户确认两个新仓库公开、保留现有许可标记且整体许可后续整理；simonly 包含此前 Web Docker 源码和说明。旧 sim-ui 分支与现有桌面/Web/Docker 交付包不变。DmaProxy 仍为本地独立源码目录，本轮未另建仓库。
- HandleCore 推送到 a4b6868（临时日志已删除），应用继续固定同样无诊断的已发布 3470a1d；激光器推送 a52e447 并恢复 HTTPS。CDL5 新公开仓库固定 8aa7a25，相比本地已验收 4f802cc 仅改 AGENTS/README，无生产代码差异。全部应用依赖均为远端 HTTPS 完整提交，FetchContent 源码覆盖为空；实际 origin/HEAD 与声明一致。
- Windows 原 build 重新配置、Release 装配目标 laser_assembly（/W4 /WX）构建通过，无 C++ 警告；8 秒装配探针正常退出 0，验证四设备/三任务、两 DAQ 族登记、唯一后端与三 ADC 图页。离屏 Null RHI 出现原有字体提示与 No QRhi 提示，该检查不证明硬件渲染；本次不关闭用户主程序，不重写运行中的 exe，不进行真实设备操作。生产代码未改，原入口仍为上一轮已验证程序。
- BridgeCore 在 ArchHFNL 从 GitHub 获取原固定协议提交，严格警告 Release 构建和 CTest 4/4 通过，未更新板卡或镜像。simonly 的实际待提交归档通过 Linux Bash/Python/权限及本机 XML 检查；其既有 Web/离线交付运行验证见对应仓库，未重建 Docker 或交付包。
- 应用证据：build/configure-publish-all.log、build-publish-all-assembly.log、assembly-publish-all.stdout.log/stderr.log。各库发布与测试记录在对应仓库；只推送 master，不打新标签或发布 Release。

## 2026-10-31：现场确认后移除临时包长日志（用户定）

- 用户实际采集并提供主程序截图，CDL5 日志明确显示“捕获 7210 字节，上交 UDP 载荷 7168 字节”，确认运行中的 PcapHandle 确实收到并交付该载荷长度，排除仅 Wireshark 显示优化。此结论不进一步指定网卡/驱动中的合并位置，也不证明所有流量均不丢包。
- 按要求删除 HandleCore 临时长度日志、55200 端口判断及局部诊断代码；PcapHandle 与加日志前已发布 3470a1d 完全一致。应用恢复 HTTPS 固定 3470a1d9f3826f4a666b0e53c29c001f0901fbbd，原 build 的实际 origin/HEAD 一致、源码覆盖为空；CDL5/激光器本地版本及所有现有接收逻辑不变。
- Windows / MSVC / Qt 6.11.2：HandleCore Release/单头构建无诊断，全模块 CTest 13/13 通过；主程序 Release 增量构建通过、无 C++ 警告，8 秒离屏存活，仅既有 FT_New_Face 提示，无新增诊断。只结束探针自己创建的进程，不将其终止退出码描述为自然退出验证。未重跑 Linux 或主动发起硬件采集。
- 证据：HandleCore/build-pcap/build-remove-cdl5-length.log、test-remove-cdl5-length.log；应用 build/configure-remove-cdl5-length.log、build-remove-cdl5-length.log、smoke-remove-cdl5-length.ps1/json 及 stdout/stderr。原 build/Release/LiDAR_DataACQ.exe 原地更新，沿用 run_LiDAR_DataACQ.cmd；不新增启动入口、不推送或发 Release，不改板端服务、网卡配置、eMMC 或交付包。

## 2026-10-31：主程序逐包接收长度日志（用户定，临时）

- 用户要求在下一次实采时直接从主程序日志核实包长。HandleCore 本地 06ad5d973ec3ff7c6a29feb469b2c3ef25cbcda2 在 PcapHandle 的 UDP 载荷交付点，对 hostPort/devicePort 均为 55200 的连接逐包发原 logMessage：捕获记录字节数、实际交付载荷字节数。不按 1024 拆包或推断长度，不新增计数、配置、线程转发或节流；完成现场核查后删除诊断块。
- 应用临时改为相邻 HandleCore Git 完整提交固定引用，原 build 实际 origin、HEAD 与声明一致，源码覆盖为空；其他依赖版本不变。本轮不推送，不发 Release，不操作板卡、桥接服务、网卡设置或激光器。下一次现场采集由用户操作，尚未把现场长度日志写成已观测结果。
- HandleCore Windows Release 与单头构建通过，无编译诊断；既有构建目录当前启用全模块，CTest 13/13 通过。原主程序 Release 增量构建通过，无 C++ 编译警告；配置保留既有可选 Qt/Vulkan 提示。未重跑 Linux。
- 主程序 8 秒离屏存活，无新增诊断，仅既有 FT_New_Face 提示。首次探针遗漏 QT_QPA_FONTDIR，出现字体目录提示；补齐 Windows 字体路径并按原 check_dist 的已知提示规则检查后通过。探针末尾只结束自身创建的进程，退出码不代表自然退出测试。
- 证据：HandleCore/build-pcap/build-cdl5-length.log、test-cdl5-length.log；应用 build/configure-cdl5-length.log、build-cdl5-length.log、smoke-cdl5-length.ps1/json 及对应 stdout/stderr。更新的仍是原 build/Release/LiDAR_DataACQ.exe，沿用原 build/run_LiDAR_DataACQ.cmd，无新增启动入口。

## 2026-10-31：接收合并的原始长度字段与生产解析回放

- 针对“长度字段是否修改、是否只是 Wireshark 显示优化”的疑问，独立读取既有板端 pcap 和 Windows pcapng 的原始记录，不使用 Wireshark 协议解码或重组输出。本轮未进行现场采集或发送设备命令。
- 两端均为 Ethernet II，EtherType 为 0x0800，14 字节链路头、20 字节 IPv4 头、8 字节 UDP 头。板端 1024 字节载荷对应 IPv4 Total Length=1052（0x041c）、UDP Length=1032（0x0408）、捕获长度=1066；Windows 7168 字节载荷对应 7196（0x1c1c）、7176（0x1c08）、7210。Windows 样本的原始 IP/UDP 长度字段已是合并后大小，不保留 1024 的分段信息；同一示例载荷逐字节等于板端七个 1024 字节载荷拼接。
- 对全部目标记录检查 caplen=记录原长=实际字节数=14+IPv4 Total Length，且 IPv4 Total Length=20+UDP Length。板端 39600 个 1024 和 22 个 32；Windows 5641 个 7168、9 个 1024、22 个 32、各 12 个 6144/2048、各 1 个 5120/3072。原始示例头还显示 IPv4 校验和 ec52→d452、UDP 校验和 e2da→0000；未据此指定某个网卡/驱动/NDIS 实现，具体合并子层仍未知。
- 额外通过本机 wpcap.dll 的 pcap_open_offline/pcap_loop 直接回放，回调交付的长度分布与独立文件解析完全相同，说明不是图形界面把多行合为一行。随后增量构建既有生产解析探针，以新的业务 IP 抓包前两帧的 518 条原始以太记录输入 UDPDatagram/Collector，两帧各三 ADC、每路 57600 个 double 与独立 FP32 解码逐点一致，stderr 为空。该项是离线生产路径回放，不冒称本轮给运行中主程序加了现场日志。
- 证据：相邻 cdl5Device/out/packet-boundary-ip100/inspect_headers.py、header-analysis.json/log、production-replay.bin/log、production-replay/。保留原 board.pcap/windows.pcapng。国耀固定包长校验/逐包解析补入待办；生产代码、依赖固定版本、板端、网卡设置和原启动入口均未改，不推送或发 Release。

## 2026-10-31：独立业务 IP 与双端抓包对照（用户定）

- 两路桥接改为板端 192.168.100.100、Windows 192.168.100.200；激光器端口 55100、CDL5 55200 保持。系统地址仍为板端 192.168.1.11、Windows 192.168.1.102，网卡/MAC/MTU/卸载设置未变，也未向系统网卡添加新地址。
- 只替换 root 镜像中的 root/apps/bridge/etc/laser.conf 和 cdl5.conf；其他归档文件内容及权限/所有者等元数据逐项一致。运行配置同步替换，两服务经原 SIGTERM 链停止后启动成功，PID 7833/7856。服务及桥接器二进制不变，image.ub、BOOT.BIN、boot.scr 哈希未变，不动 eMMC，不重启。
- SD 备份：/media/sd-mmcblk1p1/codex_bridge_ip100_backup_20261031_193845；新 root SHA256 为 3df3f788efbfa2df382814220581f80a6d8f399b635b0300dd50399152d449b0。校验通过，原备份保留。离线验证首次把 tar 头校验和当作不变元数据，修正检查后通过；上传校验清单首次含 CRLF，已改为 LF 并重新验证，不影响镜像内容。
- 180 秒被动抓包，由用户操作采集。板端 39600 个 1024 字节载荷、22 个 32 字节尾块；Windows 5641 个 7168、9 个 1024、22 个 32、12 个 6144、12 个 2048、1 个 5120、1 个 3072。22 个完整帧，每帧 1,843,232 字节，双端逐字节及 SHA256 一致；所有 Windows 批次边界都落在板端原报文边界上。典型帧 1800×1024+32 → 257×7168+1024+32。两端抓包报告 dropped=0。
- 结论：避开系统 IP 仍复现接收合并，因此系统 IP 重合不是触发此现象的必要条件；不能据此定位具体网卡/驱动/NDIS 子层，也不能泛化为所有环境都不会丢包。本次捕获了 CDL5 双向通信，未捕获激光器 55100 实物查询，不宣称后者完成新地址实测。
- 证据：cdl5Device/out/packet-boundary-ip100/{board.pcap,windows.pcapng,comparison.json,board.log,windows.log,board-config.txt,windows-addresses.json,windows-rsc.json}；BridgeCore/build-ip100/{deployment.json,deploy.log,root-home-before.tar.gz,root-home.tar.gz}。板端临时抓包器和记录已清除。未修改生产 Handle、分块、协议、Collector 或驱动。

- Windows 验证：cdl5Device Release/CTest 3/3、RayshiningDevice Release/CTest 9/9 通过；主程序原 build 的 Release、laser_assembly、三项 qmllint 目标通过。装配 8 秒正常退出；生产 exe 8 秒离屏存活，探针只结束自身创建进程，两者 stderr 为空。证据 build/configure-ip100.log、build-ip100.log、lint-ip100.log、smoke-ip100.json。
- 主程序固定相邻本地 Git：CDL5 4f802cca4ae72ba467e6d51471e1ccecb4a41b52、激光器 a52e4476eb5bf6ed2abe27e2132e4f44386f7d10，无源码覆盖。未推送、未发 Release，simonly/旧 sim-ui/dist 不动。更新并打开原 build/Release/LiDAR_DataACQ.exe，未新增启动入口。


## 2026-10-31：按真实数据修复 CDL5 无谱（用户定）

- Windows 被动抓包获得两帧真实数据：514 个 7168 字节批次、2 个 1024 字节块和2个32字节尾块，逐帧总长1,843,232字节。帧头和板卡只读寄存器均为 Profile 8、450×128、周期50000；用户确认 Windows 按实际数据接收。没有据此推断烧录历史，未修改板卡配置、服务或镜像。
- Collector 原有1024字节上限会拒收7168字节批次，500×128尺寸检查也与帧头不符。新版本移除接收块长上限，保留32字节对齐、帧头及剩余容量校验，活动类型为450×128；Handle/Bridge/DMA仍按原1024字节块交付与转发。主程序固定本地 cdl5Device da4d850cacc68cf27f5a2bc6fd33b06b04622858，实际检出一致，无源码覆盖；其他固定依赖不变。
- 官邸 Windows Release/单头、CTest 3/3、qmllint 通过，Linux 构建与CTest 6/6通过。真实以太帧按原捕获边界回放生产 UDPDatagram 与 Collector，两帧三ADC各57,600点，与独立FP32→double解码逐点一致。证据在 cdl5Device/out/capture-replay/replay.log 及该仓 VALIDATION.md。
- 主程序 Release 增量构建与 CMake qmllint 通过，无 C++ 编译警告；配置保留 QtTaskTree/private API/Vulkan 既有提示。laser_assembly 8秒自然退出0，四设备/三任务/两DAQ登记/三ADC图窗通过；生产程序8秒离屏存活、stderr为空，与上一轮基线一致，探针随后终止自己启动的程序，退出码1不作为自然退出结论。
- 证据：build/configure-cdl5-coalesced.log、build/build-cdl5-coalesced.log、build/lint-cdl5-coalesced.log、build/assembly-cdl5-coalesced.stdout.log、stderr.log、build/smoke-cdl5-coalesced.json。原 build/run_LiDAR_DataACQ.cmd 继续指向原地更新的可执行文件，更新后现场采集由用户继续验收。
- 仅本地提交，不推送、不发 Release；未改 eMMC、板卡驱动、FPGA、BridgeCore、HandleCore 或仿真交付。

## 2026-10-31：按用户实物确认切回 4 kHz（用户定）

- 用户确认板卡尚未更换 FPGA 逻辑、仍为 4 kHz。cdl5Device 活动类型改为 Cdl5FourKCollector（500×128），主程序固定相邻本地提交 3f6f3181a499b8aa862af453d570ce87b0513f01，实际检出一致。三路收齐长度、图窗尺寸和保存点数随类型统一切换，不修改协议、Handle、Bridge、板卡服务或镜像。
- 官邸 Windows Release 增量构建/独立头编译与 CTest 3/3 通过，包含两规格 Collector 和 8 秒页面验证；主程序及 laser_assembly 增量构建无新增编译诊断，装配四设备/三任务/两 DAQ 族引用与三 ADC 图页验证 8 秒正常退出。生产 exe 8 秒离屏存活，两个 stderr 均为空；生产探针末尾仅结束自己创建的进程，不作自然退出结论。
- 证据：build/configure-cdl5-four-k.log、build/build-cdl5-four-k.log、build/assembly-cdl5-four-k.stdout.log、build/assembly-cdl5-four-k.stderr.log、build/smoke-cdl5-four-k.json、build/cdl5-four-k.stderr.log；官邸 out/build-four-k.log、out/test-four-k.log。本轮只改类型选择，无 QML 改动，未重跑 Linux、qmllint 或实物采集。
- 纠正当前说明和上一轮实物版本的判断，保留上一轮 450×128 软件测试的历史事实。原启动入口与可执行文件原地更新；仅本地提交，不推送、不发 Release，不改 eMMC 或交付包。

## 2026-10-31：Windows 接入 CDL5 采集卡官邸（用户定）

- 主程序从相邻 cdl5Device Git 仓库固定获取 b90603ec202b129d3f02db0781058b24375daa9b，实际检出一致、源码覆盖为空。新官邸尚未公开；其他已发布库的 HTTPS 地址与 SHA 保持。Windows 显式启用桌面模块、关闭 DMA，不引入板端驱动或寄存器映射。
- Workbench 新增 Cdl5Module，保留铭辰、国实、激光器与三个独立任务。两个采集卡族引用交入每个任务，现有登记、退场撤单和协程链不变。此阶段曾按 5 kHz、450×128 配置，随后用户确认未更换 FPGA、板卡仍为 4 kHz，现已纠正；此处保留当时软件验证结果，不作为实物版本依据。三 ADC 各有原谱与 double 文件；物理风速/CNR 和风廓线继续暂缓。
- 官邸 Windows Release、单头、CTest 3/3、qmllint 通过；ArchHFNL 本轮源代码构建、CTest 6/6 通过。后者覆盖生产 Device/Collector/处理线程/三信号/三份保存，450×128 每路 460,800 字节，文件内容逐项核对。均使用模拟收包/系统调用，详见 cdl5Device/VALIDATION.md，不作实卡结论。
- 主程序原 build 的 Release（/W4）及 laser_assembly（/W4 /WX）构建通过，无 C++ 警告；LiDAR_DataACQ_qmllint 和 LidarCdl5Device_qmllint 通过。配置保留既有可选 Qt TaskTree/私有组件及 Vulkan 头提示。
- 装配探针验证四设备/三任务、每任务同一份两卡族引用、唯一 Cdl5Device 后端归属、具体只读 Collector 原型和三 ADC 图页；8 秒正常退出、stderr 为空。生产 exe 8 秒离屏存活、stderr 为空，末尾只结束探针自己创建的进程，不把退出码当作自然退出验证。Direct3D11 合成数据截图已检查，三 ADC 标签、UDP 连接区、采集/保存控件与功率谱显示正常；没有连接或发令实物。
- 证据：build/configure-cdl5.log、build-cdl5.log、lint-cdl5.log、assembly-cdl5.stdout.log、assembly-cdl5.stderr.log、smoke-cdl5.json、cdl5.stdout.log、cdl5.stderr.log、assembly-cdl5-visual.stdout.log、assembly-cdl5-visual.stderr.log、assembly-cdl5.png。配置命令首次因不存在 out 目录而未执行，改用现有 build 日志目录后执行通过。
- 原 build/Release/LiDAR_DataACQ.exe 和 build/run_LiDAR_DataACQ.cmd 原地更新，不新增启动器。打包脚本只补齐新模块的扫描路径，未生成或修改交付包；本轮仅本地提交，不推送、不发 Release，不改板卡服务/SD 镜像/eMMC、simonly 或旧 sim-ui。

## 2026-10-30：发布图表与激光器并恢复远端依赖（用户定）

- ChartCore fa8eb354ba7c216ec4827ea7dfd52d01494d3a19、RayshiningDevice a95aba11f8062c4948f7f43117152567b7b855fd 已推送 GitHub master；激光器自身的 ChartCore 入口也恢复 HTTPS 固定提交。主程序两项地址恢复远端，清空源码覆盖，核对实际 origin 与 HEAD 一致。
- Windows 原 build：Release 主程序及 laser_assembly、qmllint 通过；装配三设备/三任务及唯一后端 8 秒正常退出，生产 exe 8 秒离屏存活、stderr 为空。初次将 lint 与构建并行执行导致共享 obj 文件争用；两个进程结束后顺序执行全部目标通过，没有改业务代码规避。配置保留既有 Qt 私有组件/Vulkan 提示。未重跑 Linux 或实物验证，上一轮功能专项结果仍见对应记录。
- 证据 build/configure-publish-sd-pzt.log、build-publish-sd-pzt-final.log、assembly-publish-sd-pzt.log、smoke-publish-sd-pzt.json。原入口路径不变；本轮推送主程序 master，不创建标签或 Release，不改交付包、simonly、旧 sim-ui 或板端。

## 2026-10-30：SD 电流与 PZT 偏移量绘图接入（用户定）

- 沿用既有 0x31 查询包追加 0x85 / 0x8F，直接解析小端 float32。官邸最新值缓存扩为八项，任一绘图寄存器更新即置本包绘图位，整包最多推一次完整快照；三子图时间戳继续对齐。电流图加入 SD、保持 0–5 A；电压图加入 PZT、调整为 0–30 V。没有新增查询定时器、通道掩码或历史结构。
- ChartCore 固定 fa8eb354ba7c216ec4827ea7dfd52d01494d3a19，RayshiningDevice 固定 333f828392aee71a608b928fdd7981d0765c0512；均为尚未推送的相邻 Git 仓库提交。清空两项源码覆盖后配置，核对实际检出与声明一致。最终激光器提交相较第一次构建只整理一处八值注释及图例说明，随后按最终 SHA 重新构建主程序及装配验证。
- Windows Qt 6.11.2 / MSVC：ChartCore Release/公开头、qmllint、CTest 2/2（94 项趋势检查）通过；激光器 Release/五个公开头、qmllint、CTest 9/9 通过，固定 ChartCore 提交后 QML 1/1 再通过。覆盖两个新增寄存器单独/合包回报、坏包不污染、NaN/Inf 拒绝、完整八值对齐、查询去重、UDP 主体以及实际 QML 更新。详细专项证据见两库 README/VALIDATION。
- 主程序与 laser_assembly Release 增量构建、LiDAR_DataACQ_qmllint 通过，编译和 lint 无新增诊断；配置阶段原有 Qt 私有组件/Vulkan 头提示保持。生产 exe 8 秒离屏存活、stderr 为空，探针仅结束自身创建的进程，不把该退出码解释为自然退出验证。装配验证保留三设备/三任务、精确族名单与唯一激光器后端，8 秒正常退出；Direct3D11 合成数据截图确认电流四线/电压两线、图例和 PZT 低值可见。
- 证据：build/configure-sd-pzt-final.log、build-sd-pzt-final.log、smoke-sd-pzt.json、sd-pzt.stdout.log、sd-pzt.stderr.log、assembly-sd-pzt.log、assembly-sd-pzt.png。原 build/Release 和 run_LiDAR_DataACQ.cmd 原地更新，无新增入口。
- 未连接实物、未重跑 Linux，新寄存器在本台激光器上的实际值仍待用户核对。只作本地提交；板端服务、Handle/Bridge、eMMC、备份、Release/dist、simonly 和旧 sim-ui 均未改动。

## 2026-10-30：激光状态样式与 SD/PZT 调研（用户定）

- 官邸五项状态对齐云台读数的浅色左对齐标题、Consolas 13 pt 普通字重数值；第一项标题改为“激光输出”，设备回报值、两行五列和型号/SN 间距保持。只有样式改动，没有修改发令、查询、桥接或曲线。
- RayshiningDevice 本地固定 34f5147393691f3e646c9f2797991b3c77809e63，从相邻 Git 仓库获取，实际检出 SHA 已核对，无源码覆盖。官邸增量构建、qmllint、123 项 QML 检查及截图检查通过；应用原 build/Release 增量构建无警告，8 秒离屏存活，stderr 为空，相比原有 FreeType 提示无新增诊断。测试末尾由探针结束其自身创建的进程，不将该退出码解释为自然关闭验证。
- 证据：build/configure-readout-style.log、build-readout-style.log、readout-style.stdout.log、readout-style.stderr.log、smoke-readout-style.json。首次探针在结果归档阶段误写 Python 编码名，修正后重跑；随后按实际空 stderr 判定无新增诊断，而非要求旧提示必须出现。未重跑未改动的协议/Linux 全套。
- 原厂 V3.0.48 软件的查询与解码静态核对确认 SD/PZT 是直接回读的测量项，映射及本台尚待实测的限制记入待办和官邸 README/VALIDATION；没有将推测数值接入图表。电压 15–30 V 与 PZT 约 2 V 的显示冲突及 MCU 检测版本差异已记录。
- 原 build/run_LiDAR_DataACQ.cmd 与原 exe 路径保持，仅更新本机程序和本地提交，不推送或创建 Release；没有改动板卡、备份、eMMC、dist、simonly 或旧 sim-ui。

## 2026-10-30：激光器 UDP 官邸与 PetaLinux 桥接服务（用户定）

- Workbench 将激光器实例替换为 LaserUdpModule，仍为铭辰/国实/激光器和三个任务页；族引用与任务不变。串口版 LaserModule 保留在官邸库。窗口仅需枚举选择网卡，端点由 C++ 固定为 Windows 192.168.1.102:55100 ↔ PetaLinux 192.168.1.11:55100。
- RayshiningDevice 固定本地相邻 Git 提交 97e124f7a2533dedc3be45469d3aadb0adae9b98。原 build 清空 FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE，实际检出 SHA 与声明相同；其他依赖仍为原远端版本。该激光器提交尚未推送，因此暂用本地仓库地址，不写入不可获取的远端 SHA。
- 官邸 Windows Qt 6.11.2 / Linux Qt 6.12.0：Release、五头、qmllint、CTest 9/9 通过。应用从固定提交增量构建及应用 qmllint 通过，无新增编译/QML 诊断；laser_assembly 改核对精确 LaserUdpDevice、唯一后端及原三设备/三任务，8 秒通过。生产原 exe 同时 8 秒离屏存活，仅既有 FT_New_Face 提示。
- 真实 Windows UDP 官邸经板端串口桥接自动读到四档 200/400/600/800 ns、型号 1550-ACI-MP、SN 15500300MN260011 与连续测量；断开清空候选并停表通过。仅查询及既有断开关光，未发出光/调功指令。Windows 选择“以太网 6”；板端物理 USB 1-1.4（当前 ttyUSB0）由用户拔掉温控后确认。
- BridgeCore 新增 SysV 服务，本地提交 d7dd27c，运行 192.168.1.11:55100 对端 192.168.1.102:55100；重复启停通过。备份后将启动链接和 root 配置分别固化到 SD 的 image.ub/root-home.tar.gz，内核、设备树、BOOT.BIN、boot.scr、原采集服务、eMMC 未改；本轮没有重启，不宣称开机实测完成。部署与回退见相邻 BridgeCore/deploy/petalinux/README.md。
- 本仓证据：build/configure-laser-udp-pin.log、build-laser-udp-pin.log、verify-laser-udp-assembly-build.log、assembly-udp-pin.log、smoke-udp-pin.json；实机证据在 RayshiningDevice/build/live-udp.log，镜像和启停证据在 BridgeCore/build-board-audit-20261030/laser-service-20261030。
- 原 build/run_LiDAR_DataACQ.cmd 和 build/Release 原地更新，不增加启动器。本轮只提交本地，不推送、不创建 Release；dist、simonly、旧 sim-ui/Docker 保持。

## 2026-10-29：激光器下行主体与本地桥接器（用户定）

- 新激光器本地提交 1d5e1a3cdfbab3e7d06c983aa242ce71de6f2333：官邸只生成主体，LaserHandle 添加帧头/CRC/尾标；线上协议字节不变。库自身 Windows/Linux Release、四头编译、CTest 8/8 通过。
- 应用原 build 临时源码覆盖相邻 RayshiningDevice；主程序 Release 增量构建无编译警告，8 秒离屏存活，stderr 为既有 FreeType 提示，SHA256 C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6。原启动入口已更新，不新增入口。
- 证据 build/configure-body-tx.log、build-body-tx.log、smoke-body-tx.json、body-tx.stderr.log。正式 cmake 远端版本保持上轮已发布 697982a；本轮仅本地提交，未推送或发布 Release，没有操作实物。
- BridgeCore 独立本地仓库提供 Linux 无 UI CLI，复用 HandleCore Serial/Pcap 和两官邸协议头；不依赖本应用、DeviceCore 或 QML。两种协议转发及进程退出验证在其 VALIDATION.md，不将替身通过写为硬件或 ARM 实测。本应用 Windows 直连串口不变，远端桥接接入页面留待后续需求。


## 2026-10-29：发布激光状态布局与字重（用户定）

- RayshiningDevice 697982afd6288a38443b8b80a4cac30ec971ff47 已推送 master，包含五列状态、报警变化日志和普通字重；应用版本入口和模块表同步固定完整提交。
- 原 build 取消激光官邸源码覆盖，从 GitHub 获取并核对实际 SHA。Release 增量构建无警告，原程序 8 秒离屏存活，stderr 与既有 FreeType 基线一致。证据 build/configure-publish-status.log、build-publish-status.log、smoke-publish-status.json、publish-status.stderr.log。
- 主程序推送 master，不创建 Release 或更新 dist、simonly、旧 sim-ui、Docker。未改运行逻辑，未重复协议和双平台全套。

## 2026-10-29：激光五项状态统一字重（用户定）

- RayshiningDevice 本地 697982a 删除出光和模式的单独加粗，五项数值及未知值“—”共用普通字重；布局和数据逻辑不变。原 build 继续源码覆盖官邸，原入口增量更新无警告，8 秒离屏通过；stderr SHA256 与既有 C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6 基线一致。
- 证据 build/build-status-font-weight.log、status-font-weight.stderr.log、smoke-status-font-weight.json。仅本地提交、不推送，正式固定依赖及交付包不变；样式微调未重复专项或双平台验证。

## 2026-10-29：激光状态统一五列（用户定）

- RayshiningDevice 本地 f2d566d：状态区改名“激光状态”，两行五列展示出光、模式、脉宽、功率、频率的标题及实际回报，下方型号/SN 保留两行和组间距。报警移入公共日志，复用已有回报缓存比较变化；重复轮询不刷屏、清除时记一次，不增加状态或补查。
- 官邸 Windows Qt 6.11.2 Release 与 qmllint 无警告，实际 QML 测试 116 项通过（含 2 项截图保存）；已查看侧栏截图，五列和型号/SN 完整。针对报警首报、重复/无关回报、解除及不触发命令验证通过，详细证据见该仓 VALIDATION.md。未连接实物，未重复未改动的 Linux/协议全套。
- 原 build 仅将 FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE 指向相邻开发仓库，正式 CMake 固定提交不变。原 build/Release/LiDAR_DataACQ.exe 增量更新无警告，8 秒离屏存活；stderr 仅既有 FreeType 提示，SHA256 仍为 C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6。原 build/run_LiDAR_DataACQ.cmd 不变，不新增入口。
- 证据：build/configure-status-five-columns.log、build-status-five-columns.log、status-five-columns.stderr.log、smoke-status-five-columns.json。本轮仅本地提交，不推送，不更新 Release/dist、simonly、旧 sim-ui 或 Docker。

## 2026-10-29：发布 UI 整理及激光连接时序修复（用户定）

- 五库已推送：UICore 5d4ccc1、ChartCore a12d764、HandleCore 3470a1d、DeviceCore b392e3、RayshiningDevice 4ef82f4；完整 SHA 见 modules/README.md 和三个 CMake 版本入口。主程序原 build 与 callback-lifecycle 验证目录取消相关本地源码覆盖，从 GitHub 固定提交获取；实际检出 SHA/地址记录在 build/publish-remote-pins.json。
- 激光状态三组增加间距；true 通知先查脉宽/身份，再启动立即查询一次的 500 ms 定时器。false 同步尝试一次关光、清状态/候选并停表；普通回报仍是状态唯一来源，关光确认不会冒充断开。关闭后排队到达的旧回报不重新填入已清空的显示。
- Handle.stop 在所属线程、促断之前同步发 false，worker 退出不再发 false。Device 同步撤运行与锁，finished 只通知状态回读。允许在途回调期间取消，但依赖资源仍在 stop 等待完成后才销毁。旧 finished 不影响新任务/看门狗，关闭前已完成帧仍消费；不新增状态位、连接代数或保存排空。
- Windows Qt 6.11.2 / MSVC：HandleCore 全模块 CTest 13/13，DeviceCore 1/1，UICore 3/3，ChartCore 2/2，激光器 8/8。各库公开头、Release 编译及相关 QML 检查通过；激光实际页面配串口替身验证 110 项，另一次截图运行 112 项（含 2 项保存），分组截图已查看。详细证据见各库验证说明；没有连接真实硬件。
- Linux ArchHFNL / GCC 16.2.1 / Qt 6.12.0：HandleCore 13/13、DeviceCore 1/1、激光器 8/8；激光器使用远端固定依赖，编译无警告。Qt 6.12 qmllint 保留既有 SurfaceChart 的 state 名称遮蔽提示，无新增激光 QML 诊断；Windows 6.11.2 对应检查无警告。远端证据目录 ~/.cache/lidar-connection-20261029，详见官邸 VALIDATION.md。
- 主程序远端版本 Release 与 LiDAR_DataACQ_qmllint 通过，最终增量构建无警告；callback-lifecycle 全部 7/7（55.48 秒），覆盖同步关闭、回调退出、旧通知、新看门狗、完成帧保留和三种独立编排。断电发生在构建中，恢复时 MSBuild 自动重建损坏的 .tlog 并报 MSB8015；恢复完成后的两目录增量复查均无该提示。保留初始及最终日志，不将断电前未完成构建记作通过。
- 原 build/Release/LiDAR_DataACQ.exe 已更新，原 build/run_LiDAR_DataACQ.cmd 不变，不另建入口。laser_assembly 验证三设备/三任务、族名单、唯一激光后端和 8 秒运行通过；生产程序另运行 8 秒离屏存活。stderr 仅既有 FreeType 提示，SHA256 为 C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6，与既有同环境基线一致。
- 本机证据：build/publish-connection-configure.log、publish-connection-build-resumed.log、publish-build-final.log、publish-assembly.log、publish-smoke.json 及 stdout/stderr；build/callback-lifecycle 的 publish-build-resumed.log、publish-build-final.log、Testing/Temporary/LastTest.log。历史 LastTestsFailed.log 不代表最后一轮结果，最终 CTest 7/7 以 LastTest.log 为准。
- GitHub 自动验证已确认成功：[UICore](https://github.com/Lateef-ZHOU/UICore/actions/runs/40837760493)、[ChartCore](https://github.com/Lateef-ZHOU/ChartCore/actions/runs/40837998917)、[HandleCore](https://github.com/Lateef-ZHOU/HandleCore/actions/runs/40837927512)、[DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore/actions/runs/40838332684)、[RayshiningDevice](https://github.com/Lateef-ZHOU/RayshiningDevice/actions/runs/40838962101)。激光仓既有 Windows 自托管任务未启用而跳过，Windows 结论来自本机验证，不能表述为其线上 Windows 已运行。
- 本轮推送主程序 master，不创建 Release/标签，不更新 dist、simonly、旧 sim-ui 或 Docker 交付。

## 2026-10-29：公共下拉框弹出位置及空列表（用户定）

- UICore 本地 5d4ccc1：ChoiceBox 统一弹出位置、可用高度和滚动，空表不挂接弹层；ChoiceField 保留原 value/committed 契约。RayshiningDevice 本地 0e84e80：脉宽/频率改用 ChoiceBox，串口/网卡通过 ChoiceField 复用；不改变候选、查询或发令逻辑。
- UI 库 Windows Release 与 qmllint 无警告，CTest 3/3 通过；Basic/FluentWinUI3 各 9 个交互场景（初始化/收尾计入后各 11 项），覆盖上下弹出、长列表、初始空表及清空/重填、键鼠选值、拒绝选择和侧栏位置变化。上下截图已查看，Fluent 原生控件背景不作为离屏画质依据。激光器 Release、qmllint 和既有 QML 1/1、97 项通过，完整证据在各库验证说明。
- 原 build 增加 FETCHCONTENT_SOURCE_DIR_LIDAR_UICORE=C:/Users/lateef_zhou/Documents/UICore，既有激光器/ChartCore 覆盖保持。主程序 Release 增量构建无警告，经原 build/run_LiDAR_DataACQ.cmd 启动原 build/Release/LiDAR_DataACQ.exe（2.0.0），8 秒离屏存活、stderr 为空。
- 证据 build/configure-choice.log、build/build-choice.log、build/main-choice.err、build/smoke-choice.json。仅本地提交；远端版本待授权推送库后再升级，交付包、simonly、旧 sim-ui 和 Docker 不动。未连接实物或重跑 Linux/协议全套。

## 2026-10-29：激光按钮与状态布局、单曲线图例（用户定）

- RayshiningDevice 本地 6bb5558：连接与两组控制按钮分别等分整行；状态分为出光/模式、四列数值、型号/SN 三层。脉宽状态用真实回报编号查 ns，控制区选择独立。ChartCore 本地 0337e5e：所有非空曲线组显示图例，电压单曲线显示“系统电压”和线色；没有新增 UI 状态、查询或发令接口。
- 官邸 Release 增量构建及 qmllint 无警告，实际 QML 验证 99 项通过（含 2 项截图保存）；另用 Basic 离屏样式核对三对按钮文字和排布。状态栏 400 像素截图确认分层和 SN 单行；图例已查看。ChartCore Release 增量构建无警告、CTest 2/2 通过（77 项趋势图检查及组件装配）。离屏截图只验证文字/布局，不宣称 GPU 曲线画质或实物通信验证。
- 原 build 新增 FETCHCONTENT_SOURCE_DIR_LIDAR_CHARTCORE 指向 C:/Users/lateef_zhou/Documents/ChartCore，与既有激光器源码覆盖共同联调。正式 GitHub SHA 不改；发布时须先推送库，再升级固定版本并取消源码覆盖验证。
- 原 build/Release/LiDAR_DataACQ.exe（2.0.0）增量更新无警告；经原 build/run_LiDAR_DataACQ.cmd 运行 8 秒离屏存活，stderr 为空。证据 build/configure-single-legend.log、build/build-laser-status-layout.log、build/main-laser-status-layout.err、build/smoke-laser-status-layout.json；两库专项结果和截图见各自验证记录。
- 仅本地提交，不推送、不更新 Release/dist；simonly、旧 sim-ui 与 Docker 不动。未连接真实设备，未重复 Linux/协议全套。

## 2026-10-29：激光表单对齐与首次脉宽查询（用户定）

- RayshiningDevice 本地 60da54a：参数行复用波束计划同款 FieldRow；单位写入标签，脉宽选项只显示数值，空菜单留白。连接成功追加一次脉宽列表查询，手动更新保留，周期/确认补查不含列表；无 C++ 或协议调整。
- 官邸 Windows Release 增量构建及 qmllint 无警告，既有 QML CTest 1/1、93 项通过（含 8 秒离屏），只有既有 FreeType 提示。记录见该仓 VALIDATION；无真实设备操作。
- 主程序原 build 增量构建无警告，经原 build/run_LiDAR_DataACQ.cmd 启动原 build/Release/LiDAR_DataACQ.exe（2.0.0），8 秒离屏存活、stderr 为空。证据 build/build-laser-form-width.log、build/main-laser-form-width.err、build/smoke-laser-form-width.json。
- 源码覆盖仍指向相邻激光器仓库；正式依赖、Release/dist、simonly/Docker 保持。仅本地提交，不推送，未重复协议和 Linux 全套。

## 2026-10-29：激光控制精简与断开状态清理（用户定）

- RayshiningDevice 本地 5f73753：关闭入口尝试一次种子关光再关闭，失败仍收尾；断开清空种子状态和旧脉宽列表，关光确认不清屏、继续补查实际值。删除连接/空脉宽置灰和查询分区，在线固定 500 ms 查询；功率复用共享 IntField，内外控改两按钮，移除单通道型号的光开关发令/UI。频率 5/8/10、回报脉宽与功率换算保持。
- 官邸 Release 增量构建、qmllint 无警告；CTest device/telemetry/commands/qml 4/4，47/41/50/93 项通过。串口替身覆盖正常/失败关闭及单次关光；QML 覆盖显示清理、关光回报、控件与菜单，含 8 秒离屏，只有既有 FreeType 提示。完整记录在官邸 VALIDATION；未连接真实硬件。
- 原 build 增量构建无警告；经原 build/run_LiDAR_DataACQ.cmd 启动原 build/Release/LiDAR_DataACQ.exe（2.0.0），8 秒离屏存活且 stderr 为空。证据 build/build-laser-ui-simplify.log、build/main-laser-ui-simplify.err、build/smoke-laser-ui-simplify.json。
- build 仍通过源码覆盖使用相邻官邸仓库；正式固定依赖 619b699、既有 Release/dist、simonly 和 Docker 不动。仅本地提交，不推送；未重复 Linux 或未改动的成帧全套。

## 2026-10-29：频率三档菜单（用户定）

- RayshiningDevice 本地 405257c：频率只可选择 5、8、10 kHz，默认 10；发送直接读控件当前值，删除自由整数输入、重复频率草稿和范围提示。选择仅影响下次显式命令，不主动发送或改写状态；实际频率仍按设备回报显示且不覆盖选项。
- 官邸 Windows Qt 6.11.2 Release 增量构建、qmllint 通过，无警告；QML CTest 1/1、71 项检查通过，新增选择不发令、不预写回报及回报/选择相互独立的检查，保留 SN 布局与 8 秒离屏。仅既有 FreeType 提示，证据见官邸 VALIDATION。
- 主程序原 build 增量构建通过、无编译警告，经原 build/run_LiDAR_DataACQ.cmd 启动，核对 build/Release/LiDAR_DataACQ.exe 版本 2.0.0，8 秒存活且 stderr 为空。证据 build/build-frequency-menu.log、build/main-frequency-menu.err、build/smoke-frequency-menu.json。未连接实物；仅本地提交，不推送、不改正式固定版本和 Release/dist，simonly/Docker 不动。

## 2026-10-29：频率协议核查、SN 整行布局

- RayshiningDevice 本地 0acfd0e：核对协议后确认频率按小端 uint32、kHz 单位原值发送/回读/显示。型号手册列 5/8/10 kHz（可定制），用户确认 8 kHz 能正常回报。当前输入框仅限正整数，软件并未要求每个正整数都受设备支持；本轮不改频率控制范围，也不按推测增加缩放或取档。
- SN 完整拼接无新增换行；用相同编号复现旧 GridLayout 把 SN 宽度限制在约 138/144 像素、随频率位数变化。型号、SN、报警现直接使用 Section 的整行宽度；相同编号在各频率下保持单行和稳定宽度。
- 官邸 Windows Qt 6.11.2 Release 增量构建、qmllint 无警告；CTest reply/commands/qml 3/3，共 208/45/67 项检查通过。测试频率 1/5/8/9/10/12/20 在生产编解码路径保留原值，QML 布局及既有 8 秒离屏通过；仅既有 FreeType 提示。串口使用替身，无实机收发。
- 用户关闭程序后，原 build/Release/LiDAR_DataACQ.exe 增量构建通过；经原 build/run_LiDAR_DataACQ.cmd 启动，版本 2.0.0、8 秒存活、stderr 为空。证据 build/build-frequency-audit.log、build/main-frequency-audit.err、build/smoke-frequency-audit.json。未创建新入口；正式远端固定版本、Release/dist、simonly/Docker 不变，不推送，未重复 Linux。

## 2026-10-29：回报生成脉宽列表与功率显示换算（用户定）

- RayshiningDevice 本地 30364f2：脉宽下拉框初始为空，只列设备回报可选的实际 ns 值；发送对应原编号，不用菜单行号。点击“更新”查询六槽，初查、轮询、型号查询和确认补查不含列表；部分更新保持所选编号，无可选项不提交出光。用户已实测种子支持调功，写入范围 0..100、回报范围 0..255；发送不变，实际状态按原值乘 100/255 显示一位小数，25 显示 9.8%、255 显示 100.0%。
- 官邸 Windows Qt 6.11.2 Release 增量构建、qmllint 无警告，CTest commands/qml 2/2 通过（31 项命令、41 项 QML 检查，含 8 秒离屏）。涵盖原始 ns、稀疏编号、部分/重复/空列表、轮询不重建选项及功率换算；串口替身验证编号 5、915 ns、原值 10% 的报文。只有既有 FreeType 提示，无新增 QML 运行错误；详见该仓 VALIDATION。
- 主程序原 build 增量构建成功，无编译警告；实际通过原 build/run_LiDAR_DataACQ.cmd 启动，核对路径 build/Release/LiDAR_DataACQ.exe、版本 2.0.0，8 秒离屏存活，stderr 为空。证据 build/build-pulse-options.log、build/main-pulse-options.err、build/smoke-pulse-options.json。
- build 继续用 FetchContent 源码覆盖指向相邻官邸；正式远端固定版本不改。本轮未连接实物或发出光命令，未重复 Linux/解析全套；不新增入口，不推送或更新 Release/dist，simonly/Docker 不动。

## 2026-10-29：种子功率原值下发与单模块查询（用户定）

- RayshiningDevice 本地 1930175：放大界面、主动查询及诊断日志移除，初查/轮询/两个手动按钮只发种子；底层接收兼容保留。QML 功率草稿改为 0..100%、默认 1%，只通过原显式按钮提交；删除 C++ 把种子功率强制改为 100% 的分支。状态栏仍消费真实回报，空确认只触发状态查询，不把发送值当成实际功率；没有新增独立在线调功命令。
- 官邸 Windows Qt 6.11.2 Release 全目标（四个单头编译）及 qmllint 无警告；CTest 8/8。29 项命令验证覆盖地址 0 的 80% 文档完整帧、0/1/37/100 原值编码及越界零发送；20 项 QML 检查覆盖草稿/回报独立、编辑不发送、仅种子查询和 8 秒离屏。该仓证据 build/build-seed-power.log、lint-seed-power.log、test-seed-power.log。
- 用户正常关闭主程序后，原 build/Release/LiDAR_DataACQ.exe 已增量更新，无编译警告；生成 QML 已核对功率输入与单地址查询。通过原 build/run_LiDAR_DataACQ.cmd 启动，确认路径与版本 2.0.0，8 秒离屏存活、stderr 为空。主仓证据 build/build-seed-power.log、main-seed-power.err、smoke-seed-power.json。
- 软件验证未连接实物或发出光命令；功率实际能否调整交用户测试。未重复 Linux，不另增入口，不更新正式远端依赖或 Release/dist，不推送，simonly/Docker 不动。

## 2026-10-29：恢复唯一的原本机入口（用户定）

- 用户要求删除后来增加的测试入口。本机原 build 已重新配置，FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE 指向相邻开发仓库 9219480，并按当前主程序重新构建 build/Release/LiDAR_DataACQ.exe（2.0.0）。核对其生成 QML 包含两个地址的查询和“定时查询种子与放大模块”。后续本机联调直接更新该路径。
- 保留并整理原 build/run_LiDAR_DataACQ.cmd，以自身目录定位 Release 主程序；删除 build/release-2.0.0/start-local.cmd 及该目录的重复主程序 exe。其他构建缓存、历史证据和已发布 dist 包保持；桌面原快捷方式仍进入 build，无需切换入口。
- Windows Qt 6.11.2 Release 构建通过，无编译警告。实际经原启动脚本运行，确认子进程路径为 build/Release/LiDAR_DataACQ.exe、版本 2.0.0；8 秒离屏存活，stderr 为空。证据 build/configure-single-entry.log、build/build-single-entry.log、build/smoke-single-entry.json、build/main-single-entry.err。配置阶段保留环境已有的可选 Qt6QmlAssetDownloaderPrivate 缺 Qt6TaskTree 及 Vulkan 头未找到提示，不影响本轮构建和启动。
- 未打开实物连接，不推送、不发 Release；正式远端版本声明及 simonly/Docker 不动。以下 release-2.0.0 启动路径仅为历史记录，不再作为日常入口。

## 2026-10-29：激光器查询覆盖两个地址（用户定）

- RayshiningDevice 本地 9219480：初查、定时及“状态与测量”“型号与脉宽”两个按钮均分别发地址 0、1；首次失败不短路第二次。放大有效回报写入日志以供实测辨认，不恢复放大显示、不触发补查。控制及确认补查仍只发种子，种子图范围保持。协议允许脉宽号 0..5 共六槽，各自回报可选标记；型号仅开放部分槽位不与协议冲突，本轮未改脉宽和功率控件。
- build/release-2.0.0 继续源码覆盖联调，实际生成的 LaserModule.qml 已核对包含双地址发送。Qt 6.11.2 Release 增量构建无警告；生产程序 8 秒离屏存活，仅有既有 FreeType 提示，无新增 stderr。证据 build-query-both.log、main-query-both.err、smoke-query-both.json。官邸 qmllint 无警告，QML 1/1、17 项检查通过，详情见其 VALIDATION.md。未重复 Linux/协议全套。
- 使用 build/release-2.0.0/start-local.cmd 启动本机新版；旧 build/Release 仍是另一份程序，本轮没有覆盖或关闭用户进程。未连接实物，尚不能断言地址 1 无回包。仅本地提交，不推送、不更新正式远端依赖或 Release/dist，simonly 与 Docker 不动。下方单模块查询记录保留历史依据，现行行为以上述为准。

## 2026-10-29：激光器种子单模块与量程（用户定）

- 按老师确认的硬件配置，RayshiningDevice 本地 b4b8de8 只保留种子页/状态/控制，删除放大相关 UI 与状态缓存；初查、定时、手动、确认补查只发种子。定时读取仍包含状态及六项测量。收到放大回报不参与本页显示或补查，C++ 双模块解析与信号保留。电流 0–5 A、电压 15–30 V，温度不变。
- 现有 build/release-2.0.0 源码覆盖联调：Windows Qt 6.11.2 Release 增量构建零警告，生产程序离屏 8 秒存活，stderr 无新增内容。证据 build-seed-only.log、main-seed-only.err、smoke-seed-only.json。官邸 qmllint 通过，reply/telemetry/qml 三项 3/3，QML 14 项含单图页与放大确认不补查的检查；未重跑 Linux/全部协议。
- 本机入口仍为 build/release-2.0.0/start-local.cmd，原 build/Release 用户实测窗口保持。未自动连接硬件、未发出光命令；仅本地提交，不推送、不改正式固定依赖或 dist/Release，simonly 与 Docker 不动。此前双模块轮询记录仅保留历史依据。

## 2026-10-29：激光器双模块定时监测本机联调（用户定）

- RayshiningDevice 本地提交 2ab2ce2：QML 定时器每轮分别向种子、放大模块读取状态和六项测量，不跟随手动控制对象；勾选文案同步。手动查询、连接初查、确认补查和收到回报才更新状态的链路保持。放大图空白暂不能判定为型号不支持，保留图窗待实测。
- 主程序远端固定提交仍为 619b699；build/release-2.0.0 单独设置 FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE=C:/Users/lateef_zhou/Documents/RayshiningDevice 用于本机联调。Windows Qt 6.11.2 Release 增量构建零警告，生产程序 8 秒离屏存活，无新增 stderr；证据 configure-poll-both.log、build-poll-both.log、main-poll-both.err、smoke-poll-both.json。官邸 qmllint 和既有 QML 1/1（12 项、8 秒）通过，记录在该仓 VALIDATION.md。
- 新二进制为 build/release-2.0.0/Release/LiDAR_DataACQ.exe，本机启动入口 build/release-2.0.0/start-local.cmd。不关闭用户正在实测的旧 build/Release 窗口，不自动连接串口或出光。本轮仅本地提交，不推送、不改版本号或 dist，不更新 GitHub Release；simonly、旧 sim-ui、Docker 不动。

## 2026-10-29：Windows 2.0.0 通信测试 Release（用户定）

- 用户授权发布 Windows Release，并确认激光器仓库公开、MIT、署名 2026 周涛（ZHOU TAO）。RayshiningDevice 新增许可与第三方说明、远端 ChartCore 地址和 CI，协议/UI 生产逻辑不变；新仓 Linux Actions 已通过。ChartCore、SqafDevice、McztDevice、HfnlDevice、LidarQDevice 的本地改动已推送。
- 主程序 2.0.0：相比 1.1.0，功率谱已改为小端 double，按既定对外数据格式版本规则升级主版本；当前三设备/三任务保持。全部 16 项自有依赖从 GitHub 完整 SHA 拉取，build/release-2.0.0 新目录没有源码覆盖，核对结果 remote-pins.json；未修改 simonly、旧 sim-ui 或旧包。
- Windows Qt 6.11.2 / MSVC Release 全新构建通过，无编译警告。主程序 qmllint 最终通过，无 QML 警告；首次并行元类型生成有 SnakeTask 的 MSB8066（无 QML 源码诊断），串行重跑生成目标后通过，未修改生产代码。既有 laser_assembly 8 秒装配通过。证据：该构建目录 configure.log、build.log、lint.log、lint-final.log、assembly.log。
- 新包独立放 dist/LiDAR_DataACQ-2.0.0-win64，不覆盖历史目录。windeployqt 收集动态 Qt/QML，补齐 libserialport、VC CRT、VCOMP140；当前固定 D3D11，不收无调用的 OpenGL 软件光栅器。保留 D3D12 专用 dxcompiler/dxil 未找到的部署提示，当前不使用 D3D12。
- 不捆绑 Npcap DLL/驱动，目标电脑先自行安装。启动.cmd 仅为子进程加入系统 Npcap 路径，README 说明系统网卡地址、固定端点、COM 选择、模块选择与保存格式。打包脚本支持独立 BuildDir/Out，拒绝覆盖非空目录；发版脚本支持版本目录，拒绝覆盖同版本 zip。
- 运行包清洁 PATH 离屏 8 秒检查 DIST OK；Windows/D3D11 平台启动另存活 8 秒，stderr 为空。读取实际进程模块确认 Qt/libserialport/VC 来自包内，Npcap/D3D11 来自 Windows，无 C:/CPPLibrary 或开发构建依赖（package-check.log、package-d3d.err、package-modules.json）。未打开实物连接，不宣称已通过现场通信测试。
- 随包 licenses 保留依赖声明，同版 Release 另附第三方源码归档（Qt 6.11.2 对应模块逐项验证官方 SHA256；libserialport 0.1.1 标签与公开头匹配的 MSVC 源码树；Qt 构建配置和清单）。应用 zip 与源码附件附 SHA256。

发布入口：scripts/release.ps1 -Dir dist/LiDAR_DataACQ-2.0.0-win64。新包首次运行见 docs/windows-release.md；GitHub Release 地址为 https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v2.0.0 。

## 2026-10-28：铭辰固定连接与统一只读摘要（用户定）

- 铭辰 open 只收网卡下标，删除 QML 的 IP、端口、MAC 草稿；设备 192.168.6.6:2000、本机 192.168.6.10:1000 由 McztConfig 固定，继续 ARP。四个网口页面统一显示“设备端点 ↔ 本机端点”，不显示 MAC。视强/激光器均显示由实际构参生成的波特率、数据位、停止位、校验和流控，未更改其线路规格。
- 五个官邸独立 Windows Qt 6.11.2 Release 构建及 qmllint 通过，无编译/QML 警告；四个既有官邸页面冒烟各 1/1，激光器既有 QML 1/1（12 项、8 秒）通过。国耀两页都编译/静态检查，既有运行冒烟仅实例化 450×200。激光器首轮测试缺少 libserialport 运行库 PATH 而超时，补齐环境后通过；未改测试超时或运行代码。各仓证据：build/build-connection-summary.log、build/test-connection-summary.log。
- 主程序通过五仓的本地 Git 固定提交重新拉取；逐项核对实际检出 SHA 与声明一致，所有应用 FetchContent 源码覆盖为空。Release 增量构建、qmllint、既有 laser_assembly 8 秒装配和生产程序 8 秒离屏冒烟通过，无新增编译/QML 警告。stderr SHA256 仍为 C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6，仅有既有 FreeType 提示。日志：build/configure-connection-summary.log、build/build-connection-summary.log、build/lint-connection-summary.log、build/assembly-connection-summary.log、build/main-connection-summary.err。
- 实际打开新主程序，逐页查看铭辰、国实和激光器：连接区摘要完整，网口无 MAC、无 IP/端口输入，串口规格以两行显示。未点击连接或发送硬件命令，未恢复隐藏设备页面。小改不重复 Linux 或全套硬件回归；当前设备/任务名单、simonly、旧 sim-ui、Docker 包不变。五官邸及主程序仅本地提交，未推送；版本表见 modules/README.md。

## 2026-10-28：固定型号连接规格与连接区精简（用户定）

- 激光器删除串口刷新，视强只选端口并固定 SqafConfig 的 9600/8N1/无流控；国实与国耀两规格只选网卡，open 只收下标。国实既定地址/端口/MAC 不变；国耀改为本机 192.168.1.102:57568、设备 192.168.1.10:57568、MAC 00:11:22:33:44:55。删除对应可编辑设置和旧接线；铭辰、Handle 的 ARP/重连及采集链保持。
- 主程序固定相邻本地 Git 提交：SqafDevice `d6f4d3e`、HfnlDevice `7564718`、LidarQDevice `1be127d`、RayshiningDevice `20aacfc`，完整版本见模块说明。四项 FetchContent 源码覆盖均为空，实际检出 SHA 与声明一致。Sqaf 版本也包含此前已完成、仅本地的 Pelco-D 环形容器提交 `de2e558`；本轮未再次改成帧算法。
- Windows Qt 6.11.2：四官邸独立 Release 和 qmllint 通过；视强、国实、国耀现有 450×200 页面冒烟分别 1/1，激光器 QML 1/1（12 项、8 秒）通过，无编译/QML 警告。640×128 页面参与编译/qmllint，未另做其运行截图。三库日志为各自 build/build-fixed-connection.log、test-fixed-connection.log；激光器日志为 build/build-no-refresh.log、test-no-refresh.log。不重复 Linux 或协议全套，不宣称实物连通已验证。
- 主程序从固定提交重配置、Release 增量构建及 qmllint 通过，无编译/QML 警告：build/configure-fixed-connections.log、build/build-fixed-connections.log、build/lint-fixed-connections.log。8 秒离屏 stderr SHA256 `C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6` 与上轮一致，仅既有字体提示，见 build/main-fixed-connections.err。
- 实际 D3D11 装配验证通过，已查看 `C:/Users/lateef_zhou/.codex/lidar-maintenance/laser-no-refresh-20261028.png`，确认激光器刷新按钮移除；图中曲线是验证程序注入。当前三设备/三任务名单不变，视强与国耀未重新加入主界面；未打开实物连接，未修改 simonly、旧 sim-ui 或交付包。四官邸与主程序仅本地提交，不推送。

## 2026-10-28：激光器状态侧栏与串口选择（用户定）

- RayshiningDevice 更新到本地固定提交 `ae908ab08fdd634b0bebc322d913006e56f5ef5a`：种子、放大各自一份右侧状态收缩栏；左侧只放趋势图。串口复用网卡的不可编辑 ChoiceField，刷新保留仍存在的端口。没有改变后台、协议和查询规则。
- 清空源码覆盖的现有构建从相邻 Git 仓库取得上述提交；Windows Qt 6.11.2 Release 增量构建及激光器 qmllint 通过，无编译/QML 警告。日志：`build/configure-laser-sidebar.log`、`build/build-laser-sidebar.log`。激光器仓既有 QML 检查 1/1（12 项，含 8 秒离屏）通过；此次为布局小改，不重跑 Linux 和协议全套。
- 主程序离屏存活 8 秒，stderr SHA256 `C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6` 与上轮一致，仅有既有 FreeType 提示。证据：`build/main-sidebar-smoke.err`。实际 D3D11 装配验证通过，已查看 `C:/Users/lateef_zhou/.codex/lidar-maintenance/laser-sidebar-20261028.png`：右侧两份状态栏和串口选择布局正常，左侧无状态文字；曲线仅为验证程序注入。
- 主程序只更新依赖与说明，两仓仅本地提交，未推送；无实物连接、simonly 或交付包改动。

## 2026-10-28：激光器官邸接入与设备装配精简（用户定）

- 主程序只实例化铭辰云台、国实采集卡、镭晟激光器，保留三个任务页；任务接收的族引用只有铭辰与国实。其他官邸库及构建入口保留，未删除型号能力。simonly、旧 sim-ui 和 Docker 交付包未改。
- 激光器新增种子/放大模块独立状态和三组趋势图、串口连接、显式发令、手动/定时查询及必要确认后的状态查询。读取回包和空图不触发查询，发送成功不冒充设备已执行；未打开真实串口或执行实物出光。
- ChartCore 固定本地提交 `5fd7a0663319e085089b6011510a6624ffb0708d`，RayshiningDevice 固定 `329c96b5c51c6cd1443721365a71580d7d08ffb1`。两项源码覆盖均清空，由 FetchContent 从相邻独立 Git 仓库拉取；实际检出 SHA 与声明一致。两库及主程序仅本地提交，发布前需保留这些相邻仓库，未推送。
- Windows Qt 6.11.2 / MSVC 19.51：最终固定版本 Release 构建通过，生产与装配验证无编译警告；CMake 主程序及激光器 qmllint 无警告/错误。证据：`build/configure-laser-pinned.log`、`build/build-laser-pinned.log`、`build/lint-laser-pinned.log`。
- `laser_assembly` 实际加载生产 Workbench.qml，验证三设备/三任务、各一项 GMB/DAQ 引用、其他设备未创建及激光器唯一后端；8 秒离屏通过。主程序另行存活 8 秒，只有已有 FreeType 字体提示，无 QML 运行错误；本轮 stderr SHA256 为 `C90A7865CFBF5FC9D4CC2852F641697716C77D41D0B12629044B6FB41EA40FF6`，不沿用旧记录的哈希。证据：`build/test-laser-pinned.log`、`build/main-laser-pinned.err`。
- 已检查实际 Direct3D11、生产主题下的界面截图：`C:/Users/lateef_zhou/.codex/lidar-maintenance/laser-ui-main-final-20261028.png`。示例曲线仅由验证程序注入，生产程序仍从离线空图开始；两模块页、右侧控件和末尾日志布局可用。
- 激光器独立仓库 Windows Qt 6.11.2 / Linux Qt 6.12.0 Release、四个公开头独立编译及 CTest 均 **8/8、921 项检查**通过，覆盖成帧、语义解析、全量快照、命令字节、无查询循环和 QML 所有权；详细证据在该仓 `VALIDATION.md`。不将独立官邸的 Linux 验证表述为主程序整体 Linux 验证。
- 部署脚本增加激光器 QML 导入路径；windeployqt dry-run 退出 0，未生成或覆盖交付包。扫描保留缺少 D3D12 的 dxcompiler/dxil 及未设置 VCINSTALLDIR 的提示，不能据此声称完整运行包已验证；当前主程序使用 D3D11。证据：`build/deploy-laser-scan.log`。
- 多子图未来共用一份时间序列的要求已记入待办及 ChartCore README；本轮不改各子图的历史存储和完整六值更新接口。

复跑装配验证：构建 `laser_assembly` 目标后，以 Qt/Npcap/libserialport 运行库路径启动 `build/Release/laser_assembly.exe`。设置 `QT_QPA_PLATFORM=offscreen` 且不传参数进行离屏验证；截图时改为 `QT_QPA_PLATFORM=windows` 并传入 PNG 路径，使用 D3D11 注入验证曲线，均 8 秒退出。

## 双入口官邸与独立 simonly 应用（2026-10-27 用户定）

证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-27-simonly`。六个依赖仓库与新 [LiDAR_DataACQ-simonly](https://github.com/Lateef-ZHOU/LiDAR_DataACQ-simonly) 公开发布；主程序仅本地更新固定版本与说明，不推送 master。旧 sim-ui 工作树干净，原 Docker 交付未改。

- Windows Qt 6.11.2、新应用 Release 构建及 CTest **6/6**，公开头严格编译；配置/八种风场/三任务隐藏采样/取消 **57/57**，生产命令行 **19/19**。记录 `app-test.log`、`remote-app-test.log`、`windows-cli-qt/cli-results.json`。
- 原生 Linux Qt 6.12：构建、CTest **6/6**、生产命令行 **32/32**，三任务真实出谱与径向风、环形/蛇形风廓线、小端 double 检查及 SIGTERM/SIGINT 取消。记录 `linux-result.log`、`linux-cli-results.json`。
- Docker 使用 Ubuntu 24.04 基层及独立 Qt 6.11.2 层，从远端拉取固定源码。官方归档网络下载慢，转用原验证过的缓存并照常逐项 SHA256 检查。容器专项 **36/36**：无显示/GPU，三任务落盘、只读 JSON、输出所有者、无串口/Pcap 依赖、无编译器运行层、docker stop 正常及累积中退出0；不新增保存排空。记录 `docker-build.log`、`docker-results.json`。
- 全功能主程序 Release /W4 构建零编译警告，8 秒离屏 stderr SHA256 与原基线一致；Direct3D 集成 **777/777**（`integration-results/results.json`）。两套页面提取共用风场/探测器字段和图窗未改变原业务行为。
- CMake qmllint：新应用、五官邸、TaskUI 无 Warning/Error（`lint-final.log`）。新增强类型风场属性保留 final，显式 C++ 构造且 QML 不可创建；修复 Qt 6.11 对默认可构造 final 对象的注册编译问题。
- 新应用和主程序均实际从远端固定提交构建，六项检出 SHA 一致（`remote-pin-audit.json`）；六个依赖库双平台 Actions 通过（`ci-current.json`）。本轮不重复硬件收发测试。


## 九官邸独立发布与主程序远端接入（2026-10-26 用户定）

证据目录：`C:\Users\lateef_zhou\.codex\lidar-maintenance\2026-10-26-residence-repositories`。主程序基线 `5cc6d65`，分仓/固定提交清单见 [模块说明](../../modules/README.md)。九仓公开、MIT、署名 2026 周涛（ZHOU TAO）；主程序本轮只本地提交。

- 迁移审计 `source-audit.json` / `final-audit.json`：48 个生产文件迁入九官邸及 TaskCore 配套后，与基线逐字节一致（仅规范换行比较），原应用文件均已移除。应用 include/ 只剩 Workbench.h / Workbench.qml。无代码副本、转发头或中央工厂；三个计划与协程各归任务仓。
- Windows Qt 6.11.2：主程序远端固定版本 Release /W4 构建零编译警告；取消全部 FetchContent 本地源码覆盖后实际从 GitHub 拉取，11 个本轮仓库的本地/远端/实际检出提交一致（`remote-app-configure.log` / `remote-app-build.log` / `final-audit.json`）。27 个官邸与应用公开头分别 /W4 /WX 编译通过（26 个官邸 + Workbench；`modules-final-build.log` / `app-header-build.log`）。
- 九官邸真实页面创建、唯一具体后端的 QObject parent 与销毁验证 **9/9** 通过（`modules-final-test.log`）。国耀同一仓库验证两个型号页面。
- 生命周期/三任务序列/等待器/处理器所有权 **7/7**（`lifecycle-test.log`），Collector/驻留 **2/2**（`collector-test.log`），Pelco-D 收发成帧 **1/1**（`serial-test.log`）；后者另以远端源码头入口重跑 **1/1**（`remote-serial-test.log`）。
- Direct3D11 真实页面及采集集成 **777/777**，零失败（`integration-results/results.json`）：涵盖三任务、原型/消费/保存、角度历史、绘图、隐藏恢复、状态、日志、类型拒收和模块销毁。
- CMake 配置下主程序、九官邸及 UI/Charts/TaskUI 的 qmllint 全部通过，零 Warning/Error（`remote-qmllint.log`）。最初 all_qmllint 额外触发 Debug 构建时暴露 PcapInterfaces 的 Windows 不可达尾部返回；移入 Linux 条件分支后重新验证，枚举行为未改变。
- 新程序 8 秒离屏存活，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（`smoke-result.json`）。windeployqt 只读扫描成功，确认九官邸和间接 QtQuick.Dialogs 等依赖可发现；未生成新运行包（`deploy-dry-run.log`）。
- ArchHFNL 使用当前系统 Qt 6.12、GCC、libpcap 1.11.0 及既有私有前缀 libserialport 0.1.2，组合构建、公开头严格编译和九页面验证 **9/9** 通过（`linux-build.log` / `linux-test.log`）。这与 CI 的 Qt 6.11.2 基线分开记录，不混称版本。
- 分仓发现多个 QObject 消费库各自生成 Pcap/SimGimbal 的元对象导致重复链接定义；HandleCore 改为在相应静态模块内唯一生成，Serial Config 导入目标全局可见。生产收发/重连/关闭实现保持。HandleCore Windows/Linux 全模块 CTest 均 **13/13**，含双消费库链接验证（`handle-final-test.log` / `linux-handle-test.log`）。TaskCore 默认核心独立构建及 CTest **2/2**（`TaskCore-test.log`）；只开启 PcapForms、不启用 GUI 的独立配置、严格头编译和 CTest **2/2** 也通过（`pcap-forms-test.log`）。
- 全部九仓当前提交的 Actions 已通过。 GitHub CI 使用 Qt 6.11.2；硬件官邸的 Windows 自托管入口需预装依赖并显式启用，本次为 skipped，Windows 本机验证已另行执行，未声称完成真实硬件联调。SimCard 初次 Windows CI 的失败位于 Qt 并行解包创建根目录，已为五个 Windows 托管工作流提前建目录，源码不变。对应运行：[SqafDevice](https://github.com/Lateef-ZHOU/SqafDevice/actions/runs/40338323783), [McztDevice](https://github.com/Lateef-ZHOU/McztDevice/actions/runs/40338331083), [SimGimbalDevice](https://github.com/Lateef-ZHOU/SimGimbalDevice/actions/runs/40339180665), [HfnlDevice](https://github.com/Lateef-ZHOU/HfnlDevice/actions/runs/40338400518), [LidarQDevice](https://github.com/Lateef-ZHOU/LidarQDevice/actions/runs/40338410755), [SimCardDevice](https://github.com/Lateef-ZHOU/SimCardDevice/actions/runs/40339188035), [FixedTask](https://github.com/Lateef-ZHOU/FixedTask/actions/runs/40339193459), [CycleTask](https://github.com/Lateef-ZHOU/CycleTask/actions/runs/40339201813), [SnakeTask](https://github.com/Lateef-ZHOU/SnakeTask/actions/runs/40339207031)。
- sim-ui 工作树保持干净，Docker 文件与交付包未改；本轮不推送主程序 master。


## 2026-10-26：官邸分仓前的创建与装配边界（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-26-residence-boundaries/`。本轮在 master 收尾，未创建官邸仓库，sim-ui/Docker 不变。

- 中央 DeviceQmlFactory、TaskQmlFactory 和 QMLDeviceHub 删除；具体 final 后端通过自己的 Qt 附加对象按 QML 页面唯一创建，精确类型绑定和 QObject parent 所有权保留。设备页直接使用 ModulePage，公共工作台迁入 UICore；七设备/三任务常驻、等宽标签、最小宽度和日志布局保持。
- 任务只接收 GMBDeviceBase/DAQDeviceBase 引用，取消设备页面映射；自己的运动速度、累积/停稳及保存设置启动时形成快照。预览只通过族查询安装姿态与行程，三个计划和独立协程保留。TaskCore 可选目标 DAQSaving、TaskSupport、TaskUI 默认关闭；核心/任务业务均不加载 Qt GUI/QML。虚拟卡尺寸收回自身配置，不再包含国耀协议头。国耀后续一个仓库提供两种设备。
- Windows Qt 6.11.2：主程序 Release /W4、CMake all_qmllint 零警告（`build-final.log` / `qmllint-final.log`，只保留旧 ChartCore 的 unused-import 提示）；30 个应用及可选界面头 /W4 /WX 单头编译通过（`headers.log`）。8 秒离屏冒烟 stderr SHA256 与既有基线一致，见 `smoke-result.json`。
- 生命周期和任务专项 **7/7**（`lifecycle-test.log`），真实 Direct3D11/QML 集成 **777/777**（`online2/results.json`）。覆盖重复附加查找不重复创建后端、类型拒收、先销毁任一设备页时撤单、唯一计划/预览/运行接线、任务参数独立于设备页、三任务编排/快照、真实采样/保存及图窗恢复。已查看任务页截图。首轮唯一失败是探针直接复制 QQmlListProperty 而非元素，已改成提取类型化列表后全量重跑；缺少 required plan 的负例保留预期 Qt 诊断。
- Windows 独立 UICore **1/1**、TaskSupport **2/2**、TaskUI **3/3**；后者另验证不引入主程序即可装配四个参考分区和唯一计划。谱保存/风廓线专项各 **1/1**。AcqSaver 和 BeamCompassItem 与迁移前源码归一化换行后逐字一致（`migration-audit.json`）；保存路径、格式、独立线程和退出不排空未变。
- ArchHFNL GCC / Qt 6.8.3：TaskCore 核心及 TaskSupport 独立构建、逐头编译，各 CTest **2/2**（`linux2.log`）；从公开远端新目录拉取 TaskCore，再构建可选任务业务同样 **2/2**（`linux-remote.log`）。这是无 GUI 后端验证，不宣称 Linux GPU 画质或实物硬件已验证。
- ChartCore 一并修正原有 QML 导入根属性名及 README；未改绘图运行代码。打包脚本新增 TaskUI 导入根，windeployqt dry-run 退出 0，并找到 UI、Charts、TaskUI 和 QtQuick.Dialogs（`deploy-scan.log`），未生成交付包。
- 用户已授权并完成三个依赖库推送：UICore `bc9f330`、ChartCore `2231827`、TaskCore `fbb085a`（包含 `5b33b3b` 功能提交及独立 CI 步骤修正）。主程序仍只本地提交；完整版本见模块说明。GitHub CI 已触发；UICore、ChartCore 的 Windows 作业通过，TaskCore Windows 及三库 Linux 作业在本轮结束记录时仍运行，未计为通过。链接： [TaskCore](https://github.com/Lateef-ZHOU/TaskCore/actions/runs/40334086608)、[UICore](https://github.com/Lateef-ZHOU/UICore/actions/runs/40333759031)、[ChartCore](https://github.com/Lateef-ZHOU/ChartCore/actions/runs/40333766172)。
- 取消全部本地源码覆盖，主程序从 HTTPS 拉取固定版本，Release、all_qmllint、8 秒离屏冒烟均通过（`remote-configure/build/lint.log`）。TaskCore 最后一个提交仅拆分 CI 失败判定步骤，更新该固定版本后再次配置、Release 构建及冒烟通过（`remote-final-configure/build.log`）；`remote-audit.json` 确认三库本地 HEAD、origin/master 与应用拉取版本一致，无非空源码覆盖。主程序仅本地提交。


## 2026-10-26：族组合 Device 与线程内处理闭包（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-26-device-composition/`。改动跨 DeviceCore、TaskCore 与 master 应用；HandleCore、sim-ui 和 Docker 交付未改。DeviceCore `5c63ec5`、TaskCore `be32451` 已获用户授权推送，应用 master 仅本地提交；完整固定提交见模块说明。

- Device 改为 final 可组合对象，显式接收 onStream/onConsume 回调；GMB/DAQ 族分别继承 QObject/QThread，组合持有唯一机制对象。删除 onCompleted 虚转发、DAQWorker、型号 QObject worker、sink_、moveToThread 和额外线程成员。具体 run 创建一份局部锚点和处理闭包，环形数据/写位置只归闭包；闭包不读写官邸主线程业务成员，只发结果信号。
- 保持先提交消费、后通知协程；处理线程退出后在本线程销毁闭包和锚点，主线程 wait 返回后清空消费回调，随后取消测试并销毁 Device。Device 停 Handle 后再 retiring/撤单/释放锁；构造失败及普通取消不另建状态链。族 QObject 的身份与页面 parent 继续用于会话目录、采样源和历史查询；QML 机制状态改从 backend.device 读取。
- Windows Qt 6.11.2：Release /W4 构建通过，生产编译无警告（release-final.log）；34 个应用生产头独立 /W4 /WX 编译通过（headers.log，最终重新执行 EXIT 0）。DeviceCore/TaskCore 公开头分别由各自独立构建验证；CTest 各 1/1、2/2 通过，后端配置没有加载 Qt GUI/QML。TaskCore 的 processing_contract 覆盖首帧、连续闭包状态、跨线程信号与停止后交付。
- 应用生命周期全部 7/7 通过（lifecycle-test-final.log，87.75 秒），覆盖旧完成消息/新看门狗、原型/重试、整组失败/取消保留成品、在途处理关停、构造失败、族验型、三个独立任务序列与设置快照。负编译分别按预期 C2512（缺少机制回调构造参数）和 C2259（MissingDecode）拒绝，不将任意编译失败算作通过。
- 实际 Direct3D11 集成 766/766（online-final/results.json），涵盖四种 DAQ 规格的 double 数据与持久四束处理环、QML 日志和任务装配、采样历史、平顶/隐藏恢复、保存格式。已查看本轮 Surface 截图。初轮失败是测试仍按旧继承关系找对象/屏蔽通知，以及会话名、虚拟历史查询仍取内层 Device 身份；修正对应访问后全量重跑通过，保留失败日志。
- CMake qmllint 最终无警告/错误（qmllint-final.log，仅 unused-import 信息）。首次检查发现已有模块导入根使用了不存在的 QT_QML_OUTPUT_DIRECTORY 目标属性，应用构建入口改用 Qt 实际的 QT_QML_MODULE_OUTPUT_DIRECTORY；未修改 UI/Chart 运行源码。最终主程序离屏存活 8 秒，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致。
- ArchHFNL GCC / Qt 6.8.3：上传本轮 DeviceCore/TaskCore 源码，在独立目录配置、逐头构建和 CTest，各 1/1、2/2 通过（linux.log）。这是后端库最低 Qt 版本验证，不宣称 Windows 主程序已在 Linux 构建；没有运行实物设备测试或增加退出保存排空。
- 发布后取消主程序的两项本地源码覆盖，从 HTTPS 远端拉取固定提交，Release 构建及 qmllint 均零警告，8 秒离屏冒烟再次匹配原基线（remote-configure/build/lint.log、smoke-result.json）。ArchHFNL 也在新目录从远端分别克隆两库，不使用源码覆盖，独立构建和 CTest 仍各 1/1、2/2 通过（linux-remote.log）。两个库工作树及远端提交一致；主程序不推送。


## 2026-10-26：五个公共库公开发布与远端接入（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-26-core-publish/`。已按用户授权创建并推送 Algorithm、DeviceCore、TaskCore、UICore、ChartCore 五个公开仓库，均为 MIT，版权署名 2026 周涛（ZHOU TAO）。各仓库本地位于 Documents 下同名目录。主程序本轮接入改动仅本地提交，未推送 master；HandleCore 固定提交、sim-ui 和 Docker 未改。

- 主程序由 FetchContent 从五个 HTTPS 仓库按完整提交拉取；统一版本声明见 `cmake/ModuleDependencies.cmake`，地址/版本见 [模块说明](../../modules/README.md)。删除原 `modules` 下源码副本，保留说明；测试、原型和部署扫描沿外部目标接入。各库可独立配置，复用已存在的上游目标，否则使用其固定依赖；不暗开 Handle 可选模块。
- ChartCore 从 UICore 目标的 QML 输出目录推导导入根，不再依赖相邻源码/构建目录。独立仓库增加 README、LICENSE、第三方依赖说明、公开头编译/契约或 QML 装配测试，以及 Windows/Linux CI。发布审计逐文件比较 **57 个生产文件**与原提交 `94ad6f8` 一致（只归一化 Git 换行）；运行实现未改。主程序已拉取版本与五仓 HEAD/origin/master 一致，无非空本地源码覆盖，五仓工作树干净（publication-audit.json）。
- Windows Qt 6.11.2：五库独立 Release 构建、CTest 均通过，UI 两库 qmllint 通过；主程序最终 Release /W4 及集成探针重建零编译/MSBuild 警告（app-build-final.log、integration-build-final.log）。最初复用旧构建目录时曾读到已迁走 shader 的旧依赖，重配置/更新生成依赖后的最终构建无此警告；保留首次日志，不将它算作零警告结果。
- 后端独立边界 **1/1**，未加载 GUI/QML；全部 **68 个生产头 /W4 /WX 单头编译** EXIT 0。应用/UI/Charts 的 CMake qmllint 均通过。实际 Direct3D11 集成 **766/766**，覆盖官邸、三任务、采样历史、消费/保存、2D/3D 与隐藏恢复；已查看本轮 Surface 截图。最终主程序存活 8 秒，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致。
- 调整过接入的风廓线、谱保存、Pelco-D 串口入口均重新配置/构建，CTest 各 **1/1**。windeployqt dry-run 退出 0，能够扫描外部 UI/Charts 与 QtQuick.Dialogs；未生成交付包。未重复执行完整生命周期 7 项、Surface 独立原型 114 项或实物设备测试，前轮记录保持独立。
- ArchHFNL 从公开远端新目录拉取三个后端库，GCC / Qt **6.8.3** 基线逐头编译和 CTest 各 **1/1** 通过（linux-logs）。五仓 GitHub Actions 在 Windows 2022 / Ubuntu 24.04、Qt **6.11.2** 共 **10/10** 成功；Linux 界面测试为无窗口组件装配，不宣称已验证 Linux GPU 画质或 ARM 实机。
- CI 首次 Windows 下载 Qt 时遇到 aqtinstall 3.3.0 不识别 Qt 6.11 新目录的问题，固定上游修复提交 `8c3695d4a4e1ceabf6a74dc6c79681656dc6b74b`；ChartCore 另显式选择 ShaderTools 附加模块。修正仅涉及 CI/固定依赖，未改运行源码；最终 CI 如下，失败/取消的早期运行不计作通过。

| 仓库 | 最终 CI |
|---|---|
| Algorithm | [Windows/Linux 通过](https://github.com/Lateef-ZHOU/Algorithm/actions/runs/40307333288) |
| DeviceCore | [Windows/Linux 通过](https://github.com/Lateef-ZHOU/DeviceCore/actions/runs/40307338906) |
| TaskCore | [Windows/Linux 通过](https://github.com/Lateef-ZHOU/TaskCore/actions/runs/40307352101) |
| UICore | [Windows/Linux 通过](https://github.com/Lateef-ZHOU/UICore/actions/runs/40307343783) |
| ChartCore | [Windows/Linux 通过](https://github.com/Lateef-ZHOU/ChartCore/actions/runs/40307751700) |


## 2026-10-26：公共模块与独立构建边界（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-26-module-split/`。master 本地实施，不推送；本轮建立仓内独立模块，未创建其余模块的外部 Git 仓库。HandleCore 固定版本、sim-ui/Docker 未动。

- 分离 Algorithm、DeviceCore、TaskCore、UICore、ChartCore 的源码及构建目标。DeviceCore 只依赖 HandleCore/Qt Core；TaskCore 定义族能力、协程/等待器与 DAQ 处理线程，不依赖应用保存或图表。三个任务页和协程留在应用。DAQ 绘图配置进入 ChartCore；单卡会话名由官邸交快照。AcqSaver 归应用 Acquisition，SimSpectrumGenerator 归虚拟卡，数学模型继续留在 Algorithm。
- 算法模型使用标准 system_clock::time_point，删除 QML 注册和 Device/RxTime 依赖。界面消费侧统一登记外来值；Qt 6 完整值类型由元对象系统识别，不重复声明 QMetaType 特化。DeviceCore 导出 QObject 元数据，由应用 QML_FOREIGN 登记；公共 QML 分属 Lidar.UI/Lidar.Charts，静态插件显式链接与导入，跨模块依赖供类型工具使用。
- `tests/module-boundaries` 在未加载 Qt GUI/QML 的独立配置中逐头编译后端模块，并运行契约探针，**1/1** 通过（core-build-final.log/core-test-final.log）。全部 **68 个生产头 /W4 /WX 单头编译**零诊断，EXIT 0（headers.log）。主程序最终 Release /W4 构建零编译/MSBuild 警告（build-final.log）；配置保留原有可选 Qt6TaskTree 缺失提示，不把它计作编译零警告。
- 生命周期/取消/三任务序列/所有权等 **7/7** 通过；补测调用者修改会话名不改变已启动协程的快照（lifecycle-test-final.log，89.05 秒）。Collector 与驻留 **2/2**，风廓线 **1/1**，保存格式与失败诊断 **1/1**；各自 configure/build/test 日志均保留。
- 实际 Direct3D11 集成 **766/766**（integration-results-final/results.json），覆盖各官邸、任务/状态/日志、QML 原生历史转交、虚拟采样、真实 worker 信号、2D/3D 绘图、隐藏恢复和销毁；已查看 Surface 与风羽截图。首轮唯一失败是测试仍向旧 Lidar 模块查找 Theme，修正为 Lidar.UI 后全量重跑通过；生产主题/状态逻辑未为测试改变。
- 独立 Surface 原型只接 Algorithm/UICore/ChartCore，**114/114**（rhi-results/results.json），保留布局、平顶、相机、SSAA、资源恢复验证。应用/UICore/ChartCore 的 CMake qmllint 配置均零警告/错误（lint-*-final.log；保留 unused-import 信息提示）。最终 8 秒离屏冒烟 stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致。
- Windows 打包脚本补上两处模块导入目录。windeployqt dry-run 能解析自有模块及 QtQuick.Dialogs 等间接依赖；未生成或替换交付包。未进行 Linux、实物硬件、长期运行或新仓库发布验证。


## 2026-10-26：删除 SoleOwner 封装（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-26-remove-sole-owner/`。本轮在 master 工作，仅本地提交，不推送。

- 删除 SoleOwner.h 及生产引用，AwaiterBase::Cell 和 RunAwaiter::Orders 直接以私有 const shared_ptr 持有，回调显式捕获 weak_ptr；默认及名单构造仍各自 make_shared，不新增包装类型、成员或分配。Collector/锁共享、一次性续体、取消、结果账本和消费保持。source-audit.json **4/4**，逐项替换对照确认生产变化仅这两份文件；完整差异见 production-diff.patch。
- 编译期确认 DAQ/GMB 等待器仍不可复制、移动或赋值。新增保留生产 Resumer 的寿命用例：等待器存活时持有结果，销毁后外部回调不延长结果寿命，迟到数据不被保留。沿既有 CTest `run_awaiter_handoffs` 回归单台成功/取消、原型移交、已完成输入复用、多卡部分拒收、空 Collector、异锁隔离、迟到完成和已完成帧消费，**1/1 通过，0.35 秒**（awaiter-test.log、awaiter-test-detail.log）。
- 设备专项 Release /W4 /WX 与主程序 Release /W4 增量构建均通过，零编译及 MSBuild 警告（device-build.log、release-build.log）；删除头文件触发 CMake 清单更新。配置保留已有可选 QmlAssetDownloaderPrivate 缺少 Qt6TaskTree 及 GuiPrivate 版本绑定提示，未屏蔽。
- **65 个生产头**分别 /W3 独立编译，零错误/警告，编译器 EXIT 0（headers.log、header-result.json）。外层首次严格匹配退出码行时因批处理尾随空格误判，随后直接按原始日志修正匹配并确认结果，未重跑编译或替换原始日志。CMake 配置 qmllint 零警告、基线一致（qmllint.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（smoke-result.json）。
- 更新维护停点、协作约束、技术说明、来源导航及测试说明，历史验证记录保持原时点口径。git diff --check 通过；未运行完整设备生命周期、三任务序列、Linux 或实物验证。等待器合并与异常诊断仍暂缓，HandleCore、sim-ui 和 Docker 交付未改。

## 2026-10-26：AcqSaver 保存边界整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-26-acq-saver/`。本轮在 master 工作，仅本地提交，不推送。

- 径向风与风廓线补齐建目录、打开、文本流写入及最终文件刷新检查，失败记录路径和诊断。径向风入口去掉 channels 顶层 const 并 move 交线程，写入端保持 const；删除仅内部调用一次的 dateText，原格式直接写在 Date 输出处。补齐直接依赖，纠正过期注释。source-audit.json **4/4**：生产修改仅 AcqSaver.h，功率谱写入实现保持，旧 dateText 删除，通道份额移动交接。
- 保存专项增加真实文本逐字节比对，覆盖字段顺序、6/4 位小数、NaN、高度、毫秒/秒级日期和平台换行；屏障验证径向风共享通道数组及来源修改/释放后的快照，风廓线来源释放后仍保留同一层数组并最终释放。两种文本产物各覆盖建目录、打开、短写、零写、写入失败、文本流内部刷新失败及后续文件刷新失败，共 **14 个故障场景**；保留已有 binary64、非法功率、共享缓冲与 IO 故障回归。不增加生产测试接口。
- 保存专项和既有风廓线专项均以 Release /W4 /WX 增量构建通过，零编译及 MSBuild 警告；保存探针首先包含 AcqSaver.h，同时验证该头自包含。CTest `spectrum_save` **1/1 通过，0.41 秒**，`wind_profile` **1/1 通过，0.05 秒**（save-build/test.log、wind-build/test.log 及对应 ctest-detail.log）。14 个故障场景包含在 spectrum_save 内，不是 14 个独立 CTest。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）；新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（smoke-result.json）。git diff --check 通过。
- 同步技术说明、测试说明和维护停点；文件格式、路径及独立 detached 保存方式保持，不增加退出排空或保存结果管理。未运行完整设备生命周期、三任务序列、全量单头、qmllint、Linux 或实物验证；具体型号、HandleCore、sim-ui 和 Docker 交付未改。

## 2026-10-26：DAQWorker 族约束与成员寿命整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-26-daq-worker-boundary/`。本轮在 master 工作，仅本地提交，不推送。

- DAQDevice 改为先声明 QThread、后声明独占处理器，使处理器在 QThread 对象之前析构。DAQWorker 仅以 std::derived_from 约束 Collector 的公开族归属；删除 optional/QDir/QString/GimbalModel 的无用直接包含，补 concepts。生产源码核对 **3/3**：除注释外，DAQDevice 仅成员顺序变化，DAQWorker 仅约束及包含变化，生产文件范围恰为这两个头；消费、quit/wait、取消与构造失败收尾保持（source-audit.json、production-diff.patch）。
- 新增独立编译单元 worker_contracts.cpp，首先且仅包含 DAQWorker 这个项目头。断言缺少原型/运行实例工厂的公开 DAQ 族类型可定义具体处理器，而完整采集约束仍拒绝；非本族及私有继承拒绝。处理器析构时新增弱观察断言：工作线程已结束，QThread 对象仍存活，主线程接管析构且 QObject 线程归属未迁回；现有屏障用例覆盖正常释放、在途消费和末端构造失败，不增加生产状态或接线。
- 设备专项 Release /W4 /WX 增量构建通过，新增编译期断言成立，零编译及 MSBuild 警告（device-build.log）。自动重配置保留 Qt 可选 QmlAssetDownloaderPrivate 缺少 Qt6TaskTree，以及 GuiPrivate 版本绑定的 CMake 提示，未屏蔽。CTest `daq_factory_ownership` **1/1 通过，0.37 秒**（device-test.log、ctest-detail.log），包含原有消费、取消、过期尝试及旧完成消息/新看门狗回归，运行输出仅 PASS。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）；8 秒离屏存活，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（smoke-result.json）。git diff --check 通过。
- 同步技术说明、维护停点与测试说明。未运行全量单头、qmllint、完整设备生命周期、三任务序列、Linux 或实物验证；具体型号、HandleCore、sim-ui 和 Docker 交付未改，不增加线程迁回或退出排空。

## 2026-10-26：DAQWorker 关停接管说明（用户定）

- 依据现有 DAQDevice 的 quit/wait 与预析构顺序，记录处理线程完全退出后由主线程直接清理、析构处理器的约定；不迁回 QObject 线程归属，不增加 finished 接线、run 重写或退出排空。核查现有处理器的成员与 Qt 线程文档，区分资源清理和线程归属。
- 本轮仅修改维护入口及说明，处理器存储方式、成员顺序、生产代码和测试均未改。git diff --check 通过；未运行构建、冒烟或运行时专项，不引用历史通过结果作为本轮验证。本地提交，不推送。

## 2026-10-25：DAQCollector 显式上下文构造（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-daq-explicit-context/`。本轮在 master 工作，仅本地提交，不推送。

- 去掉 DAQCollector 构造参数的默认值，派生构造必须显式交入 DAQContext，确实不需要时传 `{}`。现有生产派生构造与实际运行的测试 Collector 均已显式转交，无需改调用；仅声明接口用于 concept 检查的测试类型不实例化。具体型号静态工厂入口保持原状。
- collector_data_probe 增加非抽象、可正常析构的派生夹具，断言漏接上下文时默认化的默认构造被删除，显式传上下文或 `{}` 仍可构造。Collector 夹具 Release /W4 /WX 增量构建通过，断言全部成立，零编译及 MSBuild 警告（collector-build.log）；本轮未重跑已有 Collector 运行时测试。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（smoke-result.json）。
- source-audit.json **2/2**：生产改动仅 DAQCollector.h，去除注释后唯一差异为构造参数删除默认值；上下文存储、帧时间、重试与消费链保持。同步技术说明、测试说明和维护停点，git diff --check 通过。
- 未运行完整设备生命周期、三任务序列、单头、qmllint、Linux 或实物回归；HandleCore、sim-ui 和 Docker 交付未改。

## 2026-10-25：DAQCollector 对象身份与帧时间契约（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-daq-collector-boundary/`。本轮在 master 工作，仅本地提交，不推送。

- 删除 DAQCollector 本层四个重复的复制/移动禁令，沿用 Collector 基类约束；移除无直接使用的 chrono/QMetaType 包含，补齐 QByteArray/QString/RxTime 直接依赖。帧时间注释统一为型号按协议写入、未完成换帧时可更新、完成后冻结；makeSelf 保留不可变上下文但另建初始帧时间及收集区。
- 现有 collector_data_probe 的对象身份断言扩展到四种具体 DAQ 规格：非抽象且可正常析构，仍不可复制/移动构造及赋值，const 共享指针份额仍可复制/移动及赋值；三种云台复用同一身份断言并保留时钟访问检查。不以族基 protected 析构造成的失败冒充复制约束。
- Collector 夹具 Release /W4 /WX 增量构建通过，新增编译期断言全部成立，零编译及 MSBuild 警告（collector-build.log）。主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。本轮只编译夹具，未重跑已有 Collector 运行时测试。
- 新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（smoke-result.json）。source-audit.json **2/2**：生产改动仅此头文件，排除包含、注释和指定特殊成员删除后代码一致；采集上下文、重试及消费链未改。
- 同步技术说明、测试说明与维护停点。未改具体型号、HandleCore、sim-ui 或 Docker 交付；未重跑完整设备生命周期、三任务序列、单头、qmllint、Linux 或实物验证。

## 2026-10-25：GMBCollector 对象身份与时钟访问边界（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-gmb-identity/`。本轮在 master 工作，仅本地提交，不推送。

- 删除 GMBCollector 本层四个重复的复制/移动禁令，由 Collector 基类统一约束；Clock 移到已有 private 区，kMinHold 保持公开且值不变。纠正对象身份约束归属的注释，同步技术说明、测试说明和维护停点。
- 在现有 collector_data_probe 中补编译期断言：三种具体云台 Collector 非抽象且可正常析构，仍不可复制/移动构造及赋值；const 共享指针份额仍可复制/移动及赋值。Clock 在族基和具体类型上均不可公开访问，具体类型仍能公开读取 kMinHold。使用具体类型检查，避免 protected 族基析构导致的不可构造结果掩盖复制约束。
- Collector 夹具 Release /W4 /WX 增量构建通过，所有新增断言成立，零编译及 MSBuild 警告（collector-build.log）。主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。本轮只编译夹具，不重跑已有 Collector 运行时测试。
- 新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（smoke-result.json）。source-audit.json **4/4** 对照通过：除指定声明删除、Clock 放置和注释外，生产代码一致；没有新增成员，到位、驻留、makeSelf、重试及取消逻辑不变。
- 未改具体型号、DAQ、HandleCore、sim-ui 或 Docker 交付；未重跑完整设备生命周期、三任务序列、单头、qmllint、Linux 或实物验证。DAQ/GMB 空 Collector 日志继续暂缓。

## 2026-10-25：GMBCollector 驻留说明与边界验证（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-gmb-dwell/`。本轮在 master 工作，仅本地提交，不推送。

- GMBCollector 补齐 concepts 直接依赖，纠正驻留、停止回报与完成结果冻结的注释；GMBDevice 的相关说明及技术说明统一为“首次进圈后保留起点，中途出圈不重置，完成仍需新的圈内回报”。删除失效的“已知代价”引用，不改变已有判据。source-audit.json 两项对照通过：两个生产头除注释与 concepts 包含外代码一致，成员、makeSelf、首启、看门狗及取消链均未变；生产差异另存 production-diff.patch。
- 在现有 Collector 夹具新增独立 CTest `gmb_collector_dwell`，直接实例化生产 TypedGMBCollector，经公共 feed/settled/makeSelf 验证四项边界：进圈后重试重新计时、出圈再入圈保留起点、停止回报不自行完成、完成后圈内/圈外进料均不能改写实测值。使用真实单调钟及两段等待，不加生产时钟替身、测试接口或状态；这不是 Device 看门狗调度与 CAS 的完整回归。
- collector_data_probe 的 Release /W4 /WX 增量构建通过，零编译及 MSBuild 警告；自动重配置仍有既有 Qt6TaskTree 缺失导致的可选 QmlAssetDownloader 插件提示，未屏蔽（collector-build.log）。CTest **2/2**：原 Collector 数据与工厂测试 **0.02 秒**，新驻留边界测试 **4.22 秒**，合计 **4.24 秒**（collector-test.log）。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（smoke-result.json）。
- 同步测试说明、技术说明和维护停点；DAQ/GMB 空 Collector 日志继续暂缓。未改具体型号、任务协程、HandleCore、sim-ui 或 Docker 交付；未重跑完整设备生命周期、三任务序列、全量单头、qmllint、Linux 或实物验证。

## 2026-10-25：GMB 只读工厂与直接依赖整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-gmb-const-dependencies/`。本轮在 master 工作，仅本地提交，不推送。

- GMBDeviceBase 与 GMBDevice 的 collectorFor 同时补 const，保留既有 const makeMoveCollector 及具体型号实现。删除无用 QList/QUrl 包含，补齐 QMetaObject/QString 直接依赖；纠正族接口、只读原型、设备所有权、QML 页面归属和多卡任务的旧注释。
- 源码差异仅为两处 const、包含及注释（source-diff.patch）。安装标定、坐标换算、begin 验型、RxTime/位形按值投递、完成钩子及预析构顺序未改；未新增状态或转发层，未改具体型号、任务协程、HandleCore、sim-ui 或 Docker 交付。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与既有基线一致（smoke-result.json）。
- 本轮仅运行增量构建和离屏冒烟，未重跑专项、单头编译、qmllint、Linux 或实物验证。运行链路保持的依据是源码差异核查，不将冒烟视为收包、标定或关闭路径的专项验证。

## 2026-10-25：DAQ 只读工厂与测试会话整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-daq-const-session/`。本轮在 master 工作，仅本地提交，不推送。

- DAQDeviceBase 与 DAQDevice 的 collectorFor 同时补 const，调用方和静态原型工厂不变。单卡测试在循环前一次生成会话目录名，以 QString 替换原 sessionTime 局部值，各轮直接传入；不新增设备成员。删除 QMetaObject、GimbalModel.h 的无用直接包含及相关旧注释。
- 源码差异仅涉及上述三处及说明（source-diff.patch）；begin 验型/日志、onCompleted/onConsume、stopWorker → cancelTest → 父层预析构、构造失败兜底与绘图辅助接口未改。具体型号、任务编排、HandleCore、sim-ui 和 Docker 交付未改。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（smoke-result.json）。
- 按本轮小改范围，仅执行增量构建和离屏冒烟；未重跑专项、单头编译、qmllint、Linux 或实物验证。消费链与关闭顺序保持的结论来自源码差异核查，不将冒烟视为这些路径的运行验证。

## 2026-10-25：DAQ 静态工厂与处理器独占所有权（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-daq-factory-ownership/`。本轮在 master 工作，仅本地提交，不推送。

- DAQ 模板的 collectorFor 直接调用 CollectorT::createPrototype，删除三个型号实现与测试夹具中的 makeAcqCollector 虚转发。DAQCollectorLike 补静态原型入口和 shared_ptr<const C> 精确返回类型约束；原 feed 来源与 makeSelf 约束保留。
- DAQDevice 通过 const unique_ptr 独占处理器，官邸以 make_unique 创建并移交，worker 借出口不能复制或转移所有权。国耀模板在交出入参后从已接管对象借用具体处理器接线。未新增成员、转发层、QObject 所有者或共享寿命机制；处理器公开虚析构保留。
- 生命周期专项 /W4 /WX 增量构建通过，新增 CTest **daq_factory_ownership 1/1 通过，0.20 秒**。编译期覆盖缺少工厂、非静态工厂、可写/错误类型返回、参数不匹配与共享处理器移交拒绝；运行覆盖四种 DAQ 规格的原型类型/上下文/独立实例、独占移交后的弱观察失效、处理器只析构一次、在途处理先结束再清理、末端构造失败兜底。既有真实 Device/Handle/onConsume 链继续验证测试参数快照、主线程先消费后通知、旧完成不停止新看门狗、过期尝试不消费，以及整组失败/取消保留已完成帧。证据见 probe-build.log、daq-test.log 和 daq-test-details.log。
- 主程序 Release /W4 增量构建通过，主程序与专项均零编译及 MSBuild 警告。专项重配置保留已有 Qt6TaskTree 缺包和 GuiPrivate 版本绑定提示，未关闭提示。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致。
- source-audit.json **20/20**：DAQDevice 的非注释差异仅工厂调用、虚接口删除与处理器指针类型；消费、关闭、取消、线程及成员次序保持。DeviceBase、DeviceCoro、RunBase、处理算法、Collector 实现、保存、任务族/三个协程和 HandleCore 依赖声明未改；源码及测试中旧虚工厂引用清零。绘图辅助接口与空原型诊断按用户要求暂缓。
- 本轮未运行完整设备生命周期/三任务序列、单头编译、qmllint、在线图表、Linux 或实物回归；未修改 sim-ui、Docker 交付及 HandleCore。

## 2026-10-25：等待器完成汇总与份额交接（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-awaiter-handoffs/`。本轮在 master 工作，仅本地提交，不推送。

- allSettled 改名 allCompleted，仅检查本轮回填的份额是否全部非空；析构仍保留空项/settled 判断。HeldLock::await_resume 去掉 const 并移动交锁；单设备构造直接初始化基类、emplace 唯一账本项，不再经过 initializer_list。清理已删除定时等待器、弱引用立即失效和“全有全无”等旧注释，不新增生产状态、锁或转发层。
- source-audit.json **12/12**：去除注释后，DeviceCoro 的差异严格限定为上述三处及调用改名，析构判据、成功账本复制和异常处理保持；DeviceBase、RunBase、SoleOwner、DAQDevice、任务族/三个协程及 HandleCore 依赖声明未改。单项构造减少瞬时复制由源码核查确认，未以提交后引用数替代性能测量。
- 新增独立 CTest `run_awaiter_handoffs`，使用真实 Device/族 begin/Handle/worker 链，**1/1 通过，0.23 秒**（handoffs-test.log、handoffs-test-details.log）。具名 HeldLock 验证交出后不额外持有令牌；单设备路径覆盖原型提交后释放、成功/取消、结果与设备对应、重复取消和最终锁释放。测试专用计数器确认首帧回填不询问 settled，最后完成后只有析构各检查一次；生产 Collector 没有增加计数器或访问口。
- 同一入口回归新/已完成原型复用、两项输入的新旧四组合、部分拒收撤单、空 Collector、异令牌隔离、排队完成、迟到回调及已完成帧在整组失败/取消后仍消费。专项 /W4 /WX 增量构建零编译和 MSBuild 警告；自动重配置仍提示既有 Qt6TaskTree 缺包与 GuiPrivate 版本绑定，未关闭提示。
- 主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（smoke-result.json）。
- 本轮不运行完整设备生命周期/三任务序列、单头、qmllint、在线图表、Linux 或实物回归。等待器合并、成功账本复制和异常诊断仍暂缓；HandleCore、sim-ui 与 Docker 交付未改。

## 2026-10-25：Collector 轻量只读原型与独立运行实例（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-collector-prototypes/`。本轮在 master 工作，仅本地提交，不推送；HandleCore、固定依赖、sim-ui 和 Docker 交付不变。

- 四种 DAQ 规格和三种 GMB 型号的构造入口收为 private，静态 createPrototype 返回实际 const 对象的只读份额。DAQ 构造保留空数组，makeSelf 另建可写对象后 resize 备齐并清零收集区；GMB 重置内嵌观测。makeAcqCollector / makeMoveCollector 返回值收紧为 const，首启仍通过 makeSelf，完成仍以 const 交付，不增角色状态或类型。
- 静态源码核查 **38/38** 通过（source-audit.json）：原型构造/工厂不分配谱数组、makeSelf 只在新对象上分配、收集字段未增减；解析、完成判据、协议命令及时间规则保持。DeviceBase、DeviceCoro、DAQCollector、三个任务协程和 HandleCore 依赖声明逐字未改；RunBase 仅改说明。这里是源码依据，不冒充内存采样；未完成 constFrame 返回空不是容量证明。
- collector-data /W4 /WX 构建与 CTest **1/1** 通过（0.02 秒）。新增七种具体类型的私有构造/工厂返回类型/const 禁止进料检查，以及云台初始观测、DAQ 原型保留、不同尝试独立数组、重试新请求号与配置保持；既有数值、无效包、乱序/换帧、完成不再写入和隐式共享保活继续通过。首次测试构建发现新增 Sqaf 检查所需 libserialport 包含未接入，补齐测试入口的可选 Serial 模块后重新配置、构建及运行通过；该失败保留于 collector-build.log，最终结果见 collector-build-final.log。
- 生命周期专项 /W4 /WX 构建通过，CTest **5/5**（87.15 秒）：device_lifecycle 31.21 秒、task_sequences 55.38 秒、run_awaiter_null 0.09 秒、device_coro_contracts 0.22 秒、run_awaiter_reuse 0.23 秒。覆盖初启/重试、旧完成消息不停止新看门狗、取消、已完成卡在整组失败后继续消费及已完成原型复用。实际型号进料测试与受控工厂返回类型已适配。
- 主程序 Release /W4 增量构建和 sim_surface_probe /W4 构建通过，最终日志均零编译及 MSBuild 警告。独立原型的直接造 Collector 调用改为 createPrototype → makeSelf；本轮只编译该图表原型，未运行完整在线图表套件。
- **66/66** 生产头以 /W4 单头检查通过、零诊断；CMake 配置的 qmllint 退出 0，零 Warning/Error，三个既有 unused-imports Info 保持。新主程序离屏存活 **8 秒**，stderr SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，与基线一致。
- 收包微基准仅适配工厂入口并编译，原型创建移到计时外，当前计时包含 makeSelf 的完整运行区分配；本轮未执行性能测量，不更新历史性能数字。未连接实物或执行 Linux 回归；等待器合并和异常诊断仍暂缓。

## 2026-10-25：等待器移出原型与已完成输入复用（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-awaiter-reuse/`。本轮在 master 工作，仅本地提交，不推送。

- RunAwaiter 在 begin 调用前用 exchange 移出输入原型，账本只由完成回调填入本轮结果；原输入已完成时不再提前判齐或漏撤本次请求。删除 promise_type::locked，外层直接检查 held。RunOrder、析构撤单与 RunBase::settled 注释同步纠正；不新增生产状态、锁或转发层，等待器分层、成功结果复制、异常处理和取消链保持。
- 后续用户确认首启 makeSelf 保留：现有 begin 接收 shared_ptr<const Collector>，Device 必须另造独立可写收集区，不能在传入对象上进料。等待器仅在构造至 await_suspend 提交之间暂存输入，提交后不留原型；生产调用的两阶段在同一个 co_await 表达式内连续执行。已撤掉直接交接的待确认项并同步维护约束；此次确认只更新说明，生产源码和测试均未改变，未重复构建或测试。
- 新增 CTest `run_awaiter_reuse`，使用真实 Device/族 begin/Handle/worker 链，验证新/已完成输入取消后可立即重开、重复取消铃、两卡四种新旧输入组合、返回结果与本轮消费帧身份一致，以及旧输入启动后另一项拒收时的撤单。复用请求接管、空 Collector、迟到交付和已完成帧在整组失败/取消后仍消费的既有用例。CTest **1/1 通过，0.40 秒**（reuse-test.log、reuse-test-details.log）。
- 专项 /W4 /WX 与主程序 Release /W4 增量构建通过，零编译及 MSBuild 警告（probe-build.log、release-build.log）。自动重配置仍有既有 Qt6TaskTree 缺包与 GuiPrivate 版本绑定提示，未关闭提示。构建后补正 RunBase 的角色判定注释，source-audit.json 确认该头运行代码未变。
- 新主程序离屏存活 **8 秒**；stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（result.json）。
- 本轮未执行完整生命周期/三任务、全量单头、qmllint、Linux 或实物回归。具体任务编排、Device 首启与看门狗、HandleCore、sim-ui 和 Docker 交付未改。

## 2026-10-25：DeviceCoro 请求接管与等待契约（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-devicecoro-contracts/`。本轮在 master 工作，仅本地提交，不推送。

- promise 从按值保存在协程帧中的 LockRequest 移动接管设备名单与 holder；裸句柄构造改为 private；await_resume 仅移动返回结果。订正完成回调排队、取消后协程退出、在途弱引用提升保活及旧 Sleep 等注释。source-audit.json 的 4 项核对通过：除上述指定代码外生产逻辑一致，成功账本复制、异常处理、取消链及其他生产文件保持。
- 新增独立 CTest `device_coro_contracts`，使用真实 Device/族 begin/Handle/worker 链。验证请求内容被接管、名称保持、正常完成在 GUI 队列交付、完成消息到达前析构取消、迟到已完成帧仍消费且不二次恢复、重复取消铃、空名单及部分试锁失败回滚。重用空 Collector 拒收、先启动后拒收、异令牌隔离、两卡部分完成后的失败/取消用例。编译期检查外部不能裸句柄构造、默认构造或复制移动 DeviceCoro。CTest **1/1 通过，0.22 秒**（coro-test.log、coro-test-details.log）。
- 专项最终增量构建 /W4 /WX、主程序 Release /W4 增量构建均通过，零编译及 MSBuild 警告（probe-build-final.log、release-build.log）。首次专项自动重配置仍有既有 Qt6TaskTree 缺包与 GuiPrivate 版本绑定提示，未关闭提示（probe-build.log）。
- 新主程序离屏存活 **8 秒**；stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（result.json）。
- 本轮未执行完整生命周期/三任务、全量单头、qmllint、Linux 或实物回归。等待器合并和异常诊断已记入待办；HandleCore、具体任务编排、sim-ui 和 Docker 交付未改。

## 2026-10-25：空 Collector 拒收后的等待器收尾（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-null-collector/`。本轮在 master 工作，仅本地提交，不推送。

- RunAwaiter 析构将空 Collector 与未完成 Collector 一并交族 stop，继续用原锁验权；唯一行为变化是在 settled 前判空。RunBase 只调整注释：arm/ring 主线程同步调用、回调寿命及失效安全由安装者负责、makeSelf 正常返回非空独立新对象。未新增状态、锁或转发层，Device、具体型号、HandleCore 与固定依赖未改。source-audit.json 确认生产代码除上述判空外保持。
- 在既有生命周期夹具增加独立 CTest `run_awaiter_null`。通过真实 DAQ/GMB begin 验证单空请求、先启动后拒收、首项拒收不启动后项；均仅返回一次失败、释放锁且不消费未完成数据。异令牌场景保持原持有者的在途请求，原持有者仍可正常取消。重用既有两卡整组失败与普通取消用例，确认已完成卡仍消费一次。CTest **1/1 通过，0.11 秒**，详细输出仅两条 PASS（null-collector-test.log、null-collector-details.log）。
- 专项最终增量构建 /W4 /WX 零编译及 MSBuild 警告（probe-build-final.log）。首次测试代码用 initializer_list 给含引用成员的 RunOrder 列表赋值，触发 C2280；测试改为逐项构造后通过，生产类型和语义未因此调整。首次 CMake 重新配置保留既有可选 Qt6TaskTree 缺包及 GuiPrivate 版本绑定提示，未屏蔽提示（probe-build.log）。
- 主程序 Release /W4 **增量构建通过，零编译及 MSBuild 警告**（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（result.json）。
- 本轮未运行完整生命周期/三任务、全量单头、qmllint、Linux 或实物回归；sim-ui 和 Docker 交付保持。

## 2026-10-25：RunBase 锁身份与进料入口约束（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-runbase-contracts/`。本轮在 master 工作，仅本地提交，不推送。

- DeviceLock 显式删除对象复制、移动构造及两类赋值；shared_ptr 份额仍可共享。CollectorLike 用成员指针类型检查 feed 的声明来源，拒绝型号同名隐藏或重载，保留基类公共进料流程和 makeSelf 的既有检查，不增加状态或转发层。
- 修正看门狗重试不发送 buildStop、settled 不区分初始/收集中、完成帧跨线程只读及禁止复制不等于限定堆分配等注释；同步 DAQ/GMB 族注释、技术说明、协作约束和停点。source-audit.json 确认三个生产头除新增编译期约束和注释外代码一致，Device/Coro、具体型号、HandleCore 与固定依赖未改。
- 现有生命周期夹具补充编译期正反例：对象四项特殊成员被禁，共享指针可复制移动；正常继承及 using 引入 feed 可通过，同名隐藏、追加重载和非 Collector 类型被拒。全部生产 Collector 与工厂精确返回类型的原有断言保持。使用主程序包含参数及既有生成的 probe.moc，以 MSVC /Zs /W4 /WX 编译整份 probe.cpp 通过、零诊断（contracts-compile.log）。本轮不链接或运行该专项夹具。
- 主程序 Release /W4 **增量构建通过，零编译及 MSBuild 警告**（release-build.log）。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致（result.json）。
- 按本轮指定范围，未重跑全量单头、qmllint、完整生命周期/三任务、Linux 或实物验证；sim-ui 和 Docker 交付保持。

## 2026-10-25：启动准入失败日志与 makeSelf 注释（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-start-admission/`。本轮在 master 工作，仅本地提交，不推送。

- Device.start 按原判定顺序，在缺少 Collector、canEngage 不通过、已有运行请求时各记录一条拒绝日志并返回 false；未连接与占用不符共用文案，不二次读取连接状态。发送路径不增加日志，Handle 已报告的发送失败不重复记录；原返回值、状态更新、CAS 和看门狗策略保持。
- DeviceBase.h 与 RunBase.h 纠正 makeSelf 的 const、独立新对象和并发安全注释：只读不可变配置、避开正在写入的收集区、创建独立初始收集区是实现契约；CollectorLike 只检查 const 对象上的可调用性和返回类型，不证明函数体。同步技术说明、协作约束和维护停点；未改工厂实现或 concept。
- 日志源接口、connectionChanged 已接受的延迟边界、HandleCore 及其固定版本均未改；未增加状态或转发层，sim-ui 和 Docker 交付保持。
- 主程序 Release /W4 **增量构建通过，零编译及 MSBuild 警告**。新程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，与基线一致。
- 按本轮指定范围，只执行增量构建和冒烟，未重跑单头、qmllint、生命周期或三任务完整回归；未对新增日志分支做运行时专项验证。

## 2026-10-25：恢复断开通知统一收尾，记录迟到通知缺陷（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-queued-disconnect/`。本轮在 master 工作，仅本地提交，不推送；HandleCore、固定依赖、sim-ui 和 Docker 交付保持。

- Device 恢复 onConnectionChanged：收到 false 后撤当前运行、释放锁并通知持有者，再发 statusChanged；true 刷新状态。close 只同步停止 Handle，换参 open 同样通过旧连接的断开通知收尾，不加占用检查。预析构仍同步关闭、retiring、撤单及放锁；CAS、看门狗、消费与协程代码未改。
- 旧有无 run × 手动关闭/换参重连四组合验证通过，覆盖只持锁、占用中换参、通知后再启动新任务、看门狗重试及重复关闭。新有无看门狗两组合确定性复现已接受的缺陷：旧 false 留在队列中时重新连接并下单，处理通知会误撤新任务、释放新锁、停止看门狗并向新连接发停机命令。注释和待办明确记录，不声称已修复。
- 两卡取消/失败仍保留已完成帧；若 B 在 close 等待期间完成，A/B 的完成消息先于断开通知交付，整组可以成功。测试按恢复后的排队语义更新，锁名称测试也在通知处理后检查释放。首次新增复现断言因 RoutingCollector 默认无停机命令失败；夹具补齐 buildStop 后重新构建、完整回归通过，生产逻辑未因此加补丁。
- 主程序 Release clean-first /W4 构建零编译及 MSBuild 警告；生命周期夹具 /W4 /WX 构建零诊断。CTest **2/2**：device_lifecycle **32.03 秒**、task_sequences **55.46 秒**，包含三个独立任务、普通取消、已完成帧、预析构及旧完成消息不影响新看门狗的既有回归。
- 单头编译 **66/66**、零诊断；CMake 配置的 qmllint 退出 0、零 Warning/Error，与基线一致。新主程序离屏存活 **8 秒**，stderr SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865` 与基线一致。未连接实卡，未重跑 Linux 或在线图表套件。

## 2026-10-25：设备状态文案迁入 QML（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-status-qml/`。本轮在 master 工作，仅本地提交，不推送；HandleCore、固定依赖、sim-ui 和 Docker 交付保持。

- DeviceBase 删除 status() 和文案属性，现有 holder() 增加只读 Q_PROPERTY；isOpen/isLocked/holder 共用原 statusChanged，名称仍从 DeviceLock 读取。七个 QML 官邸将 status 转交改为 holder，CollectionTab 在提示绑定中生成占用/空闲/未连接文案，颜色和显示优先级不变，没有新增缓存或刷新计时器。
- source-audit.json 的 4 项检查通过：除移除文案函数、替换属性和注释外，DeviceBase/Device 模板的代码保持一致；TaskBase、DeviceCoro、DeviceLock 及依赖声明未改；七个官邸只替换该属性绑定。meta-audit.json 的 3 项检查通过：新生成的 Qt 元对象提供三个只读事实属性且共用原通知，holder 类型/读口正确，status 属性已移除。
- 生命周期锁名称断言改查实际占用和 holder 属性，原型元对象检查改查三个事实与旧文案接口不存在；既有真实标签的连接、占用、停止和断开提示用例保持。测试说明、技术说明、协作约束、停点和待办同步。
- 主程序 Release /W4 **增量构建零编译及 MSBuild 警告**；适配后的 device_lifecycle_probe /W4 /WX 和 sim_surface_probe /W4 也增量编译通过、零诊断。新主程序离屏存活 **8 秒**，stderr SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，与基线一致，仅既有字体目录提示。
- 按小改范围，本轮只编译两个专项夹具，不运行完整生命周期、任务序列或在线图表套件；不重跑单头、独立 qmllint、硬件或 Linux 验证。原型仍复用 2026-10-24-sim-card-extraction/sim-build。

## 2026-10-25：绘图参数接口归具体官邸（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-chart-parameters/`。本轮在 master 工作，仅本地提交，不推送；status、HandleCore、固定依赖、sim-ui 和 Docker 交付保持。

- DeviceBase 删除 chartParameters 纯虚声明及 QVariantMap 包含，不提供默认空实现。五个独立型号直接将现有参数函数声明为 Q_INVOKABLE；国耀模板保留共用生成逻辑，450×200 / 640×128 两个末端各提供必要的同名 Qt 入口。生产 QML 继续向自身精确类型后端调用，参数键、规格和图表接线不变。
- 原型组件装配通过具体对象的 Qt 元对象调用参数函数，入口缺失即明确失败，不恢复基类接口或增加型号参数缓存。生命周期夹具删除五个仅为旧契约存在的空实现；业务处理、收包、锁、取消和绘图运行代码未改。旧接口、说明和待办已同步，status 仍列为暂缓事项。
- source-meta-audit.json 的 **15 项核对**全部通过：六份型号参数生成函数体原样保留，国耀仅新增两处元对象适配；新构建生成的元对象记录中，七个具体后端各自具有公开且返回 QVariantMap 的 chartParameters，DeviceBase 中没有该方法。
- 主程序 Release /W4 **增量构建零编译及 MSBuild 警告**；适配后的 sim_surface_probe /W4 和 device_lifecycle_probe /W4 /WX 也增量编译通过、零诊断。主程序离屏存活 **8 秒**，stderr SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，与基线一致，仅既有字体目录提示。原型复用 2026-10-24-sim-card-extraction/sim-build，本轮只验证编译，不运行完整在线图表/生命周期/任务套件；也不重跑单头及独立 qmllint。

## 2026-10-25：Device 模板操作入口收为 protected（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-device-access/`。本轮在 master 工作，仅本地提交，不推送。

- open(params)、start、send、stop 收为 protected；close、isOpen、日志源及 DeviceBase 锁接口维持原访问级别。官邸和族层公开入口未改，没有新增生产转发函数；chartParameters/status 保持。删除无用 QThread 包含和 QQuickItem 前置声明，纠正收包线程、看门狗重试及发送入口的旧注释。
- source-audit.json 核对：排除访问标签、注释、两项无用声明及 open 的声明位置后，生产代码一致；open 函数体也原样保留。生命周期测试夹具只用 using 显式公开其需要的受控入口，不影响生产类型，不新增运行用例。
- 主程序 Release /W4 **增量构建通过，零编译及 MSBuild 警告**；现有 device_lifecycle_probe **/W4 /WX 编译通过，零诊断**，本轮不执行完整生命周期/任务套件。新主程序离屏存活 **8 秒**，stderr SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，与基线一致，仅既有字体目录提示。按本轮小改范围未重跑单头、独立 qmllint 或在线图表验证。
- 维护约束、技术说明和停点同步；绘图契约与状态文案的暂缓事项已记入待办。HandleCore、固定依赖版本、sim-ui 和 Docker 交付未改。

## 2026-10-25：占用者名称归还锁令牌（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-lock-holder/`。本轮仅修正 master 中的名称所有权；HandleCore、固定依赖版本、sim-ui 和 Docker 交付未改，仅本地提交，不推送。

- DeviceLock 构造时接收 holder，以 const QString 持有；DeviceBase 删除名称成员，tryLock 仅收锁，holder()/status() 从当前锁读取。协程造锁时交入名称。身份比较、取消铃、显式释放、收包 CAS 和关闭链不变；设备释放份额不清空仍存活令牌的名称。旧注释及维护约束已同步。
- 生命周期新增实际两台虚拟云台共享锁验证：创建后的输入草稿变化不影响名称，异令牌及空令牌不能替换占用，部分释放不影响另一台的名称，关闭后外部持有的令牌名称仍在，最后一份强引用释放后令牌销毁。既有取消、部分失败、旧完成消息与新看门狗等路径继续回归。设备生命周期 **1/1（32.06 秒）**、三种任务序列 **1/1（56.70 秒）**通过，专项 /W4 /WX 构建零诊断。
- 主程序 Release /W4 增量构建零编译及 MSBuild 警告；**66 个生产单头**独立编译零错误/警告；CMake 配置 qmllint 零警告、基线一致。新程序离屏存活 8 秒，stderr SHA256 保持 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，仅既有字体目录提示。主程序及生命周期实际使用公开固定依赖 `a53569c6af437b3c7ead4e8cb62be0ba28f06f61`，没有源码覆盖。
- sim-surface 原型的直接造锁与 tryLock 调用同步适配，本轮未重跑完整在线图表探针，也未新增硬件或 Linux 验证。

## 2026-10-25：发布回调工厂版本并升级远端固定依赖（用户定）

HandleCore 已推送 `a53569c6af437b3c7ead4e8cb62be0ba28f06f61` 至 GitHub master；应用唯一 HandleDependency.cmake 固定该完整提交。证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-handle-remote-update/`。本轮应用只更新依赖版本和说明，include/src、重连/取消/消费/关闭逻辑均未改。

- Windows 在 app-fresh 全新目录通过公开 HTTPS 地址拉取，无 FETCHCONTENT_SOURCE_DIR 覆盖；核对 origin、HEAD 与工作副本清洁状态。Qt 6.11.2 / MSVC 的主程序 Release /W4 构建零编译及 MSBuild 警告。**66 个生产单头**使用该新构建目录的编译参数和远端依赖头，零错误/警告；新目录的 CMake 配置 qmllint 零警告、基线一致。新程序离屏存活 8 秒，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，仅既有字体目录提示。
- Linux 在 ArchHFNL 全新用户缓存目录使用应用 HandleDependency.cmake 原样副本，开启四个可选模块，从同一 HTTPS 地址拉到同一固定提交，无源码覆盖。Qt 6.8.3 / GCC 16.2.1 下严格构建零诊断，消费入口 **1/1**通过；再以实际拉取的库运行全模块验证，**12/12（14.94 秒）**，严格构建零诊断。本轮不声称完整 master GUI 在 Linux 或 ARM 运行，不改系统服务。
- HandleCore 的 [GitHub Actions 40168445546](https://github.com/Lateef-ZHOU/HandleCore/actions/runs/40168445546) 中，Windows 2022 三个配置和 Ubuntu 24.04 六个配置，**9 个托管 job 均成功**；windows-full 因没有登记专用 runner 按条件跳过，不将跳过计作通过。Windows 全模块与新 Device 的生命周期/任务序列联调沿用紧邻上一轮同一库源码的验证，不重复记为本轮新执行。
- 库与应用按先发布库、再升级固定版本的顺序推送各自 master。sim-ui 保持 `37486f40c35e9cb7eb1cb3a6fe6bd19804f47478`，Docker 交付文件未改；后续仿真需求优先从届时最新 master 派生，本轮不回移。

## 2026-10-25：固定回调现场构造与上下游检查（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-callback-factories/`。主程序在 master 工作，sim-ui 与 Docker 交付未改；HandleCore 本地提交 `a53569c6af437b3c7ead4e8cb62be0ba28f06f61`，本轮两个仓库均不推送。

- Device 删除 dispatch_ 成员，私有静态 makeDispatch 类内声明、类外定义，构造时将回调直接交给 Handle。库的 Handle 同样删除固定 Sink 成员，每轮 connLoop 现场接收工厂产物；SimGimbal 将不再使用的 sink 参数移入定时器槽。没有增加逐次收包转发。
- source-audit.json 的 **15 项检查**通过：两层派发函数体在仅替换捕获名/成员限定后相同，Device 的 start/restart/close/teardown、Handle 的 start/send/stop 保持；库收包循环仅替换工厂调用，SimGimbal 仅增加 utility 头及 move 捕获。CAS、先消费后通知、重连与关闭逻辑未改，测试源码未改。
- 同时检查等待器、取消铃、完成回调、任务接线、绘图局部 lambda 及全部 Handle 模块。Resumer 的多路完成/取消、DeviceLock.ring 的重入保活、State.done 的重试份额、SimCard 的连接快照和异步交付均有实际生命周期职责，未机械移空或删除。串口/Pcap 的同步栈适配也不属于闲置成员副本。
- HandleCore 全模块独立验证：Windows x64 / MSVC 19.51 / Qt 6.11.2 **12/12（17.44 秒）**；Linux x86_64 / GCC 16.2.1 / Qt 6.8.3 **12/12（14.93 秒）**。两端严格警告构建零诊断，既有公共头独立编译随配置通过；使用受控收发及真实库枚举，不代表实物或 ARM 验证。Linux 使用用户缓存中的源码快照与工具，不改系统服务。
- 新 Device 与新 Handle 组合在独立 `build/callback-lifecycle` 目录显式设置本地源码覆盖，/W4 /WX 构建零诊断；设备生命周期 **1/1（31.75 秒）**、三个任务序列 **1/1（55.44 秒）**通过。覆盖旧完成消息不停止新看门狗、取消/整组失败保留已完成帧、在途回调与处理线程退出后清理等路径。
- 主程序普通 build 没有源码覆盖，仍实际检出公开固定提交 `904748b8b4053034308b7dca53880cca9eda3814`；未把未发布库提交写入远端依赖。Release /W4 clean-first 整编零编译/MSBuild 警告；**66 个生产单头** /W3 独立编译零错误/警告；CMake 配置 qmllint 零警告、基线一致。最新程序离屏存活 8 秒，stderr SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，仅既有字体目录提示。
- 维护入口、接口契约和回调清单已同步。后续发布库后再升级应用固定版本；本轮未改运行策略或新增状态位。

## 2026-10-25：主动关闭同步撤单，忽略迟到断开通知（用户定）

阶段记录：同日后续用户裁定已恢复断开通知统一收尾，现状与验证见本页顶部；此处保留当时的实现与验证依据。

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-25-device-close/`。本轮在 master 工作；HandleCore、固定依赖版本、sim-ui 与 Docker 交付未改。

- Device.close 同步等待 Handle 停止后，直接 teardown、dropLock、statusChanged；删除 onConnectionChanged 旧撤单槽。保留 true 刷新，false 不再触发业务或状态通知。加锁、首次启动和手动发送原有 canEngage 保持；不新增状态位，自动重连、看门狗、完成消费及预析构链不变。基类注释、技术说明与协作约束已同步。
- 生命周期专项使用实际 Handle 线程和 Qt 队列，屏障确保旧 false 尚未处理时已重连并启动新请求。旧有无运行 × 新有无看门狗四组合通过，检查同步撤单/释放锁、迟到通知不影响新任务、true 仍刷新、看门狗继续重试及重复关闭不重复完成。两卡关闭覆盖 B 未完成及关闭等待期间交出最后一帧两种情况：已完成帧仍消费，整组报告失败。
- 专项首次因测试夹具在关闭唤醒时仍交最后一帧而触发“未完成 B 不应消费”的错误断言。明确区分仅唤醒退出与交出最终帧后重跑，生产实现没有为此改变；最终生命周期 **1/1（31.72 秒）**通过。三个任务序列在首轮已 **1/1（55.46 秒）**通过，其后仅调整生命周期夹具及断言，未重复运行任务序列。专项 /W4 /WX 构建零诊断。
- 主程序 Release /W4 clean-first 整编零编译/MSBuild 警告；**66 个生产单头** /W3 独立编译零错误/警告。CMake 配置 qmllint 零警告、基线一致。最新程序离屏存活 8 秒，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，仅既有字体目录提示。
- 上述为 Windows 软件验证，未新增实物测试或退出保存排空；仅本地提交，不推送。

## 2026-10-24：HandleCore 公开发布与远端固定版本接入（用户定）

公开仓库：[Lateef-ZHOU/HandleCore](https://github.com/Lateef-ZHOU/HandleCore)，MIT，版权署名周涛（ZHOU TAO）。已推送 master，应用固定提交 `904748b8b4053034308b7dca53880cca9eda3814`。证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-handle-github/`。

- 发布前核对七个历史提交、62 个唯一文件内容，未发现凭据模式或二进制材料；源码仓库不包含外部 SDK、运行库或驱动。创建后 API 确认仓库公开、默认分支 master；远端 HEAD 与锁定版本一致。库仅修改发布说明及一处工作流注释，生产头、测试、依赖规则和验证脚本相对 `839e782` 不变；应用 include/src 和根 CMake 相对 `06b803c` 不变，见 source-audit.json。
- Windows 与 ArchHFNL 均通过 HTTPS 从公开仓库新克隆，不借用本地 HandleCore 工作目录，检出同一固定提交。Qt 6.8.3 下共用 `ci/verify.cmake` 的六组配置全部通过：core / serial / pcap / sim-gimbal / sim-card / all 分别 **5 / 7 / 7 / 7 / 6 / 12** 项，每个平台 44 次测试执行（包含组合间重复用例），严格警告构建零诊断。Windows 为 MSVC 19.51，Linux 为 GCC 16.2.1；详见两端日志和 test-summary.json。远端环境未找到 Ninja，改用已有 GNU Make 4.4.1，在新的 modules-make 目录重跑；未安装系统包或改服务。
- GitHub Actions [首次运行 40103384953](https://github.com/Lateef-ZHOU/HandleCore/actions/runs/40103384953) 整体成功：Windows 2022 的 Core/两个仿真配置、Ubuntu 24.04 的全部六配置，共 **9 个托管 job 成功**。未登记专用 Windows runner，windows-full 按条件跳过；Windows 串口/Pcap 的完整结果来自上述本机验证，不将跳过写成通过。工作流静态检查 actionlint 同时通过。
- Linux 另将应用当前 HandleDependency.cmake 原样用于全模块和 Core 两个全新消费目录，配置、严格构建及事件循环探针各 **1/1** 通过；Core 确认不启用任何可选模块。应用原 `tests/serial-protocol` 使用同一声明，全新拉取、构建及 **1/1（1.11 秒）**通过。三处实际检出均为远端固定提交，SOURCE_DIR 覆盖为空。本次未将只支持 MSVC 的主程序界面改成 Linux 构建入口，不声称全量 GUI 或 ARM 已验证。
- Windows 主程序在 app-fresh 全新目录自动拉取远端并完成 Release /W4 构建，零编译和 MSBuild 警告；现有 build 显式清除旧 LIDAR_HANDLE_CORE_REPOSITORY 缓存后也重新配置、构建通过。两处缓存、origin 和检出 HEAD 均确认使用 HTTPS 与固定提交，SOURCE_DIR 覆盖为空；不强行覆盖使用方显式指定的镜像地址。
- 主程序 **66 个生产单头**检查零错误/警告，CMake 配置 qmllint 零警告且与基线一致。全新 Release 程序离屏存活 8 秒，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`，仅有既有字体目录提示。配置保留既有可选 Qt/Vulkan 提示。
- 接入说明、维护入口、协作约束、技术说明与待办同步；库已公开推送，应用改动仅本地提交。重连、关闭、裁决、模块默认开关、实际设备与协程逻辑均未修改；sim-ui/Docker 交付未改，未新增退出排空或硬件验证声明。

## 2026-10-24：HandleCore 发布前整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-handle-release-prep/`。独立库提交 `0f0dc05e226c7f1826f2a6feb4294a60f71d0f14`。只改构建、说明与自动验证配置；库生产头和既有测试、应用 include/src 均与本轮基线一致。

- 库 README 改为模块、版本、接入及发布状态入口，详细契约与迁入验证移入 docs/reference.md；ci/verify.cmake 是本地和 Actions 的共用入口。Qt Core 支持下限明确为 6.8.3，Serial 检查实际头文件 >= 0.1.1，兼容不提供 ConfigVersion 的包；Pcap >= 1.10.0 保持。
- Windows x64 / MSVC 19.51、Linux x86_64 / GCC 16.2.1 均以 Qt 6.8.3 实跑 core / serial / pcap / sim-gimbal / sim-card / all，分别 **5/7/7/7/6/12 项通过**，每个平台合计 44 次测试执行（组合重复核心用例），严格警告构建无诊断。Linux 当前 Qt 6.12.0 全模块另通过 **12/12**。没有改系统 Qt、驱动、服务或 Docker。
- 依赖边界探针 5 项通过：无 ConfigVersion 的合法串口头接受，旧头和缺版本宏拒绝；Core、双仿真在串口/pkg-config 查找被设为立即失败时仍配置成功。入口最初遇到分号列表拆参和 Linux Qt 配套 ICU 缺失，修正脚本传参与工具依赖后重跑通过，不涉及运行代码。
- Actions 工作流经 actionlint 1.7.12 静态检查通过，所用 Actions 固定 SHA。托管 Windows 覆盖 Core 和两仿真，托管 Linux 六组，Windows 全模块需预置 Npcap 的 runner。未创建远端、未登记 runner，**没有 GitHub 实跑结果**；Linux 本轮实跑是 Arch，Ubuntu 托管环境待首跑确认。
- 应用公共 HandleDependency 只声明仓库及固定 SHA，Serial 开关移至四个真实消费入口。主程序、串口协议、生命周期、在线图表及新建 Core 消费探针五处实际检出均为同一 SHA、SOURCE_DIR 覆盖为空；Core 消费验证四个模块均 OFF。生命周期和在线图表本轮仅重新配置检查入口，未重复运行其功能测试。
- 主程序 Qt 6.11.2 Release /W4 增量构建无编译/MSBuild 警告；**66 个生产单头** /W3 独立编译零诊断；CMake 参数 qmllint 零警告、与基线一致。8 秒离屏存活，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。首次 Windows GUI 进程未强制 stderr，日志为空；补上测试环境 QT_FORCE_STDERR_LOGGING=1 后重跑，与原基线完全一致，没有修改程序或基线。
- 串口协议消费探针 /W4 /WX 构建通过，CTest **1/1（1.20 秒）**。各模块运行、重连、关闭、裁决及三个协程保持；sim-ui/Docker 交付未改。只本地提交，不创建远端或推送；仓库可见性、许可证、ARM 和实物验证仍待后续。

## 2026-10-24：虚拟采集计时与执行抽库（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-sim-card-extraction/`。独立库提交 `65df91e893f25048a4bdf2f8a9315beb3b1b4bbf`，应用主程序、生命周期与在线探针均核实 FetchContent 检出相同 SHA、无源码覆盖。Linux 固定版本消费入口使用同一份 HandleDependency.cmake，实际检出一致。

- 新增默认关闭的 Lidar::SimCard：主线程固定累积窗口/计时/取数，worker 调用强类型 Generator。应用新 SimSpectrumGenerator 保存输入类型及原 LiDAR 合成算法，LidarSimCardHandle 只做 Qt 信号和析构适配；删除原混合 SimCardHandle 头、输入元类型及 synthesisRequested 中转。合成器按值内嵌连接，构造/使用/销毁均在 worker，跨请求保留 RNG。原请求号、缺数据静默、取消/重试和同步关闭保持。
- source-audit.json 的 36 项检查通过：合成函数体、Command 布局与原文一致；Collector 除 include 外不变；HandleBase、Serial/Pcap/SimGimbal、Device/DAQ 基类、三协程、角度历史、风场源、反演与保存代码均保持。两端用 22dd484 的原合成函数对照当前实现，**81 组完整输出逐字节一致**，覆盖连续序列、种子切换、空输入与新连接。
- Windows x64 / MSVC 19.51 / Qt 6.11.2：Core + SimCard **6/6（15.01 秒）**，最终全部可选模块 **12/12（17.08 秒）**；Release /W4 /WX 无编译诊断，两个新公共头独立编译。使用不可复制、未登记 Qt 元类型的输入和不可复制合成器，检查线程归属、固定迟到窗口、状态持续、缺数据、空结果、同源拒收、旧 Stop、重新连接、在途析构等待及 40 次立即关闭。
- Linux x86_64 / GCC 16.2.1 / Qt 6.12.0：Core + SimCard **6/6（15.71 秒）**、最终全部模块 **12/12（15.18 秒）**、关闭可选模块后 Core **5/5（5.51 秒）**，严格警告构建通过。固定提交 FetchContent 消费 **1/1（7.28 秒）**；ldd 确认 SimCard 探针只有 Qt Core 模块。只使用用户缓存目录，未改系统库/服务/Docker；这里验证库及实际合成算法，不宣称完整 master GUI 已在 Linux 运行。
- 主程序 Release /W4 无编译及 MSBuild 警告；**66 个生产头**分别 /W3 编译零诊断；CMake 参数 qmllint 零警告/错误、基线一致。8 秒离屏存活，stderr SHA256 保持 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。既有可选 Qt/Vulkan 配置提示保持。
- 设备生命周期 **31.84 秒**、三种任务序列 **55.46 秒**通过，/W4 /WX 构建零诊断；Direct3D11 在线探针 **766/766**、连续采集 **5 帧**，构建无警告。覆盖 QML 历史查询、真实合成/Collector、旧结果拒绝、图表及取消/销毁。
- 首轮编译发现三项迁移问题：MSVC 对模板 override 的顶层 const 诊断，已对齐基类签名；GCC 对探针 Qt 空数组哨兵的告警，测试读取改为有长度检查的只读迭代器；协议模板最初只允许 Command，旧探针合法构造请求号结果头因此失败，恢复明确的 quint64 头类型并补测试，线格式未变。最终两端和应用验证全部通过。Linux 临时消费仓库更新时曾未更新可达分支，补齐临时 Git 引用后固定 SHA 检出通过；不是生产 FetchContent 或运行行为修改。
- 接口、所有权、仿真说明、测试及待办同步。未增加阻塞取数、超时封装、保存排空、退出状态或通用仿真基类。ARM 与实物未验证；sim-ui/Docker 交付未改，两个仓库只本地提交，不推送。

## 2026-10-24：虚拟云台可选模块抽库（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-sim-gimbal-extraction/`。独立库提交 `b717e955bc57982953eee339808050ff9c377890`，应用统一固定此版本；主程序、生命周期与全新在线探针均核实 `_deps` 的 HEAD 一致且无源码覆盖。Linux 另使用应用同一份 HandleDependency.cmake 验证 FetchContent 消费。

- 可选 `Lidar::SimGimbal` 迁入 Handle、内部 POD 协议和两轴运动模型；模型以两轴角度值替代 PanTiltModel，标准库独立可编译，Handle 只需 Qt Core。应用删除两个旧头，不留转发接口；型号默认值/行程/世界坐标及 Collector 留应用。库补齐非法连接、命令及直接模型输入约束。
- Windows x64 / MSVC 19.51 / Qt 6.11.2：独立 Release /W4 /WX 零诊断，Core + SimGimbal **7/7（8.05 秒）**；全部可选模块组合 **11/11（9.55 秒）**。三份新增公共头分别编译。覆盖运动跨窗、半圈、独立速度、零速度、到位/停机/改目标、非法输入不改状态、收发线程/RxTime、同参调速不重连、重新连接、回调期间析构等待及 40 次打开期间停止。
- Linux x86_64 / GCC 16.2.1 / Qt 6.12.0：严格警告构建零诊断，Core + SimGimbal **7/7（5.68 秒）**；提交后的固定版本复验 **7/7（5.66 秒）**；全部模块 **11/11（8.06 秒）**，全部模块关闭后 Core **5/5（5.56 秒）**。FetchContent 固定提交消费构建和生产收发测试 **1/1（0.10 秒）**，实际检出与应用一致。ldd 确认虚拟云台仅依赖 Qt Core，独立运动探针没有 Qt 依赖。远端仅用户缓存目录，未改系统/服务/Docker。
- 主程序 Release /W4 零编译及 MSBuild 警告；**65 个生产头**分别 /W3 编译零诊断；CMake 参数 qmllint 零警告/错误，基线一致。8 秒离屏存活，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。配置中的既有可选 Qt/Vulkan 提示未屏蔽。
- 设备生命周期 **30.76 秒**、三个任务序列 **55.52 秒**通过，构建 /W4 /WX 零诊断。全新构建的 Direct3D11 在线探针 **766/766**，连续采集取得 5 帧，构建无警告，运行 stderr 仅 PASS；覆盖 QML 速度同步、数据/图表、任务和取消、页面销毁等既有生产路径。
- source-audit.json 确认 HandleBase、Serial/Pcap、SimCardHandle/SimCardDevice、Device/协程/任务源码保持。收发、正常运动与同步关闭机制未改；POD 仅进程内使用，不声称网络字节序兼容。ARM 未验证，sim-ui/Docker 交付未改，两个仓库只本地提交，不推送。

## 2026-10-24：Pcap 可选模块抽库与主线程发送（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-pcap-extraction/`。独立库提交 `d3dbb9527c0ca25bb1c1f12a1559cef702edd1f5`；主程序、生命周期、在线图表和串口协议入口均核实 FetchContent 实际检出该提交，SOURCE_DIR 覆盖为空。Linux 固定提交消费探针使用同一个应用 HandleDependency.cmake。

- HandleCore 新增默认关闭的 `Lidar::Pcap`，迁入 PcapHandle、协议和 Windows/Linux 网卡枚举；应用仅保留 `PcapForm.h` 默认值、下标快照、输入校验及构参，四台网口设备接线更新，原协议/句柄文件删除。库 CMake 按模块要求 libpcap >= 1.10.0；Windows 检查实际 wpcap.dll 内 libpcap 版本、按架构选导入库，应用删除 NPCap::wpcap/Packet 直接依赖。
- 单个 pcap_t，worker 收包；所有实际发送归所属主线程，主动 send 同步返回结果，ARP 应答及学习后补发深拷贝排队、弱持原连接，失效即丢弃。source-audit.json 确认 RX/TX 裁决去注释后的代码一致，HandleBase、Serial、Device/DAQ/GMB、等待器及三个任务协程源码未改。打开、配置、激活、过滤器失败补细节日志，不改变首次失败退出/后续失败重连及 stop 等待策略。
- Windows x64 / MSVC / Qt 6.11.2 / Npcap 1.86（libpcap 1.10.6）：库 Release /W4 /WX 零诊断，CTest **9/9（9.34 秒）**。新增受控测试覆盖主线程发送、ARP 请求/学习/最新报文补发、旧回包跨停止/自动重连/析构的丢弃、发送失败、原始 RxTime、截断包、打开各步骤失败释放及等待在途回调；另真正链接 Npcap、枚举 1 个以太网接口并离线执行 BPF，未打开实物网卡。
- Linux x86_64 / GCC 16.2.1 / Qt 6.12.0 / libpcap 1.11.0：同一代码严格警告构建零诊断，CTest **9/9（7.87 秒）**，真实库枚举 6 个以太网接口、离线 BPF 通过；三个新增公共头均独立编译。固定提交 FetchContent 消费构建和运行通过，ldd 的 Qt 模块仅 Qt Core。libpcap 1.9.1 的测试 pkg-config 元数据按预期被 CMake 拒绝；关闭 Pcap/Serial 后核心独立构建和 **5/5（5.49 秒）**通过。远端只使用用户缓存目录，没有改系统包、服务或 Docker。
- GCC 优化构建暴露旧 UDP bodyView/bodyLen 经 Qt 空数组哨兵读取的边界告警；读口增加短帧保护，使用只读迭代器读取长度和返回视图，两端通过。未扩展报文形式。初次 Windows 配置/链接分别发现 DLL 路径分隔符和 SDK 默认 Lib 误选 x86 的问题，已在发现规则中修复，最终版本检查和 x64 构建通过。
- 主程序 Release /W4 零编译及 MSBuild 警告；**67 个生产单头** /W3 零诊断；qmllint 零警告、零错误，与基线一致。8 秒离屏存活，stderr SHA256 仍为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。配置保留既有可选 Qt/Vulkan 提示。
- 设备生命周期 **31.19 秒**、三个任务序列 **55.49 秒**全部通过，构建 /W4 /WX 零诊断；全新构建的 Direct3D11 在线探针 **766/766** 通过，构建零诊断。串口协议消费入口在 Pcap=OFF 下仍检出同一提交，严格构建及 **1/1（1.15 秒）**通过，未引入 Pcap 驱动依赖。
- 文档及待办状态已同步，VLAN/其他链路头/IP 选项与分片保持暂缓。以上覆盖受控 I/O、实际库枚举和离线协议，并非实物断连恢复、单句柄驱动并发或 ARM 验证。sim-ui 和 Docker 交付未改；两个仓库仅本地提交，不推送。

## 2026-10-24：通用串口抽库与 Pelco-D 多帧交付（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-serial-extraction/`。独立库提交 `3a63fbdbe0bde1f71cd28d578fad40aced6b109b`，主程序、生命周期、在线绘图及协议探针均已核对实际 FetchContent 检出与此一致，没有 SOURCE_DIR 覆盖。

- HandleCore 增加可选 `Lidar::Serial`，通用 SerialHandle 实现连接和串口 I/O，onRX/onTX 保持纯虚；参数及端口枚举归 SerialPort。PelcoDHandle/PelcoDProtocol 留在主程序，删除原项目混合串口文件与旧引用。帧窗口按值随连接重建，一次进料立即交完全部完整帧；保留帧头读取块的 RxTime。source-audit.json 核实 HandleBase 原文、PelcoFrame 和型号命令词汇实现未变，Device/GMB 及其他 Handle 的运行代码未变。重连、关闭、单帧裁决链保持。
- Windows/MSVC/Qt 6.11.2：库 /W4 /WX 构建零诊断，CTest **7/7（9.12 秒）**；生产 Pelco-D 协议探针 **1/1（1.14 秒）**。覆盖纯虚约束、参数、短写及错误、两个写入来源互斥、回调退出后停止、打开失败清理和重连状态重建。
- ArchHFNL x86_64 Linux/GCC 16.2.1/Qt 6.12.0：库与生产 Pelco-D 使用同一源码，严格警告构建零诊断；库 **7/7（6.74 秒）**，最终锁定版本协议探针 **1/1（1.12 秒）**。主机缺 libserialport，官方 0.1.2 源码仅编译安装到用户缓存前缀，没有改变系统库或 Docker；上游构建存在包版本宏重定义警告，实际链接枚举报告 0.1.1，消费端 C++ 构建无警告。真实链接探针只枚举端口，不打开实物。
- 两端协议专项检查 **8192 种两帧分片组合**、噪声与错误校验重同步、半帧后跟多帧、单次读取两帧及连续千帧。测试以 C API 替身驱动生产 Handle → SerialConn → 成帧器 → 裁决 → 回调链，不增加生产测试接口；重连不拼接旧半帧。Windows 首轮协议入口配置因依赖子目录的 Qt 导入目标不可见而失败，入口显式查找自己的 Qt Core 后两端通过。
- 主程序 Release /W4 零编译及 MSBuild 警告；**68 个生产单头** /W3 零诊断；qmllint 零警告零错误，保留三个既有 unused-imports Info，基线一致。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。配置保留既有可选 Qt/Vulkan 提示。
- device-lifecycle /W4 /WX 构建零诊断；生命周期 **30.80 秒**、三个任务序列 **55.45 秒**均通过。全新构建目录的 Direct3D11 在线探针 **766/766** 通过，构建零诊断；取消、消费、任务与页面回归保持。
- 文档已同步。本轮不代表 ARM、实物串口收发或 USB 拔插验证；sim-ui 与 Docker 交付未改。两个仓库仅本地提交，未发布远端、未推送。

## 2026-10-24：Handle 基类迁入本地独立仓库（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-handle-repository/`。接入、独立测试和升级方式见 [Handle 依赖](handle-dependency.md)。

- 本地库 `C:/Users/lateef_zhou/Documents/HandleCore`，首个提交 `78c0069d828104a1458e327f361a4372bb6027ac`。基类来自应用 `8f792a8`；source-audit.json 核实基类及四个测试/构建文件的 Git 内容逐字节一致。库根 CMake 仅改为本库目录，提供 C++20 / Qt Core 接口目标。未建立远端或推送。
- 主程序通过 `cmake/HandleDependency.cmake` 固定完整 SHA，相关设备生命周期及在线图表入口共用声明。实际 `_deps` 检出 HEAD 与版本声明一致，未使用 SOURCE_DIR 覆盖。原应用基类、库构建入口及独立测试副本已删除，DeviceBase 和四个 Handle 的代码差异仅 include 路径。重连、关闭、裁决、子类运行代码、对象所有权和三个任务协程保持。
- Windows/MSVC/Qt 6.11.2 独立 Release /W4 /WX 零诊断，CTest **5/5（7.87 秒）**；ArchHFNL x86_64 Linux GCC 16.2.1 / Qt 6.12.0 / Unix Makefiles 严格警告构建无诊断，CTest **5/5（5.45 秒）**，ldd 的 Qt 模块仅 Qt Core。没有更改远端工具链或 Docker，不作为 ARM/实物验证。
- 主程序 Release /W4 零编译及 MSBuild 警告；本仓库 **68 个单头** /W3 零诊断，迁出的基类由独立库先行包含编译。qmllint 零警告零错误，保留三个既有 unused-imports Info、基线一致；8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。配置仍有既有可选 Vulkan/Qt6TaskTree/QmlAssetDownloaderPrivate 提示，未屏蔽。
- device-lifecycle /W4 /WX 零诊断；生命周期 **30.81 秒**、任务序列 **55.42 秒**均通过，包含回调退出、取消/重试、旧完成消息和已完成帧消费。在线 Direct3D11 探针 **766/766** 通过。首次复用旧临时构建目录出现 MSB8028 中间路径冲突提示，随后在全新 `sim-surface-clean-build` 检出锁定提交，/W4 构建零编译及 MSBuild 警告，再次 **766/766** 通过；结果在 `sim-surface-clean`。未更改测试断言或生产逻辑。
- 双平台复用边界已写入库 README/AGENTS 与本项目约束：Handle 按传输和协议组织，Linux 桥接器和 Windows 官邸共用；仅真实系统 API/驱动差异做适配。子类迁移、ARM 与实物适配后续进行，sim-ui 分支及 Docker 交付未改。

## 2026-10-24：Handle 抽库前的 Qt Core 基类整理（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-handle-core/`。当时入口为 `cmake/HandleCore`（后续已迁出）；现行接入与独立验证命令见 [Handle 依赖](handle-dependency.md)。

- HandleBase 直接 using 标准库 RxTime，不再引入应用的 Qt/QML 登记头；补齐 chrono/utility。HandleParameters 约束已有默认构造、const 赋值和条件比较，不强加复制构造、赋值返回引用或完整相等关系。清理项目业务化及与实际连接通知不符的旧注释。
- cmake/HandleCore 提供头文件目标 Lidar::HandleCore，主程序和独立测试都直接使用同一生产头。source-audit.json 对照本轮起点 3f8f5b2，排除声明/头文件/注释后运行代码 token 完全一致；全部传输子类无修改。重连、关闭、裁决接口、所有权与信号行为保持。
- Windows/MSVC/Qt 6.11.2 独立构建 /W4 /WX 零诊断，CTest **5/5**（7.16 秒）：Qt Core 信号交付、收发裁决、参数及接收时间、重复关闭、打开/回调期间关闭、首连失败与后续重连；四种非法参数按约束拒绝编译。工程链接项只有 Qt6Core/Qt6Cored，不依赖 Qt Test、QML、Gui、具体设备或驱动。首轮负编译检查因 MSVC 输出编码导致诊断名称匹配失败，测试脚本固定诊断语言与 UTF-8 后通过，未放宽生产约束。
- ArchHFNL x86_64 Linux 使用主机现有 **Qt 6.12.0、GCC 16.2.1、Unix Makefiles**，只上传核心头与两个构建/测试目录，在独立缓存目录配置；构建零警告，CTest **5/5**（5.51 秒），ldd 的 Qt 模块只有 libQt6Core。没有安装或更改远端工具链，没有改 Docker 交付；此结果不作为 ARM 验证。
- 主程序 Release /W4 构建零编译及 MSBuild 警告；69 个生产单头 /W3 零诊断；CMake 参数 qmllint 零警告零错误、基线一致。8 秒离屏冒烟存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。配置时仍有既有的可选 Vulkan 头及 Qt6TaskTree/QmlAssetDownloaderPrivate 缺失提示，未修改安装环境或屏蔽提示。
- 既有 device-lifecycle /W4 /WX 重编零诊断，生命周期 **30.75 秒**、任务序列 **55.36 秒**均通过。未修改既有测试断言，未连接实物设备，未重复未涉及的绘图及文件格式专项。独立仓库尚未建立，未推送。

## 2026-10-24：撤单发送检查交给 Handle（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-teardown-send/`。

- teardown 删除 isOpen 预判，无条件尝试发送 buildStop 命令，忽略发送结果后仍以空结果通知等待者。Device.send 保留 canEngage，统一准入拒绝文案，实际发送失败仅由 Handle 报告；没有新增静默模式或状态缓存。source-audit.json 确认运行槽操作、Handle、DAQ 处理线程、等待器、三个协程及保存实现均未改。
- 主程序 Release 完整重建 /W4 零警告、零错误；69 个生产单头 /W3 零诊断。CMake 参数 qmllint 零警告、零错误，保留三个计划页既有 unused-imports Info。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 构建零诊断，生命周期 **30.97 秒**、三种任务序列 **55.87 秒**全部通过。新增在线发送失败、先关闭连接、预析构先停 Handle 三种撤单场景，确认失败日志与空结果回调各一次；重复停止、排队中的断开通知和后续析构不再重复处理。普通命令的离线/占用准入仍拒绝且仅记录一次。测试传输补齐空连接及模拟发送失败的报告，与真实 Handle 的契约对齐。
- 已同步 sim-surface 既有日志断言的新文案和增量计数，本轮没有运行该 3D 在线探针，不把源码同步算作运行验证；未连接真实硬件，未重复未改动的文件格式及纯虚钩子负向编译专项。

## 2026-10-24：同步关闭入口归线程源（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-24-thread-source-stop/`。

- Device 预析构直接调用 Handle.stop，删除 stopReceiving；所属线程检查移入 Handle，保留禁止自等待及 wait 结果检查。虚拟卡删除 connBreak 重复检查，停止钩子的线程注释统一为所属线程。DAQ 仍以 stopWorker 关闭本层处理线程，再 cancelTest，最后接续 Device；没有新增并行关停链或状态位。source-audit.json 核对运行槽操作、等待器、三种任务协程和保存实现未改。
- Release /W4 完整重建通过，注释收尾后的增量重编同样零警告、零错误；69 个生产单头 /W3 零诊断。按 CMake 参数运行 qmllint 零警告、零错误，仅三个计划页既有 unused-imports Info。真程序离屏存活 8 秒，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 构建零诊断，生命周期 **30.98 秒**、三种任务序列 **55.79 秒**全部通过。新增独立 Handle 的在途回调屏障、空闲/重复关闭与三轮重连，以及两个隔离子进程验证外线程关闭和收包线程自等待均在源头拒绝。原有 DAQ worker 先停后撤单、构造失败关停、旧完成消息不影响新看门狗、取消/失败保留已完成帧等检查保持通过。
- 首轮新增负向夹具因 lambda 在本对象初始化时引用自身而被 MSVC 拒绝；改为启动线程前绑定夹具指针后重新构建并完整通过，未为测试放宽生产线程约束。失败日志保留，最终结果采用 lifecycle-build-final.txt 与 lifecycle-test.txt。
- 本轮未连接真实硬件，未重复未改动的 3D 在线、文件格式及纯虚钩子负向编译专项；没有更改退出排空与独立保存线程策略。

## 2026-10-23：Device 完成消息按运行槽停表（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-watchdog-run-slot/`。

- 删除 watchdogState_ 及启动、重试、撤单时的赋值/清理。主线程完成消息只在 run_ 为空时停看门狗，捕获的 st 仍先交 onCompleted、后通知等待者。source-audit.json 确认生产仅改 DeviceBase.h，原有 store、exchange 和三处 CAS 逐行保持，取消与消费接口未改。
- Release 完整重建 /W4 零警告、零错误；69 个生产单头 /W3 零诊断；按 CMake 参数运行 qmllint 零警告、零错误，仅三个计划页既有 unused-imports Info。真程序离屏存活 8 秒，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。单头工具实际报告 EXIT 0，外层日志检查首次未容忍行尾空白而误报，修正匹配后核对同份编译日志通过。
- device-lifecycle /W4 /WX 构建零诊断，生命周期测试 **31.43 秒**、三种任务序列 **55.44 秒**全部通过。旧完成消息测试覆盖有/无看门狗 × 直接启动/先取消再启动四组合；新增两帧完成消息排队、首条完成回调启动第三次采集的场景，后续旧消息仍保留新表且重试发生，两个已完成帧各消费一次。既有超时替换作废帧、取消/整组失败保留完成帧、销毁与锁回收回归保持。缺少 onStream/decodeStream 的两项负向编译均仅因对应抽象类型 C2259 按预期失败。
- Direct3D11 集成回归 **766/766**。初次复用的探针构建目录有 7 条 MSB8028 共享中间文件警告；不改生产代码、不删除旧缓存，改用证据目录下独立 online-build 配置重建后零诊断，最终 online-final 再次 766/766。stderr 除既有故意漏传 planPage 的负向创建提示外均为 PASS；主程序冒烟无该提示。没有连接真实硬件，也未重新运行未改动的独立文件格式专项。

## 2026-10-23：原生页面继承与末端业务组合（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-native-page-hierarchy/`。

- ModulePage 统一左侧 TabPane、右侧收缩栏与末尾日志，直接接原生 Page/Section 实例；DeviceModule 只保留设备身份，GMB/DAQ 组织公共控制位置，具体内容由官邸确定。新增 TaskModule 提供公共草稿、设备选取、落盘与运行分区；三个官邸各自创建唯一 planPage，预览和运行直接引用它。末端仍通过内部精确类型只读属性拥有唯一 C++ 子对象，工厂只负责创建与所有权。
- 删除生产 QmlTemplate.js、图窗模板包装、ChartTabs、viewTemplate/sectionTemplates 及 provider/consumer 装配。独立绘图探针用测试目录中的 Probe*Charts 接外部设备，并复用生产 TabPane；生产官邸另行直接验证。source-audit.json 确认全部生产 C++ 逻辑、三个计划页及协程未变，QuickChartItem 仅更新宿主名称注释。布局尺寸、页面常驻、后端 retiring 和预析构链保持。
- Release /W4 完整重建零警告、零错误（build-final.txt）；收尾注释整理后的增量构建及 8 秒离屏记录见 build-last.txt、smoke.err.txt。69 个生产单头 /W3 零诊断（headers.txt）；CMake 参数 qmllint 零警告、零错误，仅三个计划页既有 unused-imports Info（qmllint-final.txt）。离屏 stderr 与原基线一致，SHA256 为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- Direct3D11 最终 **766/766**。online-final/stderr.log 除故意漏传 planPage 的负向创建触发一条 Qt 空委托连接提示外，其余均为 PASS；该创建按 required 约束失败，正常页面和离屏冒烟无此提示。验证空设备基页允许创建、任务缺少 required planPage 拒收、精确后端及唯一所有权、实际分区与子标签数量、日志最后、原生分区重排不重建计划和后端、编辑后预览与运行共用一份计划、销毁完整释放。五个真实谱信号覆盖 HOM/CDL 及其余采集卡，检查隐藏收报与恢复一次显示；原有真实控件、三任务启停、设备退场、历史查询及绘图回归通过。已检查实际设备页与任务页截图。
- device-lifecycle 重新配置后 /W4 /WX 构建通过；生命周期测试 31.25 秒、任务序列测试 55.52 秒，均通过。既有取消、重试、消费和生命周期断言未改。未连接真实硬件，未重复未改动的协议负向编译及独立文件格式专项。
- 初次链接因旧主程序占用而失败，正常关闭后通过。原生声明暴露五个型号表单反向依赖宿主具体 QML 类型的循环，改为借用 settings 对象后消除；后端精确类型、工厂及 Hub 族约束保持。首次在线运行在绘图压力段失败后提前退出，原因未确定；同一可执行文件第二次完整通过，之后补充真实页面接线检查的最终版本再次通过，未修改绘图算法或放宽压力断言。失败证据保留在 online/，不将其解释成已查明的环境问题。旧引用检索与 git diff --check 通过，汇总见 result.json。

## 2026-10-23：Task 装配归 QML 官邸（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-task-qml-assembly/`。

- 三个任务官邸直接声明主区、四个分区、各自计划页和路径样式；删除 C++ viewTemplate/sectionTemplates/planTemplate、TaskQmlFactory.describe 与 QML description 中转。工厂只创建具体 final 后端并确定 QObject 所有者，QML 内部按具体类型持有；名称、副名称、束数及 settingsParameters 保持 C++ 只读事实。生产 QmlTemplate.h 无使用者后删除，组件探针所需描述留在自身目录。无新增装配层。
- source-audit.json 对照本轮起点确认三个 run 协程、三个计划页、ModulePage 和 QmlTemplate.js 原样保留。启动快照、设备登记/retiring、常驻页面及唯一 plan 机制不变；同步技术说明中陈旧的 TaskBase.gimbal 和启动签名描述。
- 最终主程序 Release /W4 增量构建零警告、零错误（build-final.txt）；69 个生产单头 /W3 零诊断（headers.txt）；CMake 参数 qmllint 零警告、零错误，仅三个计划页既有 unused-imports Info（qmllint.txt）。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- Direct3D11 在线 **730/730**，构建零警告，online/stderr.log 仅 PASS。检查实际官邸模板及后端唯一所有权、只读配置、错误型号拒收、禁止直接创建、分区顺序和路径样式。重排测试包装官邸实际创建动作，验证 consumer 在前/provider 在后仍仅创建一份 plan、预览和运行区，编辑不重建、销毁完整释放。原有启停、日志、退场撤单和图表回归通过；已检查 task-0.png，布局保持。
- device-lifecycle 重新配置后 /W4 /WX 构建通过；生命周期测试 31.34 秒、三个任务序列测试 56.01 秒，均通过。测试仅适配任务构造显式接收所有者，原有序列和取消/消费断言保持。
- 首轮类型登记触发 Qt 为默认可构造的 final 类生成派生包装，按现有 Device 方式要求显式构造所有者后通过；未取消 final。生命周期构建目录首次仍列已删除的头，重新运行 CMake 配置后通过，无生产逻辑补丁。旧接口检索与 git diff --check 通过；未连接真实硬件，未重跑未改动的协议负向编译及独立落盘格式专项。汇总见 result.json。

## 2026-10-23：任务设置归 QML 与启动快照（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-task-qml-settings/`。

- 三个任务 QML 官邸独持设备选择、累积/停稳时间、保存开关和目录 URL，由官邸 start 统一提交完整快照。TaskBase 删除表单成员/属性/通知和旧选择接口，仅保留身份登记、retiring 撤单、启动校验及运行状态。累积范围仍取全部登记卡交集，预览直接取 QML 云台；三个计划页、独立协程和 ModulePage 的唯一 plan 装配代码未改。
- 最终 Release /W4 增量构建零警告、零错误；70 个单头 /W3 零诊断；CMake 参数 qmllint 零警告、零错误，仅 3 条既有 unused-imports Info。最终主程序离屏存活 8 秒，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 构建通过；生命周期测试 30.78 秒、任务序列测试 55.45 秒。三种任务覆盖未登记/错族/重复选择、非法停稳范围与保存 URL 拒收；逐束验证修改选卡、角度、累积秒数及目录不影响本轮，重启使用新参数。含中文、空格及特殊字符的目录完整传入消费上下文；停稳/铭辰速度快照、retiring 撤单、已完成卡消费及原有取消/重试回归通过。
- Direct3D11 在线最终 **712/712**，构建零警告，`online-clean/stderr.log` 仅 PASS。覆盖真实控件、三个官邸设置独立、全体登记卡范围交集、启动按钮、目录校验、唯一 plan、设备官邸销毁与任务撤单；检查页面截图，布局保持。
- 首轮退场暴露通用 JS 对象数组保留失效包装后触发委托重建的问题，改为 GMBModule/DAQModule 类型化列表和引用，退场清理空项，未增加生命周期状态位。测试改用 QQmlListReference 设置类型化列表，并收紧日志夹具的计划定位。一次既有曲面空闲计数检查未通过，停止并行构建后复跑通过，未修改绘图代码或放宽断言。临时诊断栈代码已撤除。
- 旧接口检索及 git diff --check 通过；未连接真实硬件，未重复协议负向编译、独立保存格式专项或退出排空验证。汇总见 result.json。

## 2026-10-23：四台网口表单归 QML（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-pcap-qml-settings/`。

- 铭辰、国实与国耀两规格各自持 QML 表单，连接时显式交参数；删除 PcapNetworkCard、network/net_、连接请求和设置日志中转。C++ 共用枚举、输入校验、构参及族级读取政策，Handle 连接种子、自动重连和 ARP 活值保持。在线编辑不改运行参数，失败报告原因，QML 成功日志只表示请求已提交。
- 最终 Release 增量 /W4 编译零警告、零错误；70 个跟踪头 /W3 独立编译零诊断；CMake 参数 qmllint 零警告、零错误。8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。首次删除头文件触发 CMake 重新配置时仍有既有 QmlTemplate.js 非 ECMAScript 模块的开发提示；未新增屏蔽项。
- device-lifecycle /W4 /WX 构建零警告，生命周期项 30.90 秒通过。新增非法网卡下标、两端 IP、MAC、端口上下界/越界和两族读取政策检查；受控传输使用真实 Handle/PcapParams，验证草稿编辑不改快照、同参拒收、自动重连间隙拒收、重连采用旧种子和显式重连采用新草稿。只枚举本机网卡，不打开真实网卡。
- Direct3D11 在线 **668/668**，最终探针构建零警告，stderr 仅 PASS。覆盖四份表单独立、初值、实际端口控件与设置日志、相同值不重复记日志、非法下标下实际连接按钮的拒收反馈、分区重建保值；既有任务、虚拟采集、日志和图表回归通过。首轮测试把按钮的内部文字误当作按钮，修正测试选择条件并处理等待返回值后通过；生产未为测试增加接口。
- 最后仅统一了拒收日志措辞，随后再次构建主程序并完成单头及冒烟。任务/Collector 实现未改，未重复独立 task_sequences、流钩子负向编译或文件格式专项；未连接真实硬件。旧接口检索、git diff --check 通过。汇总见 result.json。


## 2026-10-23：虚拟云台速度归 QML 与连接同步（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-sim-gimbal-speeds/`。

- SimGimbalModule 独持两轴速度，连接区和控制区共用；open/setSpeeds 显式接收完整速度对。C++ 仅校验、量化与成帧，删除旧成员、属性、写口和通知。离线修改保留到连接时，在线发送失败不改设置；占用拒改。连接完成同步最新设置，失败关闭连接；运动模拟器保留生效限速，任务/Collector/重试和消费实现未改。
- 修正 Handle 首连先通知再登记连接的次序，现为登记、检查停止票、首轮通知，再进入收包循环。无新增状态位，重连仍不重复通知；专项在信号发射线程核查 isOpen，避免主线程排队掩盖过早通知。
- 主程序 Release 增量 /W4 零警告；71 个单头 /W3 零诊断；CMake 参数 qmllint 返回 0、零警告。8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- 生命周期测试 18.38 秒、三种任务序列测试 55.43 秒，全部通过。Direct3D11 在线 **649/649**，探针构建零警告、stderr 仅 PASS。新增真实 QML 提交与角度回报斜率检查：连接通知前编辑、在线改一轴、占用拒改、重复连接不重置、重连使用当前设置、非有限值拒收和极大有限值钳制；失败窗口下旧设置保留、日志只报失败，首次同步失败会断开并解锁，分区重建不丢设置。
- 失败窗口由测试阻断状态通知或在通知前抢锁产生，生产未添加测试开关或状态读口。旧接口检索与 git diff --check 通过；共享网口设置未修改，未连接真实硬件。汇总见 result.json。

## 2026-10-23：铭辰速度归 QML 与任务启动快照（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-mczt-qml-speeds/`。

- McztModule 独持两轴速度，创建参数提供范围/步距/默认值，控件占用时拒改。手动定位、扇扫、循环显式传值；TaskBase 启动边界将 QML 值转换为 GMBMoveParameters，三个独立协程按值交给 collectorFor。预览只查询角度，C++ 保留有限值检查、量化/钳制和成帧。删除旧设置成员、属性、通知和写口；虚拟云台仅适配公共定位签名，其速度链未改，共享网口未改。
- Release /W4 构建零警告、零错误；71 个单头 /W3 零诊断；CMake 配置 qmllint 零警告、零错误。主程序离屏存活 8 秒，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。汇总见 result.json。
- 生命周期测试 18.55 秒、任务序列测试 55.46 秒，均通过。新增真实铭辰工厂的速度字节、缺参/非有限值拒收、范围钳制及 makeSelf 指令保持检查；三个真实任务配合受控传输验证每束收到启动快照、调用方后续改值不影响本轮、重启采用新值。原有取消、重试和已完成卡消费回归通过，Collector 和消费实现未修改。
- Direct3D11 在线 **631/631**，构建零警告、stderr 仅 PASS。真实 QML 控件验证设置归属、范围初值、提交与占用时拒改、分区重建保值；占用输入由测试 QML 子类模拟，实际铭辰保持离线。原有三任务、日志、虚拟采集和图表回归保持。最初测试组件尚在 Loading 就 create，导致夹具未创建；补齐等待后通过，最终证据为 online-final/，未修改生产组件迎合测试。
- 本轮涉及任务参数接口，执行上述专项与四件套；未重复流钩子的负向编译或连接真实硬件。旧接口检索和 git diff --check 通过。

## 2026-10-23：视强表单设置归 QML 官邸（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-sqaf-qml-settings/`。

- SqafModule 独持五个串口选中项、两个点动速度及预置位编号，连接/控制分区编辑同一份状态。型号按创建参数交选项、范围及默认值；连接、点动和预置位命令显式传参，后端删除对应成员、属性、通知及写口。C++ 保留枚举、索引/编号校验、速度钳制和协议组装；铭辰速度与共享网口设置未改。
- Release 增量 /W4 构建零警告、零错误；主程序离屏存活 8 秒，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。完整结果见 result.json；旧设置接口检索与 git diff --check 通过。
- 本轮按小范围界面接线整理执行构建与冒烟；没有运行单头、独立 qmllint 或完整在线探针。既有原型的分区创建和设置检查调用已随新接口适配，但不将源码适配视为运行通过。未连接真实串口设备，实际发令仍需硬件验证。

## 2026-10-23：QML 命令入口去除回调式命名（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-command-entrypoints/`。

- 25 个命令入口使用动作名；视强、虚拟云台和虚拟卡统一 open/close，末端同名槽限定父层调用。虚拟卡连接实现合入 open，换云台共用；网卡断开按钮直接触发 disconnectRequested，删除无参发信号包装。QML、测试和原型调用点同步，旧命令名称与连接包装在源码中无残留。真正回调、onConsume、协议组装/校验/发送和日志行为保持。
- 按本次用户裁定，小改仅验证冒烟：为生成新程序执行 Release 增量 /W4 构建，零警告、零错误；主程序离屏存活 8 秒，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。完整结果见 result.json。
- 没有运行单头、独立 qmllint、在线图表或生命周期专项；只同步这些入口的源码调用。未连接真实硬件，冒烟不代表实际发包验证。

## 2026-10-23：国耀参数下发入口统一命名（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-send-params/`。

- 国耀模板层及两个末端统一使用 sendParams(accumSec)，末端同名 Qt 槽显式调用 Base::sendParams；QML 和元对象检查同步，删除旧入口。共用函数体、accumulationCommand 的范围钳制与字节编码、Device/Handle 发送路径未改，QML 仍根据 bool 返回值记录成功日志。
- Release 增量 /W4 构建零警告；71 个单头 /W3 零诊断；CMake 配置 qmllint 零警告、零错误；8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- Direct3D11 在线 **622/622**，探针构建零警告、stderr 仅 PASS。确认两种国耀规格的新槽存在、旧槽不存在，既有任务、日志、虚拟采集及图表回归保持。本轮仅接口改名，不重复生命周期、协议和保存专项；未连接真实硬件，不将元对象检查当作实际发包验证。

## 2026-10-23：单卡启动入口统一命名（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-start-test/`。

- 四种采集卡末端将 onTestStart 改为 startTest，与 cancelTest 对齐；同名槽显式调用父层实现，避免自身递归。QML 和探针调用点同步，旧入口不保留别名；DAQ 族层启动/取消实现、协程、Collector 和生命周期代码均未改动。
- Release 增量 /W4 构建零警告；71 个单头 /W3 零诊断；CMake 配置 qmllint 零警告、零错误；8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- Direct3D11 在线 **622/622**，探针构建零警告、stderr 仅 PASS。确认四种型号的新启动槽存在、旧槽不存在，虚拟卡连续采集与非法保存地址日志路径通过；任务、取消、页面和图表回归保持。本轮仅改名与接线，不重复生命周期专项及流钩子负向编译，未连接真实硬件。

## 2026-10-23：单卡停止合并为公开取消入口（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-cancel-test/`。

- 删除 stopTest 及运行状态判断，公开 cancelTest，业务实现只做 testCoro_.reset()。预析构与按钮共用；四种末端仅以同名槽接入 Qt 元对象，旧 onTestStop 删除。停止操作日志由 QML 按钮发送，取消函数不维护额外状态。
- Release 增量 /W4 与生命周期专项 /W4 /WX 构建零警告；71 个单头 /W3 零诊断；CMake 配置 qmllint 零警告、零错误。8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- 生命周期测试 18.38 秒、任务编排测试 56.09 秒，均通过；覆盖空槽重复取消、运行中取消再重复调用、已结束协程释放，不重复解锁。上一轮的 worker 退出后取消、父层连接仍有效时撤单、retiring 前归还测试锁等顺序检查继续通过。
- Direct3D11 在线 **622/622**，探针构建零警告、stderr 仅 PASS。实际四种采集卡停止按钮连续点击均能调用新槽，每次仅由 QML 记录一条操作日志；旧槽不再暴露。日志线程、虚拟采集、任务与图表回归保持。未连接真实硬件，未重复流钩子负向编译。

## 2026-10-23：预析构先完成本层工作再接续父层（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-predestruction-order/`。

- 纠正同日关停整理中的层间次序：DAQ 先 stopWorker，再 cancelTest，最后 Base::PreDestruction；虚拟卡先停止本层主线程风场定时器，再接续 DAQ。取消协程时父层仍完整，连接有效时走正常协议撤单，不再为避免停机命令而提前清理父层。不增加关停状态、重复停线程或平行清理链。
- 扩展实际单卡循环的生命周期检查：阻塞中的处理工作退出后才取消协程，取消时父层连接仍有效、协议停机只发一次，retiring 时测试锁已归还且两线程均退出。device-lifecycle /W4 /WX 构建零警告；生命周期测试 18.57 秒、任务编排测试 55.38 秒，全部通过。
- 主程序 Release 增量 /W4 构建零警告；71 个单头 /W3 零诊断；CMake 参数 qmllint 零警告、零错误。8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- 检查设备目录内 12 处 PreDestruction 定义，父层接续均为本层末步（pre-chain-audit.json）；此记录为本次源码审查证据，不声称 concept 可以约束函数体。未改 QML/绘图，本轮未重复在线观感探针或流钩子负向编译；未连接真实硬件。下方较早记录保留当次实现，层间清理顺序以本条和现行技术说明为准。

## 2026-10-23：单卡采集设置归 QML 官邸（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-qml-acquisition-settings/`。

- DAQModule 独持累积秒数、目录 URL 和保存开关；DAQControl 直接编辑并记录设置日志。型号只交固定范围与初值，删除后端的设置成员、属性、读写方法和通知。国耀手动下发显式传本次秒数；测试启动按值固定累积时间与可选 QDir，运行中不回读界面。目录显示为文件 URL，转换与本机目录校验只在实际启用保存时进行。
- 主程序 Release 增量 /W4 构建零警告；71 个跟踪头独立 /W3 编译零诊断；CMake 配置的 qmllint 零警告、零错误。8 秒离屏存活，stderr SHA256 与基线一致：`47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 构建通过；生命周期测试 18.29 秒、任务编排测试 55.64 秒，均通过。新增检查非法/空目录不能启动保存采集，中文、空格及特殊字符目录完整传入，多轮采集始终保留启动时的累积秒数和保存快照，重新启动才采用新值；原有取消、重试和析构回归保持。
- Direct3D11 在线 **614/614**，探针构建零警告、stderr 仅 PASS。检查四种型号的 QML 初值与范围、实际输入控件更新、相同秒数不重复记日志、目录 URL 无损保留、后端旧属性/旧槽删除；既有真实虚拟采集链、任务、日志、图表及页面寿命回归通过。已查看国耀设备页截图；没有连接真实硬件。
- 任务族自身的设置、协议钳制、Collector/worker/保存实现和线程关停顺序不变；本轮未重复流钩子的负向编译。

## 2026-10-23：按实际访问依赖收敛线程关停（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-shutdown-ownership/`。

- 逐项核查收包解码、DAQ worker、虚拟采样及 retiring 借用回收。视强两轴缓存与铭辰 BIT 状态由收包线程访问，但末端预析构不提前清理这些成员；父层预析构仍在末端析构体内执行，等待结束早于成员销毁。其他末端无需要提前关闭的后台访问状态。
- 删除七个末端的 stopReceiving/stopWorker 与重复 retiring 发射。两个资源关闭函数收为各自层的私有函数；DAQ 先退出 worker，接续 Device 关闭收包并发 retiring、撤运行槽/锁，再返回释放测试协程。没有新增关停状态或平行停止链。DAQ 基类析构保留末端构造失败的线程关停；Handle 的独立所有权清理保持。
- Release 增量构建 /W4 零警告；71 个跟踪头独立编译 /W3 零诊断；CMake 配置的 qmllint 通过；8 秒离屏存活，stderr 与基线逐字节相同，SHA256 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 构建通过，CTest 的生命周期项 18.32 秒、任务编排项 55.48 秒，均通过。新增通知时机检查：retiring 只发一次、两线程已退出、派生状态尚未清理；构造注入异常时末端析构未执行，基类仍停线程并销毁 worker。既有取消、旧完成消息、运行中销毁与虚拟采样回归保持。
- 两个负向目标仅以 C2259 拒绝实例化，分别指向缺失 onStream / decodeStream。此次未改绘图或 QML，不重跑 3D 在线观感探针；真实串口/Npcap 关停耗时仍由硬件实测确认。

2026-10-17 核查的 Windows 本机跑法。这里保存可执行入口与验收口径；硬件、许可证和历史探针结果不因工具能运行就自动得到验证。

下方按日期记录的结果保留执行时的格式与范围；历史记录中的“未做/待验证”不自动成为现行待办。当前功能状态与用户取舍以 [待办](backlog.md) 为准。

## 工具放在哪里，哪些可以再用

工具工作目录：`C:/Users/lateef_zhou/.codex/lidar-tools/`，由当前维护者独立管理。迁移时已经逐文件核对；使用不依赖旧助手目录、原聊天或历史工具副本。验证记录位于 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`。

| 目录 | 用途 | 本轮核查与使用边界 |
|---|---|---|
| `hc` | 每个跟踪头文件独立编译 | 生成器和编译器已实际运行，67 个通过；参数是 /W3，不是主目标的 /W4 |
| `lint` | 使用 CMake 生成的 QML 参数与基线 | 已实际运行；仅认可基线 3 条警告 |
| `smoke` | 真程序离屏 stderr 基线 | 已与 8 秒运行结果逐字节核对 |
| `sim_probe` | 风场、合成反演、句柄、整链、单列风羽和颜色探针 | 源码已定位，迁移未重新构建运行；历史数字不是本轮测试 |
| 仓库 `tests/wind-profile` | 统一只读帧、真实反演、虚拟插值、环寿命与风文件 | 2026-10-21 的现行入口；旧 sim_probe 的 WindField/Calc 参数需按新接口适配后才能重跑 |
| `render_probe`、`theme_probe` | 像素渲染与主题事件 | 旧结果保留；有相应改动再针对性重跑 |
| `docs_fill` | 总体方五份模板填充器 | 14 个 Python 脚本总体语法检查通过；修正模板路径，未重生成正文 |
| `sim_ppt` | 已交付旧一页 PPT 的生成器 | 历史工具；当前汇报使用 HTML，不因工具存在恢复 PPT 流程 |
| `docs` | 厂家协议的文本提取 | 查找辅助，以仓库厂家原文件为准 |

旧临时补丁、后台任务日志和缓存源码不进入长期维护资料。独有图片与 HTML 草稿作为项目素材单独保留，不能重新执行旧补丁来“恢复状态”。工具每次使用以当前源文件和本说明为准。

## 日常验证范围

2026-10-23 用户定：命令改名、QML 接线和薄转发整理这类小改，只需增量构建最新程序后执行下方第 4 项的 8 秒离屏冒烟及 stderr 基线比对；不默认执行单头编译、独立 qmllint 或完整专项回归。构建是让冒烟使用最新代码，不必 clean-first。其他改动仍使用下方完整四件套，专项按实际风险选择。

在仓库根的 PowerShell 中执行。CMake 目前没有加入终端 PATH，已安装路径如下；搬机器后重新定位，不复制旧 build 缓存。

```powershell
$lidarCmake = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$lidarTools = Join-Path $env:USERPROFILE '.codex\lidar-tools'
$lidarVerifyDir = Join-Path $env:TEMP ('lidar-verify-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $lidarVerifyDir -ErrorAction Stop | Out-Null
```

### 1. Release 整编

```powershell
& $lidarCmake --build build --config Release --clean-first --parallel 4
```

要求成功、项目代码及应检查的生成代码 /W4 零警告。库头走 external include；qmlcache 仅有源码明确记载的 C4702 局部豁免。不得通过吞日志或全局关警告达成“零警告”。首次构建需先按 CMakeLists 配好 MSVC x64 和 `C:/CPPLibrary/` 依赖。

### 2. 单头自足性

```powershell
python "$lidarTools\hc\gen.py"
$lidarHeaderLog = Join-Path $lidarVerifyDir 'headers.txt'
& "$lidarTools\hc\run_mp4.bat" $lidarHeaderLog
python "$lidarTools\hc\report.py" $lidarHeaderLog
```

生成器读取当前 build 的 Release 配置与 git 跟踪的头文件，清理并重建它自己的 TU 目录。2026-10-18 删除 DeviceLog 后为 68 个，以实际跟踪文件数为准；新增头先加入 Git 索引再生成，避免漏检。编译日志包含真正 cl 退出状态；批处理本身退出码不足以判定。使用新的日志目录避免误读旧 out.txt。原工具使用 /W3 与 /MP4；历史全并行曾使机器崩溃，不换回无限并行。

### 3. QML 检查

```powershell
python "$lidarTools\lint\run.py"
```

也可构建 `all_qmllint`，或使用 build/.rcc/qmllint/LiDAR_DataACQ.rsp（包含资源参数）。不能用裸 `qmllint -I build` 替代。当前要求零警告、零错误。2026-10-21 Workbench 改为直接实例化 WorkbenchPage 后，原先从 Loader.item（QObject）读取 minimumPageWidth 产生的 3 条 missing-property 自然消失，验证工具 base.txt 已清空；不是增加忽略项或关闭检查。三个计划页已有 unused-imports Info 不计作警告，本轮未改计划页。历史记录保留当时基线，不作为现行豁免。

### 4. 真程序离屏冒烟

以下是已验证流程的显式写法；它只结束本次启动的 PID。修改进程环境后在 finally 复原，不影响其他程序。

```powershell
$lidarOldPath = $env:PATH
$lidarOldPlatform = $env:QT_QPA_PLATFORM
$lidarOldStderr = $env:QT_FORCE_STDERR_LOGGING
$lidarProcess = $null
try {
    $env:PATH = 'C:\CPPLibrary\Qt\6.11.2\msvc2022_64\bin;C:\CPPLibrary\libserialport\bin;C:\Windows\System32\Npcap;' + $lidarOldPath
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $lidarErr = Join-Path $lidarVerifyDir 'smoke.err.txt'
    $lidarOut = Join-Path $lidarVerifyDir 'smoke.out.txt'
    $lidarExe = (Resolve-Path 'build\Release\LiDAR_DataACQ.exe').Path
    $lidarProcess = Start-Process -FilePath $lidarExe -WorkingDirectory (Split-Path $lidarExe) -WindowStyle Hidden -RedirectStandardError $lidarErr -RedirectStandardOutput $lidarOut -PassThru
    Start-Sleep -Seconds 8
    $lidarAlive = -not $lidarProcess.HasExited
    if ($lidarAlive) {
        Stop-Process -Id $lidarProcess.Id -Force
        $lidarProcess.WaitForExit()
    }
    if (-not $lidarAlive) { throw '程序没有存活满 8 秒，请查退出码和日志。' }
    $lidarExpected = (Get-FileHash "$lidarTools\smoke\base_err.txt" -Algorithm SHA256).Hash
    $lidarActual = (Get-FileHash $lidarErr -Algorithm SHA256).Hash
    if ($lidarExpected -ne $lidarActual) { throw 'stderr 与既有基线不同，请比较内容。' }
    '冒烟通过：8 秒存活，stderr 与基线一致。'
} finally {
    if ($null -ne $lidarProcess -and -not $lidarProcess.HasExited) {
        Stop-Process -Id $lidarProcess.Id -Force
    }
    $env:PATH = $lidarOldPath
    $env:QT_QPA_PLATFORM = $lidarOldPlatform
    $env:QT_FORCE_STDERR_LOGGING = $lidarOldStderr
}
```

Npcap 的 wpcap.dll 不在默认 PATH；缺它或 libserialport 时可直接退出且 stderr 空，空日志不表示成功。不要用其他 shell 的信号终止方式替代这套基线流程。离屏存活检查不验证设备联调或 GPU 几何像素。

## 按改动选探针

从新工具目录重新配置到 `%TEMP%/lidar_codex_sp_build`、`lidar_codex_rp_build` 等新目录。旧 lidar_sp_build / lidar_rp_build 的 CMakeCache 引用 `.claude`，不能复用。探针 CMake 当前含绝对仓库和依赖路径，换位置时先核实。

| 目标 | 能回答什么 |
|---|---|
| `field_probe` | 时域四型与解析值、起伏统计和复现性 |
| `sim_probe` | 四束合成经过真实反演后是否回到已知风场 |
| `handle_probe` | 两种虚拟句柄的命令与节拍，累积窗两场景的谱峰 |
| `chain_probe <秒数> <累积秒> [输出目录]` | 两台虚拟设备和真 AcqTask 联跑，检查三类文件并与真值比较 |
| `barb_probe` | 只有一列时的时间轴是否退化 |
| `color_probe` | 固定色在四种背景的对比度 |
| `render_probe` | 真实图表像素，包括隐藏页恢复；必须 windows 平台，不能 offscreen |

链探针默认历史基准见技术说明。独立 sim_probe 的历史设置与链探针不同：450×200、60 m 门距、1 km CNR 10 dB、消光 2 dB/km、重叠 500 m、单帧底 0.5、累积 100 帧、峰宽 3 bin；模型 CNR ≥ -10 dB 内曾得到风速误差 ≤ 0.7 m/s、风向 ≤ 4°、w ≤ 0.3 m/s。不要将这些参数混成页面默认值。新运行必须记录参数、提交和结果。

## 版本、打包与对外交付

版本唯一源是 CMake 的 project(VERSION) 与变体后缀，派生 exe 资源、窗口标题和包名。主号对应架构/接口兼容，次号对应功能，修订对应优化和小更新。sim-only 是删减分支，不用主线构建开关伪装成另一版；2026-10-15 晚更新规则后，主次跟随已合入的主线，分支修订独立递增，后续为 1.1.x-sim。

`scripts/make_dist.ps1`、`scripts/check_dist.ps1`、`scripts/release.ps1` 分别负责组包、独立启动检查、发布。运行前读当前参数；release 会核对版本标签和干净工作树，并推分支、标签、创建 GitHub Release，只有用户要求发布/推送时才运行。全量版不带精简版《快速上手》；具体随包清单以当前脚本与 docs 为准。依赖许可按具体版本和交付方式核实，旧许可证笔记不是分发授权。

现有组包脚本按 10-14 用户要求递归收集依赖 DLL，包括 Npcap 的 wpcap/Packet；驱动由目标机器自行安装。这里记录的是当前包装行为，不表示许可核实已经完成。独立启动检查需在干净 PATH 下运行，以免开发机目录掩盖缺失依赖；发布用 .NET 压 zip 保留中文文件名编码。

## 文档与汇报

仿真格式与框架说明在仓库 `docs/sim/`。总体五份 Word 产物在 `C:/Users/lateef_zhou/Downloads/LiDAR_DataACQ/总体文档/`，原模板在同级 `模板1007/`；服务器配置是采购材料，不是待填模板。

总体身份是“传感探测子系统”，填设计/开发 3.3.1、4.3.1、5.3、8.2.3、8.3、9.4.1 等对应部分；测试大纲/报告/手册只填我们的内容及相关表格，其他子系统原样保留。接口采用文件交换。报告里 RMS ≤ 1 m/s、风向 ≤ 10° 是旧助手据框架提出的判据，若总体方有正式指标应替换，不能冒称需求方给定。

文档生成用 Codex 随附 Python（本轮已确认含 python-docx/python-pptx），路径可通过工作区依赖工具重新查询。普通 Python 3.14 缺这两库。`docs_fill/run.py` 会重写五份产物；先检查版本、模板和内容再执行，随后更新目录并渲染检查。测试大纲读取工具内的已转换 docx，不再依赖临时 claude_patch。

汇报遵守 10-13 用户要求：单文件 HTML，约五六百字、讲两分钟；听众是非软件背景老师，每条用书面短句说明“改了什么、用户有什么变化”。内部整理一行带过，探针表、待裁定、人名和编码规矩不进周报。用用户提供的真实软件截图，base64 内嵌，不自行截桌面；仿真参数按风场/时域变化/探测器分组。旧一页 PPT 是历史产物，不作为新默认。

HTML 成品放 `Downloads/LiDAR_DataACQ/`，另存独立 `Lateef-ZHOU/LiDAR_DataACQ-reports`，ASCII 文件名供 Pages 使用；业务仓库不存周报。2026-10-17 本机该 reports 目录及旧周报成品未找到，临时片段已归档；修改旧报告前先核实既有远端，不从零假装恢复成品或直接重新发布。

## 本轮证据

2026-10-17 迁移时完成 Release 清理整编零警告、67 个单头零诊断、qmllint 命中 3 条基线、真程序离屏 8 秒存活且 stderr SHA-256 相同。记录在自主管理目录的 `verification.json` 及同目录日志。没有重新跑仿真探针、没有做真实硬件验证，也没有重生成交付文档。

后续本次上下文重写只改维护材料，检查内部链接、笔记覆盖、路径依赖和代码事实；没有理由把未运行的业务测试写成新的通过记录。


2026-10-17 去 VTK 验证：主工程以 `cmake --fresh` 重配后清理整编；CMakeCache、当前 vcxproj、启动脚本和 exe 导入表均不含 VTK。70 个单头通过；在线 Direct3D11 探针 52 项通过，实际 3D / 2D 像素和窗口恢复均验过。发行目录重建后在仅系统 PATH 下启动成功，不含 VTK / Qt6Widgets / Qt6OpenGLWidgets。记录在 `vtk-removal/`。build 旧生成文件的额外清理被自动审批拒绝，未参与当前构建、链接或打包；不要把这些缓存误当作现行依赖。


2026-10-18 设备预析构验证（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/predestruction/`。

- 主工程 Release 清理整编 /W4 零警告；69 个单头 /W3 零诊断；qmllint 与既有 3 条警告基线一致；8 秒离屏存活且 stderr SHA-256 与基线一致。
- 新增 `tests/device-lifecycle/`，Release /W4 /WX 编译通过，CTest 通过（本机约 3.3 秒）。屏障控制的四种收包/建连/重连关停场景各 12 轮；验证回调和计算 worker 退出后才清理，幂等取消/放锁，虚拟云台 5 轮连断及迟到角度过滤，实际 DeviceHub 采集取得完整谱后在运行中销毁 3 轮。Qt 日志只有 PASS，无线程/对象生命周期警告。
- 两个显式负向目标 `reject_missing_stream` / `reject_missing_decode` 均因对应的纯虚钩子缺失而触发 C2259，非其他构建故障。它们故意不参加默认构建；复现命令见测试 README。
- 现有 sim-surface 在线探针重新构建零警告、78 项全部通过，包含真实虚拟卡/处理器/QML 链、各规格页面、窗口隐藏恢复，以及 Workbench 创建/销毁。独立设备所有者已补完整期关停守卫。本轮不重做图像审美比较；绘图算法未改。
- 以上不包含真实串口/Npcap 硬件阻塞唤醒与关停耗时，也不宣称 detached 落盘线程已等待完毕；旧完成消息影响新看门狗的问题仍为独立待办。


2026-10-18 日志改为信号与 QML 持有（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-logging/`。

- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 仅 3 条既有提示；8 秒离屏存活且 stderr SHA-256 与基线一致。
- device-lifecycle Release /W4 /WX 编译与 CTest 通过（3.33 秒），新增屏障测试验证 Handle 连接日志及设备收包日志只在主线程出口送达、顺序一致、关停消息可达。原有回调/worker 等待、取消、幂等及 DeviceHub 运行中销毁检查也通过；两个显式负向目标仍仅因缺少各自纯虚流钩子而触发 C2259。
- sim-surface 重新构建零警告，在线 93 项通过，其中 15 项验证实际 LogSection 的时间格式、最近 50 条、有源页面隔离、隐藏收报、TaskPage/AcqTask/网卡/设备信号接线、切换来源清空、排队消息遇到页面销毁、来源先销毁及重建无旧历史。Qt 运行日志只有 PASS，没有 QML/线程警告。
- 本轮不改变采集时间、图表算法或日志落盘策略；未做真实硬件收包、长时间日志压力或界面外观重新验收。


2026-10-18 设备日志统一使用 Handle 信号（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/handle-log-source/`。

- 删除 logRequested、自身信号连接、DeviceBase::logMessage 与 Handle→Device 日志转发。设备业务直接发本台 Handle::logMessage，网卡设置信号接到它，QML 通过 device.logSource 监听同一对象；没有新增日志对象或缓存。任务出口保持独立。
- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 仅既有 3 条提示；8 秒离屏存活且 stderr SHA-256 与基线一致。
- device-lifecycle Release /W4 /WX 编译和 CTest 通过（3.30 秒）。日志测试改为实际 QML Connections 调用审计方法，检查 QML 函数运行在主线程；Handle::run 与 Device 收包回调直接发同一信号，未处理 GUI 事件前不执行 QML，三条消息顺序正确、无重复。原有预析构、取消、worker 等待和运行中销毁回归同时通过；两个显式负向目标仍按预期以对应纯虚钩子缺失的 C2259 拒绝构造。
- sim-surface 重建零警告，在线 98 项通过。20 项日志检查覆盖主线程日志直接处理、真实 LogSection 接收工作线程消息、消息排队后先销毁页面或 Handle，以及最近 50 条、隐藏收报、来源切换与任务/设备/网卡接线。主窗口及全部型号页面成功创建与销毁，运行 stderr 无 QML/线程警告。
- 未做真实硬件、长期日志压力或图表外观重新验收；信号自动投递不替代收包线程的关停等待。

2026-10-18 任务日志直接监听 AcqTask（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-log-source/`。

- 删除 TaskPage::logMessage 和 AcqTask→TaskPage 日志连接。TaskPage 只读 logSource 借出所持 AcqTask，TaskPage.qml 直接监听该对象；设置和输入校验直接发 task_.logMessage。成员所有权、任务进度连接和 QML 最近 50 条缓存不变，旧接口注释与维护说明已同步。
- 主工程 Release 清理整编 /W4 零警告，最终源码增量核对零诊断；68 个单头 /W3 零诊断；qmllint 仅原有 3 条提示；8 秒离屏存活且 stderr SHA-256 与基线一致。
- device-lifecycle Release /W4 /WX 编译及 CTest 通过（3.30 秒）。同一真实 QML Connections 处理器新增 AcqTask 来源，任务设置、停止操作与工作线程日志均由 GUI 线程处理，无遗漏、重复或提前执行。原有预析构、取消、worker 等待和运行中销毁检查通过；两个负向目标分别仅因缺失 onStream / decodeStream 而触发 C2259。
- sim-surface 重建零警告、105 项通过，其中 27 项日志检查。实际 TaskPage.qml 直接收到任务操作、页面校验、角度/时间/保存设置日志；QML 页销毁后 C++ 任务仍可用，排队消息遇到任务先销毁亦安全。Handle 日志、各型号页面、绘图门控和 Workbench 生命周期原有回归通过，运行 stderr 仅有 PASS。
- 本轮不改采集协议或绘图算法，未做真实硬件与长期日志压力验证。

2026-10-18 类型化 Collector、自动消费与完成轮次隔离（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/typed-collector/`。

- 主工程 Release 清理整编 /W4 零警告，最终源码增量核对零诊断；68 个单头 /W3 零诊断；qmllint 仅既有 3 条提示；最终程序 8 秒离屏存活，stderr SHA-256 与基线一致。
- device-lifecycle Release /W4 /WX 编译和 CTest 通过（5.75 秒）。新增 18 组实际设备 Collector 型号错配、工厂精确类型约束、主线程 onConsume 先于完成通知且 worker 在线程内处理、上下文随重试工厂保留；受控屏障覆盖旧完成/新看门狗、有表切无表、超时替换作废帧、双卡成功/部分失败/取消保留已完成帧，以及真实 AcqTask 的开采前上下文和消费时取消。已有预析构、日志线程与运行中销毁回归同时通过。
- 两个负向目标分别因缺失 onStream / decodeStream 触发 C2259；日志没有其他编译故障，不将它们的预期失败计为生产构建失败。
- sim-surface 重建零警告，在线 105 项通过。国实、两种独立国耀类型及虚拟卡的解码数值、旧 uint64 文件字节兼容、真实虚拟采集、QML 图表/日志及全部型号页面和 Workbench 生命周期保持通过；运行 stderr 仅有 PASS。
- 本轮不提前解析、不改变 double/uint64 文件格式或绘图算法。普通任务取消保留已完成帧已测；真实硬件收包、长时间运行、设备退出队列排空与 detached 落盘等待不在本轮验证范围。

2026-10-18 Collector 直接解析并共享 double（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/collector-double/`。

- 主工程 Release 清理整编 /W4 零警告，最终源码增量核对零诊断；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；主程序 8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- 新增 `tests/collector-data/`，Release /W4 /WX 构建与 CTest 通过（0.02 秒）。逐元素检查 HOM 有符号 I/Q 极值、CDL 掩码、包内跨通道分界、未对齐地址、非法长度、两种国耀乱序/换帧和虚拟卡加宽；验证未完成不交付、时间戳、重试新存储、完成后不可写及共享/分离/释放后保活。
- device-lifecycle Release /W4 /WX 构建与 CTest 通过（5.70 秒），已有类型检查、onConsume 顺序、旧完成/新看门狗、整组失败和取消保留完成卡、日志主线程及预析构回归全部保持。两个负向目标仍仅因各自缺少 onStream / decodeStream 触发 C2259。
- sim-surface 重建零警告，Direct3D11 在线 110 项全部通过，stderr 只有 PASS。新增未完成 HOM/CDL 不发谱及四种采集卡 worker 与 Collector 数组共享检查；既有 uint64 文件逐字节兼容、数值反演、实际虚拟采集、QML 门控/日志和全部型号页面及 Workbench 生命周期通过。
- 首次在线运行只有 HOM/CDL 共享检查失败：测试先用非 const 下标/back 读值，触发 QVector 分离。改成 at() 只读访问后复跑通过，未删断言或改变生产共享实现；初次结果保留在 `sim-surface-initial-cow-test/`，最终结果在 `sim-surface/`。
- 同一基准驱动对比 `44f09f6` 与新 Collector，200 帧测量并将构造独立计时：整帧 feed 中位值（旧→新，微秒）为国实 7.9→24.1、国耀 450×200 3.8→17.7、640×128 3.6→16.2、虚拟卡 1.1→17.2。这是收包侧工作前移的成本，不包含旧 worker 解包，不能当作整链性能比较；方法、构造开销及计时边界见测试 README，完整分布保留为 JSON。
- 本轮保持 Handle 的 QByteArray、模拟量化、算法和 uint64 文件格式。真实硬件突发收包/丢包、长期运行及设备退出队列/独立写盘线程排空仍待验证，没有以微基准代替硬件实测。

2026-10-18 新功率谱小端 double 直接保存（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/double-spectrum-save/`。

- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- 新增 spectrum-save，Release /W4 /WX 构建与 CTest 通过（0.22 秒）。真实文件比对固定小端 binary64 字节，覆盖小数、2^53、最大有限值、最小正规正值、同名覆盖和空文件；负数/NaN/无穷在创建文件前拒绝。屏障验证底层收到原 QVector 指针、没有 detach/整数中转；来源在写入期间改写、释放后快照仍完整。
- 保存故障测试用 Qt 文件引擎注入，仅链接测试目标的 CorePrivate：建目录、打开、短写、零写、写失败、缓冲刷新失败都能报告对应路径与错误。刷新故障明确在引擎收到数据之后触发，避免被 Qt 写入前的预刷新提前截获；生产未新增测试接口或改线程模型。此结果不代表真实磁盘写满/断电实测。
- collector-data 回归通过（0.01 秒）；device-lifecycle /W4 /WX 构建和 CTest 通过（5.77 秒），类型、取消保帧、旧完成/新看门狗、QML 日志线程和预析构边界保持。两个负向目标仍仅因各自缺少 onStream / decodeStream 而触发 C2259。
- sim-surface 重建零警告，Direct3D11 在线 114 项全部通过，stderr 仅有 PASS。HOM、CDL、两种国耀、SIM 及小数谱均逐字节匹配小端 double 无头契约；既有数值、数组共享、实际虚拟采集、图表门控、日志和全部页面/Workbench 生命周期通过。
- 三份当前 docs/sim 说明同步新格式与 `<f8` 读取示例；保留路径、行主序及每元素 8 字节。没有引入旧格式兼容、退出等待或风文件变更，也没有重新生成历史交付材料。格式测试已验证新编码，不能再声称与旧 uint64 字节相同。

2026-10-18 文档与旧注释整理（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/docs-comments-2026-10-18/`。

- 修正国实单次发送/看门狗重采与国耀常发流/FrameID 换帧的说明；同步 Collector/worker、QML 图表和云台时限的职责注释。待办分开已完成、保留现状与未完成事项；旧 3D 研究标明历史范围，删除指向已移除源码及旧助手文档的维护入口。
- 修改的 10 个源码文件去注释后词元与改前一致，未改变协议、参数、线程或运行逻辑；本轮修改文档的本地文件链接均可解析，`git diff --check` 通过。
- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- 本轮未改行为测试，未重跑采集/保存专项或硬件验证；上述协议澄清来自用户说明与现有实现核对，不作为新的硬件验收记录。

2026-10-20 三种任务独立协程（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-coroutines-2026-10-20/`。

- AcqTask 分为 runFixed、runCycle、runSnake，入口按形状选择一次；删除 nextBeam/syncAt 与 first/stride/at。所有挂起仍在所选顶层协程内，锁、取消和 onConsume 机制不变；同步信号随端点束上下文交 worker，整组成功后更新 sessionTime。
- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device-lifecycle 探针 /W4 /WX 构建通过。原有生命周期、类型检查、取消保帧、旧完成消息/新看门狗及 QML 日志线程测试通过（5.74 秒）；新增 task_sequences 通过（55.40 秒），使用真实虚拟云台驻留和受控双卡，观察实际任务入口、等待器及 worker 收到的上下文。
- 专项分别完成定点 4 束、循环 9 束、蛇形 14 束，验证移动顺序/次数、首束不误同步、两个转向端点、会话只在端点整组完成后切换、成功计数、锁冲突、停止重启与取消/失败后的已完成卡保留。蛇形包含两个完整 `1→2→3→2→1→0` 循环并进入下一段。
- 修改的维护文档本地链接可解析，`git diff --check` 通过；源码中恰有三个对应的任务协程函数，旧编排函数和状态已移除。未改硬件协议、绘图、文件格式或退出等待策略，未做真实硬件验证。


2026-10-20 预析构入口内收与状态删除（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/private-predestruction-2026-10-20/`。

- 末端 PreDestruction 改为 private，父层 protected；类内 concept 继续检查本层声明/签名及类型属性。删除预析构状态位和关联业务/投递门禁，DeviceHub、独立原型与测试不再提前调用预析构。此裁定取代上文 2026-10-18 记录中的所有者完整期调用守卫；历史验证数值保留。
- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；CMake 配置 qmllint 仍为既有 3 条提示。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device-lifecycle /W4 /WX 构建通过；生命周期测试通过（5.63 秒），三种任务序列回归通过（55.44 秒）。四种关停场景各 12 轮，覆盖具体类型和基类指针销毁、回调退出先于成员清理、worker 等待、取消/放锁一次、普通连断及 QObject 销毁后积压完成/角度消息失效；普通取消和整组失败保留已完成帧的语义保持。
- 编译检查覆盖所有末端及父层/DeviceBase 均不可从外部调用预析构、本层覆写/继承实现/错误签名。reject_missing_stream 和 reject_missing_decode 分别仅因缺少 onStream / decodeStream 触发 C2259，未用其他错误冒充通过。
- sim-surface 重新构建零警告，Direct3D11 在线 114 项全部通过，含实际虚拟采集、QML 日志/绘图、所有型号页面及 Workbench 创建/销毁。独立设备按声明顺序自然销毁，已移除外部守卫；本轮未改绘图算法，未重做外观比较。
- 文档本地链接与 git diff --check 通过。保持先停执行源再清理的纪律；不新增退出排空、保存等待或全局关停状态。真实 Npcap/串口阻塞唤醒仍需硬件验证。

2026-10-20 三个固定任务页与顶部布局（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-pages-2026-10-20/`。

- 单轴采集、环形四轴、蛇形四轴各自持有固定类型的 TaskPage/AcqTask；删除类型切换和重复束数快照。设备标签按内容收紧，两张国耀规格移入副标题，设备组靠左、任务组靠右。当前仍共用任务类，完整族基/官邸职责拆分留作下一阶段。
- 主工程 Release 清理整编及最终增量核对 /W4 零警告；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致。最终主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device-lifecycle /W4 /WX 构建及两项 CTest 通过；最终生命周期回归 5.59 秒、task_sequences 56.35 秒。新增三任务页设置/日志源独立、各页轮流持锁、竞争页启动拒收、停止空闲页不影响持锁任务、停止拥有者后释放设备的检查。既有三种束序、同步/会话边界、取消和已完成帧保留回归保持通过。
- sim-surface 重建零警告，Direct3D11 在线 135 项通过，stderr 仅有 PASS。新增真实 Workbench 十个标签、固定类型与旧写口删除、页间设置隔离、国耀规格可区分、点击切页及设置保留检查；1440 逻辑像素宽度下十个标签同排不重叠、两端标签对齐，三张实际页面截图已人工核对。
- 文档本地链接及 git diff --check 通过。未更改三套协程、硬件协议、绘图或保存格式；没有真实多组硬件并行与多屏 DPI 验证。

2026-10-20 Task 族基与三个官邸重整（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-layers-2026-10-20/`。

- TaskBase 收拢设备选择、保存设置、运行控制、协程所有权、进度与日志；FixedTask / CycleTask / SnakeTask 直接继承，各有波束参数、计划预览、业务 QML 与唯一 run 协程。删除 AcqTask、TaskShape 和 C++ TaskPage；Workbench 通过族接口装配。页面直接监听任务 logMessage，共同呈现/角度换算复用但编排不合并。
- 最终主工程 Release 清理整编 /W4 零警告；70 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致。最终主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。中途旧窗口占用 exe 曾使链接失败，正常关闭后重新清理整编通过，最终日志为 main-clean-final.log。
- device-lifecycle /W4 /WX 构建通过。生命周期测试 11.72 秒、task_sequences 56.39 秒，均通过。新增三类型在移动/采集等待中经族基销毁，检查解锁、未完成帧不消费与迟到消息安全；运行中更改角度/保存开关不改变本次快照。原有三种束序、同步与会话边界、竞争拒收、停止/重启、取消及失败保留已完成帧、QML 日志线程等回归通过。
- sim-surface 重新构建零警告，Direct3D11 在线 135 项全部通过，stderr 仅有 PASS。真实任务页使用官邸提供的主区/计划区，任务自身为日志源；类型/设置隔离、十标签布局与切页保持、全部设备和 Workbench 生命周期检查通过。三张实际任务页截图已核对；之后仅修改公共时间提示文案与源码注释，由最终构建、lint 和主程序冒烟覆盖。
- 当前维护及数字样机接口说明已同步，修改文档的本地链接与 git diff --check 通过。保持硬件协议、文件格式、锁/消费链和退出范围；没有真实多组硬件并行或长期运行验证。

2026-10-20 计划页归属各官邸（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-plan-pages-2026-10-20/`。

- FixedTaskPlan 移入 Fixed，FourBeamTaskPlan 拆成 Cycle/CycleTaskPlan 与 Snake/SnakeTaskPlan，各任务独立提供页面地址。两份四束输入页各自维护，原字段、绑定及布局逐字核对一致；删除共享页面和旧引用，维护约定同步此边界。
- 主工程 Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 仅既有 3 条提示。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- sim-surface 重建零编译警告，Direct3D11 在线 135 项通过，stderr 仅 PASS；真实三种任务页加载、设置隔离、切页保持和全部设备页面回归通过，循环/蛇形实际页面截图已核对。源码只变页面归属及地址，没有改动协程或设备行为，本轮未重复运行协程/硬件专项。

2026-10-20 公共时间参数并入运行控制（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-run-controls-2026-10-20/`。

- 停稳等待、累积时间及设置生效提示直接写入 TaskPage.qml 的运行控制区，删除 TaskTimingFields.qml 及三个计划页的引用。具体波束计划页只负责角度参数；TaskBase 的值、校验、运行快照与协程保持原样，没有新增计划契约或页面层。
- 主工程 Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- sim-surface 重建零编译警告，Direct3D11 在线 135 项通过，stderr 仅 PASS；实际任务页、参数与日志接线、切页保持和全部设备页面回归通过。单轴页截图确认两个时间字段归入运行控制。仅调整 QML 组织，本轮未重复运行协程/硬件专项。

2026-10-20 设备名称规范与标签等宽（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/device-labels-tabs-2026-10-20/`。

- 官邸保留独立主名称/副名称接口，任务云台名单补齐副名，虚拟卡架设名单交 name/subtitle 两字段由 QML 组合；运行范围、设备提示与相关日志同步。国实副名称明确为“网口 · UDP · HOM|CDL”。顶部十个标签取最大自然宽度，粗体主名预留空间，切页不改变宽度。
- 主工程 Release 清理整编与最终增量核对 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- sim-surface 重建零编译警告，Direct3D11 在线 179 项全部通过，stderr 仅有 PASS。覆盖三任务页全部设备完整名称、设备提示、架设名单、国实双通道副名、十标签等宽、选中粗体宽度稳定及左右组名/间距。单轴实际截图已核对；本机字体下窗口宽度为 1686 逻辑像素，文字完整且无重叠。首次运行发现 Column.implicitWidth 只读，已改为分配 width，重新构建和在线回归通过。
- 文档同步当前规范；未改采集编排、锁、协议、处理或保存格式，本轮未重复协程与硬件专项，也未做多屏 DPI 验证。

2026-10-20 落盘分区并入任务页（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-save-section-2026-10-20/`。

- SaveSection.qml 仅有 TaskPage 一个调用者，直接将本地保存开关、目录选择和说明并入 TaskPage.qml，删除独立文件与转交 task 的接线。值与动作仍归 TaskBase，C++、保存路径和格式均未改动。
- 主工程 Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- sim-surface 重建零编译警告，Direct3D11 在线 179 项全部通过，stderr 仅有 PASS；覆盖真实任务页加载、保存设置与日志、各页设置独立和切页保持。实际单轴页截图确认落盘分区显示正常。未新增重复测试，本轮未重复协程或硬件专项。


2026-10-20 世界角计划移入 QML、协程保留 Collector 请求/结果链（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-plan-lock-2026-10-20/`。

- 删除 BeamPlan/RunPlan 及 C++ 角度/预览缓存。各官邸 QML 持输入，查询所选 GMB 的纯角度转换并监听标定变化；三个协程按输入顺序生成 Collector，验完全部目标才 prepare/移动。保留等待器、begin 入口验型、实际位形回读、DAQContext、取消和消费链。删除 canWriteMounting，共用 lockMatches/canEngage 两级校验。
- 主工程 Release 清理整编及最后 QML 增量核对 /W4 零编译警告；68 个单头 /W3 零诊断；qmllint 仅既有 3 条提示。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。配置阶段 Qt 可选 TaskTree 缺包提示不属于编译警告。
- device_lifecycle 11.91 秒、task_sequences 55.36 秒均通过。覆盖两级锁谓词、离线标定及持有者/异令牌/空令牌、全部任务最后一束超行程时不提前 prepare、错误束数/非有限角拒绝、非零安装角下世界目标与实测结果换算、运行输入快照、三种完整顺序和 sessionTime/sync 边界、取消/失败保留完成卡。
- sim-surface 最终重建零编译警告，Direct3D11 在线 195 项全部通过，stderr 仅 PASS。覆盖 QML 输入/预览独立、修改方位/高度/安装角后重算、输入顺序保留、三个生产开始按钮传入世界角列表并启动/停止对应协程，以及原有数据/保存/图表/日志/页面回归。循环任务截图已核对。按钮测试先修正内部文字项误选，再以目标任务页定位按钮，并等虚拟云台有效位形回报后启动；没有改变生产 prepare 的未回报拒收规则。
- 此目录早期无 final 前缀的构建/设备验证仅覆盖验锁调整，不作为完整改造的通过依据。删除头文件后曾因专项构建缓存仍列旧头而失败，重新配置后构建及测试通过。未改协议、保存格式或硬件行为，未做实机测试。


2026-10-20 DAQ Collector 工厂命名统一（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/daq-collector-factory-2026-10-20/`。

- DAQ 族接口与模板实现改为 collectorFor(accumSec, context)，任务、单卡测试协程及专项探针同步调用，删除旧 acquire 入口。相关注释明确“只生成原型，等待器经 begin 提交启动”；型号工厂 makeAcqCollector、验型、消费和结果返回均保持原行为。
- 主工程 Release 清理整编 /W4 零编译警告；68 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 11.85 秒、task_sequences 55.38 秒均通过，覆盖型号错配、请求/结果上下文、三种编排、同步与会话边界，以及取消/失败保留已完成帧。sim-surface 重建零编译警告，Direct3D11 在线 195 项全部通过，stderr 仅 PASS，包含三个真实任务按钮和单卡采集链。没有新增与实现同义的改名测试；未做硬件实测。

2026-10-20 安装标定直接写口与 QML 成功日志（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-qml-2026-10-20/`。

- 删除 applyMounting/onApplyMounting。QML 一次提交三个角至 bool setMounting，仅成功时记录格式化文案；族基在验锁拒绝处直接发射现有 Handle 日志信号。具体云台保留 Qt 参数转换，原有写入通知和锁规则不变。
- 主工程 Release 清理整编 /W4 零编译警告；68 个单头 /W3 零诊断；qmllint 仅既有 3 条提示。主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。首次整编因已打开的主程序占用 exe 而链接失败，正常关闭后重新清理整编通过；首次日志保留为 main-build-locked.log。
- device_lifecycle 12.13 秒、task_sequences 56.87 秒均通过；新增断言验证族入口每次拒绝只记录一次，C++ 成功写入不生成界面操作日志。原有三种任务编排、取消保帧、类型检查和生命周期回归保持。
- sim-surface 重建零编译警告，Direct3D11 在线 217 项全部通过，stderr 仅 PASS。新增 22 项覆盖三种实际标定页面的 Qt 写口、整体提交与成功文案，以及真实虚拟设备锁下的拒绝/解锁重试，失败不误报成功。未连接真实硬件。

2026-10-20 云台手动命令及成功日志移入 QML（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/gimbal-command-qml-2026-10-20/`。

- 世界角按钮通过 worldAngles 换算后调用 bool issueGoTo，删除 goWorld/goGimbal 与 on* 包装及定位链 what；停止直接用 bool issueStop。共用发送函数的型号手动命令同步改由 QML 根据结果记录成功。下层只报告实际失败；补齐网口/串口/虚拟句柄的发送失败诊断，未改变协议、任务与 Collector 链。
- 主工程 Release 清理整编 /W4 零警告；68 个单头 /W3 零诊断；qmllint 仅原有 3 条提示。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 11.93 秒、task_sequences 55.89 秒通过，新增串口非法长度/未连接、虚拟指令非法格式及失败后可再次发送且底层成功静默的检查。专项首次编译遗漏 SerialHandle 必需的收包回调构造参数，补齐测试构造后通过，首次构建日志保留。
- sim-surface-final 为通过依据：Direct3D11 在线 263 项全部通过，构建零警告、stderr 仅 PASS。真实三型号 QML 覆盖离线/超行程拒绝，视强/铭辰 20 个手动操作只报一次失败；虚拟云台验证占用拒绝、QML 成功仅一次、非零安装角下世界目标实际到位以及停止。初次测试误将两个分区折叠按钮当作命令，改为按业务按钮名称定位后通过；早期 sim-surface 目录保留失败记录。未连接实机，物理串口短写和网口写入错误分支仅经代码检查与编译验证。

2026-10-20 安装标定专用变化信号（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-signal-2026-10-20/`。

- GMBDeviceBase 以 protected 纯虚函数声明 mountingChanged，模板继承，三个官邸在 Q_SIGNALS 中 override。族基整体写入后发一次，拒绝不发；QML 计划预览直接监听。删除 DeviceBase::taskSettingChanged 及速度写口的多余发射；速度原有属性通知保留。
- 主工程 Release 清理整编及最终增量核对 /W4 零警告；68 个单头 /W3 零诊断；qmllint 仅既有 3 条提示。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 12.33 秒、task_sequences 56.79 秒通过；漏写 onStream/decodeStream 的两个负向编译仍由对应纯虚钩子触发 C2259。sim-surface 构建零警告、Direct3D11 在线 267 项全通过，stderr 仅 PASS：三型号成功标定信号各一次、虚拟设备锁拒绝不发、速度专用通知保持，以及真实计划表只响应标定变化。未连接真实硬件。

2026-10-20 完整标定载荷与完成回调精简（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-value-2026-10-20/`。

- mountingChanged 改带完整 WorldModel，QML 直接消费通知值；创建时经 mounting 属性取得初值，删除三个标量读口。WorldModelQml 在业务层注册只读角度与换算方法，算法层不依赖 Qt，设备上的 worldAngles 转交接口已删。DAQ/GMB begin 改为 std::move(done) 直接交入 start，具体份额上转与 std::function 签名适配由标准库承担；angleConfiguration_ 保持本轮之前的实现。
- 主工程 Release 清理整编 /W4 零警告；69 个单头 /W3 零诊断；qmllint 仅既有 3 条提示；8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 12.20 秒、task_sequences 56.76 秒通过，覆盖两族完成回调、取消/失败保帧及三种完整编排；漏写两个流钩子的负向编译均以对应 C2259 拒绝。sim-surface-final 的 Direct3D11 在线 277 项全部通过，构建零警告、stderr 仅 PASS。新增测试通过刻意不同于设备当前值的通知载荷，验证真实标定框和计划表无需回读；另查历史载荷保值与页面重建。首轮 sim-surface 发现三个输入框缺少必填 value 初值，补齐后重跑通过。未连接真实硬件。

2026-10-20 绘图模板与创建配置归官邸（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/gimbal-chart-template-2026-10-20/`。

- 删除 GMB 的 angleConfiguration_、配置读口及相关构造参数。三个云台直接从型号常量生成完整 chartTemplate；采集卡同样随模板交入固定规格。DeviceBase 只声明页面/参数契约，Workbench/DevicePage 原样装配。旧 chartsQml、设备绘图配置属性与 QML 回读接线已删除。
- 主工程 Release 清理整编 /W4 零编译警告；最后去除无用 include、整理代码后增量构建同样零警告。69 个单头 /W3 零诊断；qmllint 与既有 3 条提示一致；最终主程序离屏 8 秒存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 11.89 秒、task_sequences 55.44 秒均通过。两项负编译检查分别因缺少 onStream / decodeStream 以 C2259 拒绝实例化；测试替身补齐新模板契约，未以另一个缺失虚函数掩盖原有约束。
- Direct3D11 在线 294 项通过：七台设备完整模板装配、三型号角度图配置、旧配置属性删除、隐藏历史/曲面恢复、任务和日志链均正常。最终探针构建零警告、stderr 仅 PASS，已查看本次 2D/3D 截图。首次运行也通过，但测试变量遮蔽产生一条 C4456，改名后重建重跑；最终记录为 sim-surface-final，早期记录保留。未连接真实硬件。

2026-10-20 云台到料时刻原值传到绘图器（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/rx-time-boundary-2026-10-20/`。

- onStream、排队 lambda、publishPose 和三种云台的 anglesReady 全程按值传 RxTime。AngleChartItem::append 接收 RxTime，仅在写入横轴点时转换 double 秒；旧数值时间入口已删除。RxTimeQml 只注册原类型供 Qt/QML 持有，不增加字段、转换口或中间时间类型。相关旧注释已整理。
- Release 清理整编 /W4 零警告；70 个单头 /W3 零诊断；qmllint 仅原有 3 条提示；8 秒离屏启动存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 11.80 秒、task_sequences 55.81 秒均通过。新增 Handle → Device → GMB → GUI 队列专项：投递完成后修改测试源时刻，处理队列时原 RxTime 仍精确保留，且实际发布线程为 GUI。不开放生产私有入口。漏写 onStream/decodeStream 两项负编译检查仍按预期以 C2259 失败。
- Direct3D11 在线 296 项通过、构建零警告、stderr 仅 PASS。QML var 转回 C++ 后仍为 RxTime 类型，包含微秒以下原生刻度的时刻完全一致；实际角度图接线、隐藏历史、三种云台读数与任务链保持通过。未连接真实硬件。

2026-10-21 真实/虚拟风廓线存储统一（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/wind-profile-unit-2026-10-21/`。

- `VerticalWindProfilePtr` 统一真实反演、虚拟真值、绘图和保存；帧内 RxTime 与 vector<WindLayer> 按值存储，环只持整帧 const 份额。删除风羽分离数组、虚拟整段历史的逐拍拷贝及 ENU 重复存储。源码测试覆盖环覆盖/析构保活、精确到料时刻、已知 ENU 反演与跨零风向插值，实际风 JSON 字段保持。
- Release 清理整编 /W4 零警告；72 个单头 /W3 零诊断；qmllint 仅原有 3 条提示；8 秒离屏启动存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- wind_profile 0.02 秒、collector_data 0.02 秒、spectrum_save 0.22 秒、device_lifecycle 11.95 秒、task_sequences 55.36 秒均通过。进一步的层表布局优化、阻塞采样、角度历史和退出等待未实施；未连接真实硬件或执行长时间压力试验。
- 最终主程序增量构建同样 /W4 零警告，补入原生时钟最小刻度后的 Collector 测试通过，最终 lint/8 秒冒烟与基线一致。Direct3D11 在线 **307 项全部通过**：实际四类 worker 的五路风产品经排队信号交出同型帧，QML 保留同一对象/数组和原生时刻，风羽与真值页隐藏收数后实际画出。已查看两张风羽截图。最终在线证据为 `sim-surface-verified/`，构建零警告、运行 stderr 仅 PASS；前一轮 `sim-surface-final/` 有一项像素统计失败，因测试写死边距排除了最右侧风羽，改用实际绘图区后重跑通过，未为此修改生产代码。早期 main-incremental 的编译失败为整理时漏留 SimCardDevice 三个覆盖口，恢复后清理整编通过；wind_profile 初测误用半门距预期，纠正为既有 (k+1) 门距后通过。失败记录保留，不作为验收依据。


2026-10-21 等间隔 ENU 风廓线（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/wind-enu-grid-2026-10-21/`。

- 删除 WindLayer；整帧按值保存 RxTime、起始高度、正层间距和 vector<LinAlg::Vec3>，高度为 start + i × step，不按 N−1 求间距。反演直接输出 ENU，虚拟源直接填最终网格，采样直接定位邻点，风羽直接使用水平分量。文件字段保持，在保存边界才生成风速/风向/高度。
- 本轮 Release 清理整编及最终增量 /W4 零警告；72 个单头 /W3 零诊断；最终 qmllint 保持 3 条基线；最终 8 秒离屏存活且 stderr SHA-256 与基线一致。
- 最终 wind_profile 0.03 秒、collector_data 0.02 秒、spectrum_save 0.21 秒、device_lifecycle 11.83 秒、task_sequences 55.49 秒全部通过。专项包括小数网格精确节点、相邻缺测、单层/空帧、负/零/非有限步长、径向投影、跨北风向插值、环寿命及实际风文件缺测 NaN 与高度保存。
- Direct3D11 在线 310/310，最终探针构建零警告、stderr 仅 PASS。新增生产图元检查验证四方向来风、垂直风不影响水平风羽形状/颜色，以及单层静风与缺测区分；原五路 worker 产物、QML 原帧/数组共享、隐藏恢复与任务页面均通过。已查看风羽与真值截图。首次在线构建的一条测试变量遮蔽 C4456 已改名消除，最终证据为 online-final-build.log 和 sim-surface/。
- 未连接真实硬件，未测长期性能；阻塞采样、角度历史和退出等待未改。

2026-10-21 WorldModelQml 与几何模型同文件（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/world-model-qml-merge-2026-10-21/`。

- WorldModelQml 原类体完整移入 GimbalModel.h，保留值类型登记、三个只读角度与 gimbalAngles，删除独立头与设备引用。模型头直接依赖 Qt Qml；主程序和在线探针的注册头搜索路径、Collector/风廓线测试的依赖同步更新。生成的 qmltypes 指向 GimbalModel.h，无重复注册。
- Release 清理整编 /W4 零编译警告，71 个单头 /W3 零诊断；qmllint 保持原有 3 条基线。8 秒离屏存活，stderr SHA-256 与基线一致。配置阶段报告 Qt6QmlAssetDownloaderPrivate 缺少 Qt6TaskTree，本轮未处理该安装依赖提示；生成、编译、链接和运行均成功。
- wind_profile 0.04 秒、collector_data 0.01 秒、spectrum_save 0.22 秒、device_lifecycle 11.98 秒、task_sequences 55.50 秒全部通过。Direct3D11 在线 310/310，探针构建零编译警告、stderr 仅 PASS；涵盖三个云台的标定载荷、只读角度、非零安装姿态下的世界角定位、任务计划预览及实际页面装配。无换算行为变更，未连接真实硬件。

2026-10-21 RxTime 登记与类型定义同文件（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/rx-time-qml-merge-2026-10-21/`。

- 将 Q_DECLARE_METATYPE(RxTime) 与 RxTimeQml 原注册体合入 RxTime.h，删除独立 RxTimeQml.h；GMBDevice 和 AngleChartItem 直接包含类型定义头。RxTime 仍为 system_clock::time_point，不加字段、转换口或中间存储；声明与登记同处的头直接依赖 Qt Qml，落盘测试构建依赖随之对齐。生成的 qmltypes/注册代码指向 RxTime.h，旧头引用全部清除。
- Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 保持原有 3 条基线；8 秒离屏存活，stderr SHA-256 与基线一致。配置阶段仍有 Qt6QmlAssetDownloaderPrivate 缺少 Qt6TaskTree 的提示，生成、编译、链接和运行成功，本轮未改安装环境。
- wind_profile 0.04 秒、collector_data 0.01 秒、spectrum_save 0.21 秒、device_lifecycle 11.98 秒、task_sequences 55.44 秒全部通过。Direct3D11 在线 310/310，构建零编译警告、stderr 仅 PASS；实际验证 GUI 队列保留已取定时刻、QML 保留 RxTime 原类型和微秒以下原生刻度，以及角度绘图器仍仅接收 RxTime。未连接真实硬件。

2026-10-21 风廓线登记与数据定义同文件（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/wind-profile-qml-merge-2026-10-21/`。

- VerticalWindProfilePtr 的元类型声明与 VerticalWindProfileQml 原注册体合入 VerticalWindProfile.h，删除独立注册头，七处调用方直接包含数据定义头。主程序及在线探针增加该目录的注册头搜索路径，生成的 qmltypes/注册代码正确指向 VerticalWindProfile.h；不增加状态、数据拷贝或转换接口。其他 QML 文件未改，六份薄壳的暂缓范围已写入待办。
- Release 清理整编 /W4 零编译警告；69 个单头 /W3 零诊断；qmllint 保持原有 3 条基线；8 秒离屏存活，stderr SHA-256 与基线一致。
- wind_profile 0.04 秒、collector_data 0.01 秒、spectrum_save 0.23 秒、device_lifecycle 12.02 秒、task_sequences 55.40 秒全部通过。Direct3D11 在线 310/310，构建零编译警告、stderr 仅 PASS；包含实际五路 worker 风廓线产物、QML 原帧/数组共享与原始时刻保留，以及风羽、真值图、隐藏恢复和任务页面接线。未连接真实硬件。


2026-10-21 QML 创建模板统一与六份薄壳清理（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-template-assembly-2026-10-21/`。

- 绘图、设备分区与任务主区/计划区统一使用 QmlTemplate（source、properties）。族层组织公共分区及顺序，官邸提供页面和创建参数，Workbench/DevicePage 原样装配。TaskPage 创建计划输入页后才将 plan 接给预览；三个计划输入文件和三个 run 函数体与改动前逐项比对未变。六份薄壳已删除，旧 URL 接口和 net/netCard 读口已清除；生成的 qmldir 不再包含六个旧类型，审计结果见 source-audit.json。
- 主程序 Release 清理整编及最终增量 /W4 零编译警告；70 个单头 /W3 零诊断。最终 qmllint 与原有 3 条提示一致；最终 8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- device_lifecycle 11.84 秒、task_sequences 55.54 秒均通过；两个负向编译检查分别因缺少 onStream / decodeStream 出现对应 C2259，没有被模板接口缺失掩盖原约束。本轮未修改 Collector/worker/算法/文件格式，未重复相应数据专项。
- Direct3D11 在线 **333/333**，最终构建零警告、运行 stderr 仅 PASS。新增检查覆盖七台设备的分区顺序和参数、四个网口页借用不同 net 且保持 C++ 所有权、实际端口输入写入与通知回读，以及三个预览借用各自计划页和正确的罗盘路径样式。既有输入/安装角变化重算、三种任务开始停止、图表与页面寿命回归保持通过，已查看三张任务页截图。
- 最终在线构建依据为 online-final-build.log，首次 online-build.log 的测试变量遮蔽 C4456 已改名消除。未连接真实硬件，未修改设备实例数量、协议和对象销毁顺序。


2026-10-21 UI 目录与装配边界整理（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/ui-directory-boundary-2026-10-21/`。

- 公共基础输入/收缩分区移入 UI/Controls，绘图库移入 UI/Chart，创建描述移至 UI/QmlTemplate.h。UI/Workbench 负责完整设备/任务页、Rail 与 LogSection；TaskPage 整页移入该层，具体计划与预览留在 Task。业务与基础组件不引用工作台装配组件；SoleOwner 及其两处使用不变。
- source-audit.json 对照迁移前的 116 个生产文件，确认只有路径和整行注释变化。43 个 QML 文件的名称唯一，qmldir 条目集合与迁移前完全一致，仅排列顺序随源码路径改变；资源地址、三个计划输入页和独立协程保持。
- 最终主程序 Release 清理整编 /W4 零编译及 MSBuild 警告（main-final-build.log）；70 个单头 /W3 零诊断。最终 qmllint 仍为原有 3 条提示，工具基线只更新文件路径。最终 8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 333/333 通过，探针重新构建零编译警告，运行 stderr 仅 PASS；覆盖七设备与三任务页面、输入/计划预览、日志源与历史隔离、图表隐藏恢复及页面销毁，已检查实际任务页和曲面截图。
- 首次 main-build.log 留有两条指向旧 shader 路径的 MSB8064 依赖提示；新工程和 shader depfile 已使用新路径，重新配置并清理整编后消失，未修改警告策略。未连接真实硬件，未改业务数据、协议或对象销毁顺序。
- 设备专项重新配置/构建通过，device_lifecycle 11.82 秒、task_sequences 55.36 秒通过；本轮未改流钩子或概念约束，未重复负向编译及数据算法专项。
- 独立 rhi-spectrum 从新目录重新配置/构建，450×200 的 Direct3D11 自测 114/114 通过，构建零编译警告；共享头、QML 与 shader 路径均由真实程序验证，未重复全部网格规格的性能测试。


2026-10-21 任务业务分区收回 Task（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-business-sections-2026-10-21/`。

- 纠正上一轮整页搬迁时的业务越界：TaskBase 提供 selectionTemplate()/saveTemplate()/runTemplate()，对应 Task 下的设备选取、落盘与运行控制 QML；输入、事件与启动参数组装随业务收回。UI/Workbench/TaskPage 只加载模板、装配侧栏/日志，并将同一计划对象借给预览与运行分区；日志直接监听任务，不增加中继或数据副本。
- source-audit.json 确认三个计划页和三个具体任务头与改动前逐字一致，顶层任务页不再读取业务字段或调用任务动作，Task 不引用工作台组件。46 个 QML 名称唯一，新分区经既有 CMake 自动收集，不新增构建特例。
- 主程序 Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 无错误，仍为原有 3 条提示；8 秒离屏存活且 stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 **352/352**，构建零编译警告、运行 stderr 仅 PASS。新增检查覆盖真实选择/保存/时间输入写入、页面设置独立、分区顺序与无重叠、预览和运行共享同一 plan、开始时读取最新计划并拒绝非有限角度，以及实际停止按钮取消协程并放锁。原有图表、日志和页面寿命回归保持通过，三张任务页截图已核对。
- 设备专项重配/构建零警告，device_lifecycle 11.79 秒、task_sequences 55.40 秒通过。未连接真实硬件；未改协议、Collector、worker、文件格式、流钩子或绘图器，本轮未重复对应数据算法、负向编译及独立曲面专项。


2026-10-21 Task 统一分区列表与计划接线（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-section-list-2026-10-21/`。

- TaskBase.sectionTemplates() 统一提交设备选取、官邸计划、落盘、运行控制及顺序；删除 selectionTemplate/saveTemplate/runTemplate，planTemplate 收为族层 protected 契约、官邸 private 实现。Task 分区仅增加 provider/consumer 两种 planRole，普通分区无标记；通用 QmlTemplate 和 Device 模板不变。
- TaskPage 只通过一个 Repeater 装配列表，provider 的唯一实例交给预览与 consumer；使用 Loader 已有 source 避免组件完成与 plan 就绪通知导致重建，不增加启动状态或通用依赖框架。Workbench 只交日志源、主区模板和分区列表。
- source-audit.json 确认三个计划输入页与三个协程内容和改动前一致，具体任务头仅收紧计划工厂访问范围；顶层无具体业务分区字段，通用模板不变。旧接口、接线、注释与当前说明同步清理。
- 主程序 Release 清理整编 /W4 零编译警告；70 个单头 /W3 零诊断；qmllint 无错误且保持原有 3 条提示。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 **368/368**，最终构建零编译警告、stderr 仅 PASS。新增 consumer 在前、provider 在后的实际页面测试，计数确认计划与运行分区各创建一次、运行创建时已有 plan、预览和运行共用原对象、编辑后不重建、显示顺序服从列表以及销毁完整释放。原有真实输入、启动停止、日志、数据与图表回归保持通过；已查看任务页截图。
- 最终证据为 online-final-build.log 与 sim-surface-final/。首轮 sim-surface/ 的两个旧日志测试沿 QObject 子树漏找 Repeater 委托，已改为沿视觉树定位后重跑通过；未为测试修改生产业务组件。未连接真实硬件；本轮未改协程、设备生命周期、数据算法或绘图器，不重复对应专项。


2026-10-21 设备与任务公共页面合并（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-page-2026-10-21/`。

- 删除 DevicePage.qml/TaskPage.qml，统一为 WorkbenchPage.qml；主区使用 viewTemplate，直接交入已有 Handle 或任务 logSource，删除页面的 device/charts 参数。创建时交 mainMinWidth/mainMargin，设备保持 480/0、任务 560/12，侧栏与分隔线保持。
- 无 provider 的主区直接加载；有 provider 时只创建一份计划，预览和 consumer 共用它，主区与分区都用 Loader 已有 source 避免重复创建。不改通用 QmlTemplate、不增加接线框架；source-audit.json 确认 Task/Device 业务代码与模板不变，设备 QML 只有旧注释更新。45 个 QML 名称唯一，生成的 qmldir 已删除两种旧页面。
- 最终主程序 Release 清理整编 /W4 零编译及 MSBuild 警告（main-final-build.log）；70 个单头 /W3 零诊断；qmllint 无错误，保持原有 3 条提示。8 秒离屏存活且 stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。首次 main-build.log 的清理/链接失败来自旧主程序占用 exe，正常关闭该实例后整编通过。
- Direct3D11 在线 **407/407**，最终探针清理整编及增量构建零编译/MSBuild 警告，运行 stderr 仅 PASS。检查七设备与三任务实际主区各加载一份、直接接各自日志源、十页主区几何和侧栏宽度保持；consumer 在前、provider 在后的真实业务页中计划/预览/运行各创建一次，预览与运行共享计划，编辑后不重建，销毁完整释放。三种实际启动/停止、日志、图表与页面寿命回归保持通过，已查看任务页截图。
- 最终在线证据为 online-final-build.log、online-final-incremental.log 与 sim-surface-final/。首轮 online-build.log 有两条旧 shader 路径的 MSB8064 依赖记录警告，探针清理重建后消失，未修改源码构建规则或警告策略。未连接真实硬件；本轮未改设备生命周期、协程序列、数据处理和绘图器，不重复对应专项。

2026-10-21 Workbench 直接实例化公共页面（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-direct-page-2026-10-21/`。

- Workbench 的 Repeater 直接创建 WorkbenchPage，pages 删除 page 地址和 props 包装，标签与五项页面参数同层存放。删除外层 Loader、item 判空、尺寸中转和动态属性检查，保留显式最小宽度上报、全部页面常驻以及独立的 statuses 更新。
- source-audit.json 对照 `3b1bf8c`，确认生产代码仅修改 Workbench.h/Workbench.qml；WorkbenchPage、内部模板加载、provider/consumer 接线、任务与设备业务均未改。设备 480/0、任务 560/12、侧栏 400 和分隔线 1 的布局保持。
- 主程序 Release 清理整编 /W4 零编译及 MSBuild 警告；70 个单头 /W3 零诊断。qmllint 零警告、零错误，原有三条 Loader.item 属性提示随间接装配删除而消失，工具基线清空；三个计划页原有 unused-imports Info 保持。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 **428/428**，探针构建零编译及 MSBuild 警告，运行 stderr 仅 PASS。新增检查确认十页直接归页面栈、窗口收到最大页面最小宽度，以及切页、任务启停、设备状态刷新后各页及主区仍为原实例。已有计划只创建一次、预览与运行共享、实际输入/启停、日志和图表回归通过，已查看单轴和蛇形页截图。
- 探针配置仍有本机 Qt6TaskTree 缺失与 GuiPrivate 版本绑定两项既有提示，配置、编译和运行成功，未修改安装环境或关闭提示。未连接真实硬件；未改设备生命周期、协程序列、数据处理或绘图器，不重复对应专项。

2026-10-21 标签直接绑定业务状态（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-state-binding-2026-10-21/`。

- pages 保持恒定并借出 statusSource，设备来源为 DeviceBase、任务来源为 TaskBase；Handle 仍只作为设备日志源。CollectionTab 直接绑定状态生成颜色和提示，删除 Workbench 的 statuses_/refresh()/devices_、相关状态连接和 C++ currentPage，当前页由 Workbench.qml 单独持有。
- DeviceBase 增加只读 isOpen/isLocked/status 属性，直接读取原 Handle 和锁槽，共用无参 statusChanged；原三处发射位置和触发顺序不变，没有新增状态字段或信号中继。source-audit.json 对照 `dda8af5` 确认 TaskBase 的排队收尾、DeviceHub、WorkbenchPage 内部模板和计划接线原样保留；设备、任务、引擎的声明依赖顺序保持。
- Release 清理整编 /W4 零编译及 MSBuild 警告；70 个单头 /W3 零诊断；qmllint 零警告零错误，三个计划页原有 unused-imports Info 保持。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 **465/465**，探针构建零编译及 MSBuild 警告、stderr 仅 PASS。读取实际状态点和 ToolTip，验证初始状态、虚拟设备连接、三种任务取得锁时的占用者/运行状态、停止恢复、卡断开导致任务经排队收尾结束、云台断开；无关设备标签没有颜色/文字变化。另验只读属性通知契约、旧接口删除、QML 当前页、恒定 pages 及页面常驻身份，原有计划/日志/数据/绘图回归保持通过，已查看环形任务页截图。
- 设备专项重新配置与构建通过，device_lifecycle 11.88 秒、task_sequences 55.39 秒全部通过，覆盖收包/worker 停止、销毁顺序、取消和三种编排的实际消费链。流钩子和 concept 未改，本轮未重复负向编译。
- 探针配置仍有既有 Qt6TaskTree 缺失及 GuiPrivate 版本绑定提示，配置和运行成功，未关闭提示。未连接真实硬件，未改数据算法和绘图器，不重复对应专项。


2026-10-23 云台行程参数与预览边界整理（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/gimbal-travel-2026-10-23/`。

- GMBDevice 删除四个行程成员、getter 及构造参数，三个官邸删除范围 Q_PROPERTY。定位区及铭辰控制区从官邸模板按值接收范围；族层仅组织三个分区顺序。预览调用官邸只读 withinTravel，复用创建 Collector 与手动发令的型号判据，不创建 Collector、不启动任务；型号常量仍为范围来源。
- Release 清理整编 /W4 零编译与 MSBuild 警告，注释收尾后增量构建通过；70 个单头 /W3 零诊断；按 CMake 参数运行 qmllint 零警告、零错误，三个计划页既有 unused-imports Info 保留。8 秒离屏存活，stderr SHA-256 与基线一致（47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865）。
- Direct3D11 在线 **488/488**，构建零警告、运行 stderr 仅 PASS。新增检查三型号实际定位页、铭辰扇扫页的范围与初值，范围属性已从设备删除，查询接受边界、拒绝越界和非有限角度且不改设备状态或写日志。真实任务预览切换三种云台，正确区分负俯仰余量并在合法输入恢复后更新；原有离线/越界手动发令、三任务启停、日志、页面常驻和图表链路保持通过。
- 设备专项 /W4 /WX 构建通过；device_lifecycle **11.95 秒**、task_sequences **55.42 秒**通过。缺失 onStream / decodeStream 的两个负向目标均以对应 C2259 拒绝，不因新增定位模板契约误判。source-audit.json 确认 QML 无 Collector 工厂调用，任务协程、TaskBase、DeviceBase、DeviceHub 和 Workbench 装配/寿命代码未改。
- 未连接真实硬件；硬件参数、长期运行、跨屏 DPI 与显卡丢失恢复仍按既有待办安排。

2026-10-23 主线程定时取数与角度历史接通（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/main-thread-sampling-2026-10-23/`。

- SimCardHandle 收命令时固定 RxTime 起止窗口，主线程 PreciseTimer 到点同步取 QML 角度图与场景历史，再排队交 Handle 工作线程合成。后台只持角度值、探测器参数及 const 风场帧份额，不回访设备或 QML；缺数据静默不产帧，不增加阻塞取数、超时封装、退出排空或预析构状态。
- 删除 currentWorld/latestWorld_/worldGate_，并按后续指示删除 publishPose 薄转发，onStream 的主线程投递体直接换算并发 anglesReady。原 RxTime 到图表边界保持；图表保存精确时间，设备只以 QPointer 借用。型号配置按现有最长累积保留一小时历史，显示窗仍两分钟。SceneSlot 改主线程值持有并删除锁；虚拟请求号随命令/结果传递，新 Collector 拒绝取消或重试前的结果，文件格式和真实卡协议不变。
- 主程序 Release 清理整编 /W4 零编译及 MSBuild 警告（release-build.log），最终薄转发内联后增量构建零警告（main-build-final.log）；70 个生产单头 /W3 零诊断（header-report-final.log）；qmllint 零警告、零错误。最终 8 秒离屏存活，stderr SHA-256 与基线一致：47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865。
- 生命周期专项 /W4 /WX 构建通过，最终 device_lifecycle **18.37 秒**、task_sequences **55.38 秒**均通过。新增真实路径检查覆盖 GUI 阻塞后原累积窗口不滑动、主线程查询与后台交付、窗内角度/风场变化、高频回报的累计帧数取整、缺输入静默、取消/替换/断开、弱源销毁，以及主线程不泵事件时的后台退出和旧结果拒绝。两个负向目标均以对应 C2259 拒绝遗漏 onStream / decodeStream。
- Collector、风廓线、功率谱保存专项重新构建 /W4 /WX 零警告，全部 CTest 通过（0.01 / 0.04 / 0.22 秒）；Collector 夹具保留非对齐字节输入并新增请求号隔离检查。未重复无关性能基准。source-audit.json 核实 Task、DeviceBase/HandleBase、真实卡及保存实现不变。
- Direct3D11 在线 **489/489** 通过，最终探针构建零警告、stderr 仅 PASS；真实 QML 历史源驱动连续出谱，原有平顶、隐藏恢复、三种任务和页面销毁验证保持通过，已查看实时曲面截图。最终证据为 sim-surface-final/ 和 online-build-final.log。首轮在线夹具同时创建两份角度图，临时图销毁使借用源失效；已调整夹具创建顺序后重跑，未为测试增加生产回退缓存。早期生命周期夹具的信号量谓词重复取票问题也已修正，最终结果以 lifecycle-ctest-final.log 为准。
- 未连接真实硬件，未进行一小时实时时长的浸泡测试；硬件阻塞唤醒和长期运行仍在既有实测范围内。

## 2026-10-23：QML 官邸管理设备（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-device-hub-2026-10-23/`。

- Release `--clean-first --parallel 4` 全量构建成功，/W4 零警告；71 个跟踪生产头分别 /W3 编译，零诊断。
- 按 CMake 参数运行 qmllint，零警告，与基线一致；8 秒离屏进程存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- `device_lifecycle` 与 `task_sequences` 均通过（18.41 / 55.54 秒）。新增运行中先删除借用设备的检查；原来的回调等待、取消、已完成帧消费和三种独立束序保持。
- sim-surface /W4 构建成功，Direct3D11 在线 534 项通过，stderr 只有 PASS。验证实际 QML 父对象拥有 final 业务对象、顶层不接内部指针、预览只接模块、日志单次转发、QML 发起任务、删除 QML 云台/采集卡模块时取消并撤销借用，以及整棵 QML 所有权树释放后无业务对象残留。
- 原有页面几何、十标签、计划只创建一次、真实虚拟卡谱、隐藏恢复和数值检查全部通过；已查看实际单轴页截图。新增/关闭 Tab 交互及真实硬件联调不在本次范围。
- 在线探针曾遇到切回 Surface 时旧帧提前满足 revision 等待条件；改为等待最新帧且准备次数恰好增加一次后，原有高度逐项精确断言通过，未修改生产绘图实现。


## 2026-10-23：QML 设备三级分层与强类型后端（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-device-families-2026-10-23/`。

- DeviceModule → GMBModule/DAQModule → 七个型号 QML；每个末端内部唯一持有精确型号 C++ 后端。工厂返回具体指针并检查 C++ 家族，Hub 的 GMB/DAQ 名单检查 QML 家族；旧设备 C++ 模板及 describe 接口删除。公共布局/日志移入 UI/Page，任务入口继承同一 ModulePage；顶层只摆已有模块。
- Release `--clean-first --parallel 4` /W4 全量构建零编译及 MSBuild 警告（release.log），注释收尾后的增量构建同样通过（release-final.log）；71 个生产头分别 /W3 检查零诊断（headers.log）。CMake 参数 qmllint 零警告、零错误（qmllint-final.txt）；三个计划页既有 unused-imports Info 保持。
- 8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`（smoke-result.json）。首次读取日志时重定向句柄尚未释放，待句柄释放后重新计算同一运行日志，结果一致；未修改应用或基线。
- 设备生命周期专项 /W4 /WX 编译零警告；device_lifecycle **18.43 秒**、task_sequences **55.51 秒**通过。覆盖回调退出后清理、取消/重试/旧消息隔离、已完成帧消费与三种编排序列。source-audit.json 对照 830d978，确认三个任务协程、等待器、运行载体、HandleBase、SimCardHandle 和落盘实现均未改动。
- Direct3D11 在线 **568/568**（online-verified/），探针编译零警告、运行 stderr 仅 PASS。验证精确后端属性接受同型号、拒绝错误工厂返回并发出 QML 错误；七个后端禁止直接在 QML 创建，GMB 名单拒绝 DAQ 模块，每个模块只有一个直接后端子对象，实际元对象父类为 DeviceBase。类型登记没有新增运行时转发层或关闭检查。
- 原有全链数据、图表、页面常驻、日志主线程单次处理、唯一计划接线、任务启动和模块退场检查通过。布局截图补到国耀 640×128 和虚拟卡，已核对公共 DAQControl、连接区、型号扩展区及日志位置；单轴任务页与实时谱图也已查看。页面 QObject 所有者不因可视摆放而转移，销毁模块仍同步撤销任务/虚拟卡借用。
- 初轮类型工具无法识别无 Q_OBJECT 的模板中间层，已把 moc 声明对齐实际元对象父类，普通 C++ 继承链不变；Mczt 的 network 属性补齐后运行、lint 均通过。负向测试改用生产同样的类型绑定来验证错误，不依赖初始化赋值 API 是否发出引擎错误信号；最终负向预期错误由测试捕获。
- 未连接真实硬件；未增加动态 Tab、退出排空或改变采集/计算协议。既有长期运行、硬件、跨屏 DPI 与显卡恢复待办不受影响。

- 探针配置仍报告本机 Qt6TaskTree/可选 Vulkan 头缺失、GuiPrivate 版本绑定，以及 QmlTemplate.js 普通脚本导入作用域的既有提示；配置、编译和运行成功，未关闭提示。

2026-10-23 采前及到点角度查询迁入 QML 官邸（用户定）：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-qml-angle-query/`。

- 删除 GMB angleHistory_、三型号属性读写口、GimbalCharts 反向登记及设备层对绘图头的依赖。prepare 与 sample 共用只在 GUI 线程执行的 readAngles，经自身 QML 所有者、所选云台官邸读图；QObject parent 是既有所有权关系，不另存回调或图窗指针。WorldPoseHistory 登记与模型放在一起，QML 原样转交时刻与整段值。
- 主程序 Release `--clean-first --parallel 4` /W4 零编译/MSBuild 警告（release.log）；71 个生产头 /W3 单头编译零诊断（headers.log）；CMake 参数 qmllint 零警告、零错误，三个计划页既有 Info 保持（qmllint.txt）。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`（smoke-result.json）。
- 设备生命周期专项 /W4 /WX 编译通过；device_lifecycle **18.24 秒**、task_sequences **55.38 秒**通过（lifecycle-build.log、lifecycle-ctest.log）。线程夹具改用真实 QML 函数提供历史；原回调退出、取消、重试、旧帧拒绝、已完成帧消费及三种编排均保持。
- Direct3D11 在线 **581/581**（online-final/），探针编译零警告，运行 stderr 仅 PASS。完整 QML 官邸链保留类型与亚微秒时刻，覆盖窗口边界、非候选拒绝、移除前项不误取、图窗在累积中销毁导致采前拒绝且到点不产帧。原连续谱、平顶、隐藏恢复、日志主线程处理、唯一计划和模块退场回归通过；已查看实时谱图截图。
- 首轮在线夹具提前创建采样图，图表专项注入的乱序人工时刻污染其历史，造成后续实采失败；恢复时间夹具与在线采样图的隔离后重跑通过，没有修改生产历史有效性判断或增加回退缓存。首次失败保留在 online/，最终结果只采用 online-final/。
- source-audit.json 核对旧读写口、反向登记和设备层图表头依赖均已删除；对照 8e2604a 确认 SimCardHandle、HandleBase、RunBase、DAQDevice 与三个任务协程未改。未增加阻塞取数、超时封装、退出状态或排空；未连接真实硬件。


## 2026-10-23：DAQ 启动参数边界与单一预析构链（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-daq-contracts/`。

- 删除 DAQ prepare/prepareAll、族级范围虚接口、connectConsumer 和单卡 save 状态。范围按官邸创建参数交 QML，Collector 在协议边界钳制；国耀 buildStart 下发累积参数。保存开关只归 DAQControl，点击时交入协程快照，具体构造函数直接接 onConsume。
- 预析构只有 PreDestruction 一条逐层清理链；末端首先直接关闭本层资源所有者提供的收包/处理线程，再发 retiring 并清理。删除平行的 stopForDestruction/stopAndWait 链，不增状态位。DAQ 构造失败的 worker 析构兜底保留。
- 主目标 Release `--clean-first --parallel 4` /W4 零警告（release-build.log）；71 个生产头 /W3 全部通过且零诊断（headers.log）。CMake 参数 qmllint 零警告、零错误，三个既有 unused-imports Info 保持（qmllint.log）。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`（smoke-result.json）。
- device-lifecycle /W4 /WX 构建通过；生命周期 **18.42 秒**、三种任务束序 **55.42 秒**均通过（lifecycle-test.log）。新检查覆盖无看门狗启动发送失败拒收、单卡启动保存意图及两帧连续快照，运行中修改目录不影响旧快照；原有回调/worker 等待、取消/重试、旧完成消息与模块退场回归通过。缺少 onStream/decodeStream 的两个负向目标均按预期 C2259 拒绝（negative-results.json）。
- Collector 数据专项 /W4 /WX 构建通过，CTest **0.02 秒**通过；新增 int 极值、零和合法秒数，验证型号钳制、国实固定启动包与安全时限、虚拟卡秒数及重试请求号、两规格国耀的大端 AA01 命令和 makeSelf 保参；原有帧解析和隐式共享回归通过（collector-build/test.log）。
- Direct3D11 在线 **596/596** 通过，构建零警告、stderr 仅 PASS（online-final/，online-final-build.log）。真实四卡页面验证后端不再暴露保存开关和范围属性、创建参数传入正确、复选框只改 QML 状态；原有三任务页与按钮、唯一计划、图表门控、日志线程、模块退场及连续采集均通过。国耀与虚拟卡页面和实时谱截图已查看。
- 未连接实卡。国耀参数从任务级一次下发变为每次采集提交时下发，重复设置对当前累积和首帧生效的影响需硬件验证，已记待办；没有改 FrameID/包序规则或新增看门狗猜测值。

首轮在线断言通过但 stderr 暴露日志专项旧夹具漏传 TaskRunSection 的 required 范围；补齐夹具并增加创建期间无 QML warnings 的断言后重跑通过。首轮保存在 online/，最终结果采用 online-final/，生产组件未增加默认回退。


## 2026-10-23：各资源所有层预析构先自行停线程（用户定）

证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-layer-predestruction/`。

- DAQDevice.PreDestruction 首句 stopWorker，再 cancelTest、接续父层；Device.PreDestruction 首句 stopReceiving，再 teardown、接续父层。末端为保护派生状态而提前关闭线程的调用保持，幂等关闭不能成为本层省略自身职责的理由。只有这两个清理入口与说明调整，没有新增状态位或第二条停止链。
- 主程序 Release /W4 增量重编通过且零警告（release-build.log）；71 个生产头 /W3 单独检查零诊断（headers.log）。CMake 参数 qmllint 零警告/错误，三个既有 unused-imports Info 保持。8 秒离屏存活，stderr SHA256 与基线同为 `47CA71BDBC5056D7D61BE11AA91AAC9B851A282C28F9A92EB2CA210FE1036865`。
- device-lifecycle /W4 /WX 重编通过；device_lifecycle **18.40 秒**、task_sequences **55.56 秒**通过，覆盖回调/worker 退出早于状态清理，以及重复关闭后的取消、解锁和清理只发生一次，原有重试、迟到消息、完成帧消费与三种任务顺序回归通过。本轮未重跑 3D 在线探针，未连接实卡。

## 2026-11-03 网口连接显示精简

2026-11-03 用户定：网口官邸连接区仅保留网卡选择和连接/断开，删除固定 IP/端口说明；PcapForm::connectionParameters() 仅交网卡信息，删除无调用方的 IPv4::toString。型号构参、校验、ARP、收发与关闭不变。

覆盖铭辰、国实、国耀两规格、CDL5 三规格和激光器 UDP 页。Windows 主程序增量构建成功，五官邸 qmllint 目标成功（21 条原有 QObject displayName/subtitle/logSource 类型提示；激光器无此提示）。八秒离屏冒烟存活，无新增 stderr，仅原有 FT_New_Face 字体提示；HandleCore CTest 9/9，12.58 秒。日志：build/build-network-ui.log、build/smoke-network-ui.json；库 build-virtual-all/build-network-ui.log、test-network-ui.log。生命周期测试调用已适配无参工厂，本轮未重跑该完整测试或旧工作台原型。未测 Linux、硬件连接，未推送。

本地固定提交：HandleCore 906b665, TaskCore ad721fa, McztDevice 21f52e8, HfnlDevice a6b43c4, LidarQDevice 2c616a3, cdl5Device aac718b, RayshiningDevice 1f22aec。

## 2026-11-03 串口纯虚契约去重

2026-11-03 用户定：SerialHandle 删除重复的 onRX/onTX 纯虚声明，沿用 Handle 约束。固定本地 HandleCore 0f42c2a，继续相邻源码覆盖；收发、重连和关闭保持。Windows 库 CTest 9/9、主程序增量构建与八秒冒烟通过，未推送。仿真 Handle 的仓库归属仅分析，尚未迁移。

HandleCore 增量构建与 CTest 9/9（12.54 秒），包含 MissingRX/MissingTX 抽象类断言。主程序本地覆盖增量构建无警告错误，八秒离屏存活；仅已有 FT_New_Face 字体提示，新增 stderr 为零。证据：build/build-serial-contract.log、build/smoke-serial-contract.json；库 build-virtual-all/build-serial-contract.log、test-serial-contract.log。未跑 Linux 或实物验证，不声称已从远端拉取本次未推送提交。

## 2026-11-03：串口声明与注释整理（用户定）

SerialConn 删除 Q_DISABLE_COPY，由现有成员维持不可复制、不可移动；测试增加四项类型特征 static_assert。清理库内两个测试及 PelcoDHandle、LaserHandle 的无效继承构造声明；SerialPortInfo 注释明确描述用于枚举展示、不参与身份比较。收发、重连、关闭及协议逻辑均未改。

Windows/MSVC/Qt 6.11.2：HandleCore 增量 Release 构建及 CTest 6/6（4.86 秒）通过；主程序相邻源码覆盖增量构建成功，无 C++ 编译诊断；八秒离屏冒烟存活，只有原有 FT_New_Face 字体提示，无新增 stderr。原 build/Release 可执行文件已更新，启动入口不变。冒烟只终止自身探针，不代表自然退出验证。未测 Linux、ARM 或真实设备，未重跑官邸独立专项。

固定本地版本：HandleCore 5afbfc6、SqafDevice 2b82125、RayshiningDevice e598020；保留相邻源码覆盖，不声称远端可拉取这些未推送提交。证据：HandleCore/build-virtual-all/{build,test}-serial-cleanup.log；本仓 build/build-serial-cleanup.log、build/smoke-serial-cleanup.{json,stderr.log,stdout.log}。本轮不推送、不发 Release。

固定依赖更新后，原 build 自动重新配置及增量构建再次通过（build/build-serial-cleanup-pin.log）；保留既有可选 Qt/Vulkan 配置提示。


## 2026-11-04：Handle 连接入口统一（用户定）

- Handle.start(params)/stop() 改为 open(params)/close()，线程内部仍调用 QThread::start；该线程入口收为 private，避免改名后意外暴露无参数启动。Device 与 LaserDeviceT 删除连接薄转发，isOpen 契约、setOnConsume 安装/清空及采集 start/stop 保留。重连、通知、取消和关闭顺序不变。
- Windows Qt 6.11.2 / MSVC：HandleCore 独立构建、公开头与 CTest 6/6；DeviceCore 独立构建、公开头与 CTest 1/1；SimGimbal Handle 2/2、SimCard Handle 1/1 通过。
- 主程序原 build 增量 Release 成功，build/build-handle-open-close.log；保留既有 Qt 头内 C4702 共 12 条。八秒 offscreen 冒烟通过，build/smoke-handle-open-close.json，只有既有 FT_New_Face 字体提示，无新增诊断。原 build/run_LiDAR_DataACQ.cmd 对应新可执行文件。
- 本轮未重跑全部生命周期/型号测试；Bridge 与 DMA 测试仅同步调用名，未执行 Linux/ARM 或硬件验证。未更新板卡、旧 sim-ui、simonly、Docker 或 Release。
- 依赖固定版本见 modules/README；均为本地提交，使用相邻源码覆盖，不声称远端拉取通过。本轮不推送。
## 2026-11-04：Device.start 在线替换（用户定）

- 准入检查提前，删除运行槽非空拒绝；正时限直接重启看门狗，非正时限停止旧表，覆盖发送失败提前返回。未改变 CAS 完成权、消费链、重连和关闭。
- Windows/MSVC/Qt 6.11.2 主程序增量 Release 构建通过：`build/build-start-replacement.log`，保留既有 Qt C4702 共 12 条。八秒离屏冒烟通过：`build/smoke-start-replacement.json`，只有既有 FT_New_Face 提示，新增 stderr 为零；只终止自身探针，不代表自然退出验证。
- 生命周期探针重新构建；首轮发现旧测试调用被 Device.send 隐藏，改为显式 SimGimbalHandle::send 后通过。CTest `start_replacement` 1/1，1.93 秒，覆盖同锁替换、新时限策略、旧完成消息及在途收集替换。日志 `build/virtual-lifecycle/start-replacement-build.log`、`Testing/Temporary/LastTest.log`。首次旧测试构建目录有两条旧 shader 路径的 MSB8064 提示，后续增量构建通过。本轮未执行其他生命周期分支、Linux 或实物测试。
- 固定本地 DeviceCore 06b83b6，保留相邻源码覆盖；原启动入口及可执行文件已更新，不声称远端拉取验证。本轮不推送、不发 Release，不动板卡。
## 2026-11-04：发送前统一设置看门狗（用户定）

Device.start 的 stop/start 合并为 if/else，统一放到 rawSend 前。Windows 主程序增量构建成功，既有 Qt C4702 仍为 12 条；八秒离屏冒烟无新增 stderr，仅原 FT_New_Face 提示。生命周期探针增量构建及 start_replacement 专项 1/1 通过（1.84 秒），覆盖在线替换、超时策略和旧完成权。证据：build/build-watchdog-before-send.log、build/smoke-watchdog-before-send.json、build/virtual-lifecycle/watchdog-before-send-build.log 及该目录 Testing/Temporary/LastTest.log。原启动入口已更新；固定本地依赖并使用相邻源码覆盖，未测 Linux/硬件，未推送。
## 2026-11-04：发送后设置看门狗、取消发送失败兜底（用户定）

以本条取代上一轮发送前设置：Device.start 保存新请求后调用 rawSend，忽略其返回值，再按新时限 stop/start 看门狗。删除无看门狗发送失败的 CAS 撤销；true 仅表示请求已接受。非正时限请求保留至完成、替换或取消，不自动重试，失败日志仍由 Handle 报告。

Windows Qt 6.11.2 / MSVC 主程序增量构建通过，既有 Qt C4702 12 条。生命周期探针重编及 start_replacement 专项 1/1（1.94 秒）通过，增加无看门狗发送失败仍保留请求、显式取消回调及单卡测试协程取消解锁验证；旧完成权和在线替换回归保持。八秒离屏冒烟通过，无新增 stderr，仅原 FT_New_Face 提示。证据：build/build-start-send-policy.log、build/smoke-start-send-policy.json、build/virtual-lifecycle/start-send-policy-build.log 和 Testing/Temporary/LastTest.log。原启动入口已更新；本地固定依赖、相邻源码覆盖，未测 Linux/实物，未推送。
## 2026-11-04：命令列表发送归 HandleCore（用户定）

Handle 新增 send(QList<QByteArray>) 重载，逐条调用单包 send，首败短路、空列表成功且零发送；Device 删除 rawSend，验锁发送、启动、重试和撤单直接调用 HandleT::send。发送线程、启动返回值、重连、关闭和消费链不变。

Windows/MSVC/Qt 6.11.2：HandleCore 独立增量构建、公开头及 CTest 6/6（4.87 秒），新增列表顺序、空表、TX 拒绝和传输失败短路验证；DeviceCore 独立构建、公开头及 CTest 1/1 通过。主程序增量构建和八秒离屏冒烟通过，保留 Qt C4702 12 条和既有 FT_New_Face 提示，无新增 stderr。证据：HandleCore/build-virtual-all/send-list-build.log、DeviceCore/build-identity/send-list-build.log 及各自 Testing/Temporary/LastTest.log；主程序 build/build-handle-send-list.log、build/smoke-handle-send-list.json。原启动入口已更新，固定本地依赖并用相邻源码覆盖；未重跑完整生命周期、Linux/硬件，未推送。

## 2026-11-04：optional 进料下沉到消费端（用户定）

- Device::onData 不再解引用 onStream 的 optional；Collector::feed 统一判空，非空 optional 继续以 const 引用交给 onFeed。GMB、国实、国耀、虚拟卡和 CDL5 在实际消费处取值，未增加兼容重载、状态或锁。
- run_ 已是 std::atomic<std::shared_ptr<const State>>，teardown 的 exchange({}) 原子摘槽；不改 CAS、消费、重试及取消路径。
- DeviceCore build-identity：Release 构建、公开头独立编译及 CTest 1/1 通过。新增不可复制载荷测试，检查 optional 引用身份、到料时间、空输入不消费、完成冻结。
- TaskCore build-device-aliases：Release 构建、公开头编译及 CTest 2/2 通过。
- 主程序 build/collector-sim-move：构建通过，Collector 数据、GMB 驻留、CDL5 三规格验证 3/3 通过（4.28 秒）。新 CDL5 目标复用官邸原有测试源，不另写一份解析测试。
- 主程序 build/virtual-lifecycle：device_lifecycle_probe 构建通过；start_replacement 专项 1/1 通过（1.95 秒），覆盖在线替换、旧完成消息、取消和重试竞争。未把未执行的其他生命周期项目算入结果。
- Windows 主程序 Release 增量构建通过；仍为 Qt 头内既有 12 条 C4702。8 秒离屏冒烟存活，stderr 仅既有 FT_New_Face failed with index 0 : 2，无新增消息；探针结束由测试脚本终止，不代表正常退出测试。
- 日志：build/build-collector-optional.log、collector-optional-tests-build.log、lifecycle-collector-optional.log、smoke-collector-optional.json；原 build/run_LiDAR_DataACQ.cmd 仍指向同一 Release 可执行文件。
- 六个依赖库固定到本地提交，采用本地源码覆盖构建；没有推送、远端拉取验证、硬件操作或新 Release。

## 2026-11-04：无族设备直接继承 Device

DeviceCore 增加单参数 Device<Handle>，只提供身份、占用、连接生命周期；原有 GMB/DAQ 继续持有带 Collector 的 Core。激光器串口和 UDP 复用同一业务模板；本地温控仓库的 Tcm232Device 直接作为 final。温控页面后续接入。

Windows / Qt 6.11.2 本地固定源码验证：DeviceCore 公开头与 CTest 1/1；TCM232Device 启用后端及仅串口两种构建均通过，模拟串口验证应答分类、地址、验锁、发送间隔和关闭；激光器公开头、9/9 CTest、qmllint 目标通过。主程序 Release 增量构建仍有既有 Qt 头 12 条 C4702，8 秒离屏冒烟存活，仅既有字体提示。未做实物联测。日志 build/device-chain.log、build/smoke-device-chain.json。


## 2026-11-05：温控 Handle 排队发送与桥接部署（用户定）

- HandleCore `4b2479bcd1911298f28ff12f0e78f9e4774acb8c` 增加 Queued 裁决，串口 connSend 供派生协议直接调用。TCM232Device `e48a0a8cdd250a4d9c3a48f4d0abf0402b021ccc` 在 onTX 校验并封帧入队，首条立即，后续与尾条冷却 100 ms，关闭清空队列。QML 保留现有查询轮次、手动命令顺序和整轮图表快照，不用旧值填补缺失回报。
- Windows Qt 6.11.2/MSVC：HandleCore 全模块及公开头构建，CTest 6/6；温控完整专项 1/1（5.39 秒），包含首条/尾条节奏、重连和析构、短写失败、设备及 QML 接收。主程序增量 Release 构建通过，原 build/run_LiDAR_DataACQ.cmd 仍指向同一 Release 程序。8 秒离屏冒烟存活且 stderr 为空，结束由测试脚本终止，不作为自然退出验证。
- 构建诊断保持：完整增量重编中 Qt 头 C4702 共 12 条；CMake 提示 Qt6TaskTree 缺失导致可选 QmlAssetDownloaderPrivate 未找到，不影响构建。未宣称零警告。
- Linux Qt 6.8.3 温控专项 1/1、Bridge CTest 4/4 通过；ARM64 交叉构建、板上模拟转发 68 项及三规格 DMA 模拟验证通过。
- BridgeCore 本地 `bedfffc` 已部署。SD 备份位于 `/media/sd-mmcblk1p1/backup-tcm-paced-20261105`；仅更新 bridge 和 root 归档中的对应程序，三个桥接服务恢复。启动镜像、FPGA、内核、系统库、服务配置、eMMC 均未改，未重启板卡。
- Windows → UDP → 板端串口 → 温控实物一次突发 12 条只读查询全部返回，包括型号、SN 和十项轮询数据；未下发设置/保存/输出开关。接收间隔约 100 ms，长期图表表现仍需继续观察。
- 证据：build/build-tcm-paced{,-final}.log、build/smoke-tcm-paced-final.json；相邻 TCM232Device/build/{build,test}-paced-pinned.log；BridgeCore/build-paced/{deploy.log,archive-verification.json,query_probe.json}。本轮使用本地源码覆盖，非远端拉取；全部仅本地提交，未推送、未发 Release。


## 2026-11-05：温控页面整组查询与手动发送分离（用户定）

温控 QML 删除 pending、queueManual 和逐条发送逻辑，连接后立即提交型号、SN 和状态查询，之后每 1 秒提交完整十项查询。按钮独立调用 query/setParameter/saveParameter 对应业务入口，不再等待或调整轮询；串口发送间隔仍由前轮已部署的 Handle 负责，板端本轮不需更新。每个周期开始前统一提交暂存测量给三图，随后开始新周期；既有缺项和断开清理规则保持。

TCM232Device 本地 907f2b26280be5e27cd082d8a5001b8f75a0c08d：Windows Qt 6.11.2/MSVC 增量构建及 CTest 1/1（5.38 秒）通过，验证整组提交、手动操作独立且无额外回查、1秒周期、三图快照、断开停止及重连不重放。底层串口冷却测试保持通过。主程序原 Release 入口增量构建通过，8 秒离屏冒烟存活且 stderr 为空（由测试结束探针）。证据 build/build-tcm-round-batch.log、smoke-tcm-round-batch.json，以及官邸 build/{build,test}-round-batch.log。仅本地提交，未推送；未重复进行 Linux/ARM 或实物通信验证。


## 2026-11-05：温控冷却缩短至 75 ms（用户定）

TCM232Device 本地 04adc5152df2ad192cf9e46b105d5334047a6588，仅将 Handle 写入后的冷却设为 75 ms；首条立即、末条冷却、断开清队列和 QML 每秒整组查询保持。BridgeCore 本地 83127202fe360e0db092f3e9db97ca1c249cb15e 固定新版温控依赖。

Windows 温控专项1/1（5.39秒）、主程序增量Release构建与8秒离屏冒烟通过，冒烟stderr为空，探针由测试脚本结束。Linux温控1/1、Bridge4/4和板上ARM模拟转发及DMA测试通过。备份后替换板端bridge及root归档，三服务恢复，系统镜像/FPGA/eMMC未改。实物连续60轮每秒10项查询，加型号/SN及两次额外身份查询，共604条全部返回，每轮在下一轮开始前收齐，结束后无迟到回报。

原 build/run_LiDAR_DataACQ.cmd 指向的Release程序已更新。证据 build/build-tcm-paced75.log、smoke-tcm-paced75.json，官邸build/test-paced75.log，以及BridgeCore/build-paced75；板端备份 /media/sd-mmcblk1p1/backup-tcm-paced75-20261105。详细镜像哈希见BridgeCore/VALIDATION.md。仅本地提交，未推送、未发Release；未重启板卡。


## 2026-11-05 设备标签与转台称呼（用户定）

全部设备标签使用功能族与厂家，副标题仅留型号/必要规格；亚安 YS3081 替代此前误认的视强厂家。全部用户可见云台称呼统一为转台，类型、协议与页面装配不改。UICore 等宽标签上限160、窄窗最小96逻辑像素，主副标题省略并悬停全文。现有协议、温控75ms间隔/每秒查询、整轮绘图均未改。

Windows Release 增量构建通过，重编包含全部设备/任务库；Qt头既有C4702警告保留。UICore原build缓存仍指向迁移前Documents，另建build-labels验证，现有CTest 3/3通过（1.87秒）。主程序八秒离屏冒烟存活、无新增stderr，仅既有FT_New_Face提示；测试脚本结束自身进程，不代表自然退出验证。证据：build/build-device-labels.log、build/build-device-labels-final.log、build/smoke-device-labels.json，以及UICore/build/test-labels.log。

原build/run_LiDAR_DataACQ.cmd继续指向本仓build/Release/LiDAR_DataACQ.exe，原地更新，不创建新入口、不发Release、不推送、不部署板卡。保留此前Mczt README及TaskCore DAQDevice.h的未提交工作，不纳入本轮提交。


2026-11-05 风廓线页面（用户定）：统一删除CDL5三规格各ADC页的四束结果等待提示、占位布局与显隐接线；国实双光子、国耀、仿真页原无该提示。固定本地cdl5Device 950a0a92cc588a8494ce4617816f71fae9a7a3e1，保持源码覆盖。Release增量构建和八秒离屏冒烟通过，仅既有Qt C4702及字体提示。证据build/build-profile-note-library.log、build-profile-note.log、smoke-profile-note.json。原启动入口原地更新，未推送。

## 2026-11-05 公共双按钮行

统一设备连接/断开、激光出光/关光及模式切换、单卡与任务启停的双按钮布局。UICore 新增 DoubleButtonRow，仅接收两个 Qt Action，固定 8 像素间距、等宽、整行占满；业务文字、enabled 和调用保持。

- UICore Release 构建及 CTest 3/3 通过，Basic/Fluent 分别验证不同文案和行宽、点击和单侧禁用。证据：UICore/build-labels/build-double-button.log、test-double-button.log。
- 主程序 Release 增量构建和八秒离屏冒烟通过；仅原有 Qt 生成代码 C4702 与 FT_New_Face 字体提示。证据：build/build-double-button.log、build/smoke-double-button.json。
- 未连接实物、不发送设备命令；更新原 build/Release 可执行文件，保留原启动脚本。不推送、不发 Release。

## 2026-11-05 表单布局与读数统一（用户定）

补齐温控设定/保存和输出开关、铭辰扇扫/循环、亚安成对控制的 DoubleButtonRow；转台、激光、温控接入公共 Readout。标签宽度、行列间距和长单行文本行为归 UICore，三个独立任务计划保留，仅改宽标签预设。保留方向键、脉宽更新按钮和既定分组留白，不调整查询、发送、缓存或业务参数。

- UICore Windows Release 独立增量构建通过，CTest 3/3 通过；Basic/Fluent 覆盖 382/480 像素表单标签对齐、五列读数不越界、长文字省略，原双按钮点击/禁用及下拉测试继续通过。
- 主程序 Release 增量构建通过；八秒离屏冒烟存活，新增 stderr 为 0，仅既有 FT_New_Face 字体提示。只结束测试自身进程，未连接设备或发送命令。
- 证据：build/form-build.log、build/form-build-final.log、build/smoke-form-layout.json；UICore/build-labels/form-build-final.log。
- 原 build/run_LiDAR_DataACQ.cmd 仍指向原 build/Release/LiDAR_DataACQ.exe，文件已原地更新。本次固定依赖为本地提交，继续使用已有源码覆盖，不宣称远端拉取验证；未推送、不发 Release、不更新板卡。


## 2026-11-05：公共说明、信息行与连接区布局（用户定）

- UICore 新增 HintText、Subheading、InfoRow、ReadoutValue、ConnectionSection。说明统一换行，小标题不接管业务组间距，信息行省略/悬停全文；普通信息行继承控件主题字体，紧凑身份行保留小字号。连接区只排列选择控件与两个 Action。
- 普通串口/网口官邸接入公共连接布局；型号/SN、虚拟卡当前折减及公共说明/小标题接入对应控件。虚拟连接特殊布局、方向键、脉宽更新按钮和激光身份区前 20 像素留白保持。删除无使用方的 TaskUI/PcapCard，更新当前说明；查询、缓存、整轮绘图、协议与采集逻辑未改。
- Windows Qt 6.11.2 / MSVC：UICore Release 构建、CTest 3/3 通过（Basic/Fluent 各 23 项含初始化/收尾）。新增覆盖 ConnectionSection 外部 Action、选择值读取、等宽按钮、展开收起、信息行边界及主题字体、段落换行。
- 激光器生产页面 QML 验证 1/1 通过；SN 验证改为检查 InfoRow 内的实际显示文字，不新增测试用生产转发属性。首次测试因运行环境缺 DLL 未启动，补齐 Qt/Npcap/libserialport 的 PATH 后通过。
- 主程序 Release 增量构建、八秒离屏冒烟通过；既有 CDL5 Qt 生成代码 C4702 编译警告和 FT_New_Face 运行提示保留，无新增运行诊断。冒烟仅结束自己的探针，不代表硬件或自然退出测试。
- 固定本地依赖提交并继续相邻源码覆盖；未验证远端拉取、未推送、不发 Release，不改板卡和交付包。TaskCore/include/DAQDevice.h 既有工作区状态未纳入本轮提交。原入口 build/run_LiDAR_DataACQ.cmd 仍指向 build/Release/LiDAR_DataACQ.exe。
- 证据：主程序 build/layout-cleanup-{build,final-build}.log、build/smoke-layout-cleanup.json、build/layout-cleanup-commits.json；UICore/build-labels/layout-cleanup-{build,test}.log；RayshiningDevice/build-virtual-upload/layout-cleanup-{build,test}.log。

## 2026-11-05 多行正文、FormStyle 与任务预览（用户定）

- UICore FormLabel 提供 multiline 换行/限宽，HintText 与 InfoRow 共用；温控错误正文、CDL5 径向风说明、虚拟卡表单和任务预览接入。业务逻辑、特殊布局、既定组间距保持，第4项设备选取长名称规则暂缓。
- UICore Windows Release 增量构建和 CTest 3/3 通过；Basic/Fluent 覆盖多行正文与信息值列在 260/382/480 像素下的边界、正常主题字号/颜色和单行/多行切换。证据：UICore/build-labels/multiline-build.log、multiline-test.log。
- 主程序 Windows Release 增量构建通过；八秒离屏冒烟存活，只有既有 FT_New_Face 字体提示，无新增 stderr。既有 CDL5 Qt 生成代码 C4702 警告保持。证据：build/multiline-build.log、build/multiline-final-build.log、build/smoke-multiline.json。只结束探针自身，不连接硬件。
- 原 build/run_LiDAR_DataACQ.cmd 仍指向同一 build/Release/LiDAR_DataACQ.exe，已原地更新。固定本地提交并继续相邻源码覆盖，未推送、不发 Release、不更新板卡；不宣称远端拉取验证。TaskCore/include/DAQDevice.h 既有工作区状态未纳入本轮提交。

## 2026-11-05 滑块读数与路径文字复用（用户定）

- SliderField 复用 ReadoutValue，PathField 复用 FormLabel；删除 DAQ 累积/亚安预置位输入的局部期望宽度。提交行为、路径中间省略、国耀下发按钮与特殊布局保持；第4项提示策略未动。
- UICore Windows Release 增量构建、现有 CTest 3/3 通过；主程序 Release 增量构建与八秒离屏冒烟通过，仅既有 FT_New_Face 字体提示，无新增 stderr。仅结束测试自身进程，未连接硬件。
- 证据：UICore/build-labels/readout-path-{build,test}.log；主程序 build/readout-path-build.log、build/smoke-readout-path.json。固定版本后的构建日志为 build/readout-path-final-build.log。
- 原 build/run_LiDAR_DataACQ.cmd 与其目标 build/Release/LiDAR_DataACQ.exe 保持同一入口，已原地更新。配套版本仅本地固定并使用源码覆盖，未推送、不发 Release；TaskCore/include/DAQDevice.h 既有工作区状态未纳入提交。


## 2026-11-05 全部官邸分窗核查（用户定）

- 主程序恢复14个桌面设备页面和3个任务页面，静态分为四个 WorkbenchWindow；只改主程序装配，未改业务库、依赖固定值或协议。不创建重复后端、不自动连接设备，三个任务登记完整3个GMB/7个DAQ族引用。
- Windows Release 增量构建及装配测试构建通过。D3D11装配测试检查四窗、全部设备身份/唯一后端、任务引用、CDL5九图及非均匀数据接线；轮流切换所有页面，八秒后四窗截图并自然退出，退出码0、无stderr，所有设备保持未连接。
- 生产程序桌面八秒冒烟存活，stderr为空。离屏探针亦存活，但新增 No QRhi found 提示，不能据其判断3D绘制通过；实际桌面D3D11检查及截图通过。离屏Null装配测试退出0，但同样有无渲染器提示，不作渲染验证依据。
- 证据：build/all-residences-build.log、all-residences-test-final-build.log、all-residences-d3d.log、all-residences-*.png、smoke-all-residences-desktop.json；离屏原始记录为smoke-all-residences.json和all-residences-assembly.log。
- 原入口build/run_LiDAR_DataACQ.cmd及目标build/Release/LiDAR_DataACQ.exe原地更新。仅本地提交，未推送、不发Release，不修改板卡或旧交付包。
## 2026-11-05 空分组标题、功率谱控制区与转台图例（用户定）

- UICore 按实际名单显示设备/任务组名，空组不再占用最小宽度，保留双组16像素最小间距和弹性左右对齐。ChartCore 功率谱底部复用 HintText 和 FieldStrip.Col.weight，角度图改为转台水平/转台俯仰。业务控制、特殊布局、既定组间距及设备选择项长文字保持。
- Windows Release 增量构建通过；生产程序桌面八秒冒烟存活，stderr为空。D3D11装配检查覆盖14设备、3任务、4窗口及全页面切换，正常退出且无运行诊断；截图核对空任务组隐藏、底部控制排布与转台图例。测试未连接硬件。
- 编译保留既有 CDL5/Qt 生成代码 C4702 警告，不宣称零警告。证据：build/ui-final-details-build.log、build/ui-final-details-d3d.log、build/ui-final-details-*.png、build/smoke-ui-final-details.json；固定版本后的构建记录为 build/ui-final-details-final-build.log。
- UICore、ChartCore 使用本地提交固定版本及既有源码覆盖；未推送、不发Release、不宣称远端拉取验证。原入口 build/run_LiDAR_DataACQ.cmd 和目标 build/Release/LiDAR_DataACQ.exe 原地更新。TaskCore/include/DAQDevice.h 既有工作区修改未纳入本轮提交。
## 2026-11-05 保存路径禁用输入框（用户定）

- UICore PathField 使用禁用 TextField，保持中间省略、悬停全文和浏览动作。Windows Release 增量构建及八秒桌面冒烟通过，stderr为空；D3D11四窗口装配检查通过，截图确认路径框。未连接硬件。
- 首次冒烟发现 TextField 不提供 availableWidth；改为宽度扣除左右 padding 后重新构建与冒烟通过。最终证据：build/path-disabled-build.log、build/smoke-path-disabled.json、build/path-disabled-d3d.log、build/path-disabled-*.png。
- 固定 UICore 本地提交，原启动入口目标原地更新，未推送。用户随后澄清为径向风；后续验证记录见下一节，风廓线保持不变。
## 2026-11-05 CDL5 径向风初始零值线（用户定）

- 用户澄清“没有默认的风廓线值”实际指径向风。均匀 Wind2DItem 创建时已有零值曲线，NonuniformWind2DItem 原先数组为空。公共非均匀控件现以配置斜距两端初始化零值线，CDL5 三个规格/全部 ADC 的风速及 CNR 自动接入，无官邸重复实现。真实数据仍整帧替换，显式空数组清空，不影响业务计算、保存和风廓线。
- ChartCore 新构建目录 build-current 的 nonuniform 专项1/1通过，包含两端初始零值、真实回报替换、非法数据拒收和清空。主程序增量构建、八秒桌面冒烟、四窗装配检查通过，运行stderr为空；既有编译警告保持。证据：build/radial-configure.log、radial-test-build.log、radial-test.log、path-radial-build.log、path-radial-d3d.log、smoke-path-disabled.json。
- UICore、ChartCore 固定本地提交并继续源码覆盖，未验证远端拉取、未推送。原入口原地更新，不连接硬件，不动 TaskCore 既有修改。

## 2026-11-05 本机路径与初始径向风逐门悬停（用户定）

- 修正上一轮仅两端零值线导致 hover 只能选择端点的问题。三种 CDL5 的 chartParameters 提供完整默认混合门位；NonuniformWind2DView 创建等长零值风速/CNR数组，首帧后由实际 range_mode 门位替换。风廓线、采集与保存不变。
- PathField 通过 QUrl::toLocalFile / QDir::toNativeSeparators 显示本机路径；Task/DAQ删除字符串URL覆盖，保留URL业务参数、禁用输入框、中间省略及浏览动作。
- UICore Release/CTest 3/3、ChartCore nonuniform 1/1通过；主程序 Release 增量构建、八秒桌面冒烟与四窗口装配通过。检查三规格三通道18张图的内部、分段及末门悬停，路径截图无 file:///。运行stderr为空，既有 CDL5/Qt C4702 编译警告保持。
- 证据：build/path-gates-build.log、path-gates-{ui,chart}-test.log、path-gates-d3d.log、path-gates-*.png、smoke-path-gates.json。仅本地固定版本和源码覆盖，未推送、未验证远端、未连接硬件；TaskCore/include/DAQDevice.h既有修改不纳入提交。

## 2026-11-05 累积与角度编辑提交（用户定）

- Windows Release 增量构建、八秒桌面冒烟和四窗装配通过，stderr为空。真实QML面板使用模拟后端验证：初始化及回报不发令，四角编辑提交相应两轴与速度，世界角转换正确，拒收返回不改变草稿；相同累积值仍提交，非下发型号仅改草稿。
- 首次测试的模拟对象重复声明属性自带通知信号，修正测试对象后通过；生产收发未改，未连接硬件。证据：build/editor-submit-build.log、editor-submit-d3d.log、editor-submit-*.png、smoke-editor-submit.json；测试入口tests/editor-submit.qml。
- 仅本地提交和固定依赖，原入口原地更新，暂不推送；TaskCore/include/DAQDevice.h既有修改未纳入提交。


## 2026-11-05 连接行距、1秒默认值与CDL5提示清理

- UICore Release 构建与 CTest 3/3通过。主程序 Release 增量构建通过，保留既有 CDL5/Qt 生成代码 C4702 警告。
- 主程序八秒桌面冒烟存活，stderr为空；四窗口14设备、3任务装配及既有编辑提交、18张非均匀径向风图逐门悬停检查通过。仅关闭探针，不连接硬件。
- 证据：build/ui-three-build.log、build/ui-three-controls-test.log、build/ui-three-d3d.log、build/ui-three-*.png、build/smoke-ui-three.json。
- 仅本地提交与依赖固定，未推送、未发布Release。其他布局及显式启动参数保持。


## 2026-11-05 按钮气泡、温控双列与按钮组展开

- UICore增量构建与CTest 3/3通过；主程序Release增量构建通过。
- 八秒桌面冒烟存活、stderr为空；14设备/4窗口/3任务装配检查通过。未连接硬件，探针仅结束自身进程。
- 证据：build/ui-tooltip-build.log、build/ui-tooltip-controls-test.log、build/smoke-ui-tooltip.json、build/ui-tooltip-d3d.log及同前缀截图。
- 固定本地依赖并更新原入口，未推送、未发Release。

## 2026-11-05 字段分类与开机默认值

- 修改：UICore新增ReadoutField；温控型号/SN首排、编辑完成设定、保存改名“设为开机默认”；激光三列参数展示回报和输入并保留明确出光动作；TaskCore转台四角复用布局。均未修改收发、协议、队列及查询/绘图。
- Windows Qt 6.11.2 / MSVC Release增量构建通过，记录build/ui-field-categories-build.log，无本轮编译警告或错误。
- UICore CTest 3/3通过；TCM232Device serial_delivery 1/1通过（5.29s，含真实QML和模拟串口）；RayshiningDevice QML 1/1通过，桌面截图复查128项检查通过。日志在各仓build或build-virtual-upload的ui-field-categories-test.log。初次独立测试缺DLL路径，补齐Qt/libserialport/Npcap后重试；温控旧测试仅手动发clicked漏触发Action的问题也已修正。
- 针对性覆盖：温控合法编辑提交与同值抑制、回报不覆盖草稿、保存仅发!命令；激光频率回报不受候选菜单限制、功率编辑不发令、脉宽菜单和关闭清理。
- 主程序四窗14设备3任务装配、原有面板编辑提交检查及三规格初始径向风悬停通过，build/ui-field-categories-d3d.log；新增温控页截图，其他截图同前缀。仅合成数据和模拟设备，无实物发令。
- 原启动入口的Windows程序八秒冒烟通过，stderr为空，build/smoke-ui-field-categories.json。本轮仅本地依赖固定和提交，不推送、不发Release；TaskCore原有DAQDevice.h改动未纳入。

## 2026-11-05 激光操作合并与错误读数（用户定）

- RayshiningDevice、TCM232Device、主程序Windows Release增量构建通过。激光QML专项1/1（16.07s），温控serial_delivery 1/1（5.31s）通过。激光测试同步出光按钮名称及两分区装配断言。
- 主程序laser_assembly四窗装配通过：14设备、3任务；截图见build/ui-laser-grouping-networkWindow.png及ui-laser-grouping-tcm232.png，确认横线分组、两组按钮和纵向错误读数。装配日志build/ui-laser-grouping-d3d.log。
- 八秒桌面隐藏冒烟通过，stderr为空，记录build/smoke-ui-laser-grouping.json；只使用模拟数据，未连接实物或发送控制命令。更新原build/run_LiDAR_DataACQ.cmd所指程序，不新增入口、不发Release、不推送。

## 2026-11-05 温控与风扇三列布局（用户定）

- TCM232和主程序Windows Release增量构建通过，日志build/ui-tcm-columns-build.log。温控serial_delivery 1/1通过（5.37秒）。
- laser_assembly四窗口装配通过；build/ui-tcm-columns-tcm232.png确认两处三列排列、顶部对齐与按钮文字完整，型号/SN保留温控1。
- 八秒桌面隐藏冒烟通过，stderr为空，记录build/smoke-ui-tcm-columns.json。未连接硬件、未改查询和发送逻辑；原启动入口更新，不新增入口、不推送。

### 2026-11-05 温控输出开关按钮纵排
开启在上、关闭在下，复用ReadoutField原有纵向布局。Windows Release增量构建、serial_delivery 1/1（5.45秒）和四窗口八秒装配冒烟通过；build/ui-output-vertical-d3d.log与ui-output-vertical-tcm232.png记录验证和布局。无实物操作；原入口更新，未推送。

## 2026-11-05 表单公共控件接入

Windows Release增量构建通过（build/ui-form-primitives-build.log）；UICore build-phase-header CTest 3/3通过。laser_assembly四窗14设备/3任务装配通过（build/ui-form-primitives-d3d.log），温控及激光截图确认既定按钮方向和组间距保留。build/smoke-ui-form-primitives.json记录八秒桌面存活且stderr为空。只做软件验证，未连接硬件。TaskCore原有include/DAQDevice.h修改未纳入本轮提交。

## 2026-11-05 恢复四设备与三任务装配

Workbench单窗口仅实例化铭辰、CDL5 10kHz、温控UDP、激光UDP和三个任务；其他官邸源码及依赖保留。三个任务均登记1个GMB/1个DAQ，后台无隐藏演示窗口。新ADC0三门宽交付只核查，不改变当前CDL规格。

Windows Release增量构建通过（build/ui-production-pages-build.log）；laser_assembly验证四设备、单窗口、三个任务、唯一后端及CDL三通道九图，通过八秒装配冒烟，日志build/ui-production-pages-d3d.log。原程序八秒隐藏桌面冒烟存活、stderr为空，build/smoke-ui-production-pages.json。已查看同前缀工作台截图，未连接或操作硬件。

新包内核/DTB/BOOT分区、旧PS源码与三份原始帧的只读核查见cdl5-adc0-multires-review.md；证据build/adc0-delivery-inspection.json。未烧写、未推送、未发Release，TaskCore既有修改保持。

## 2026-11-06 CDL5 ADC0 三门宽桌面接入（用户定）

- 固定本地 cdl5Device `b77cd6550985d23cf163f94ef7281096a8f2f4ab`、ChartCore `b882fb1f72374a28765c3bb32f8864ddb9395dd7`，使用相邻源码覆盖。Windows Release 构建与公开头验证通过，两库 CTest 各 3/3，分别检查三规格收集、通道门位/高度和标定/保存、三规格 QML 接线，以及曲面刻度和原有图窗回归。
- 三份交付实机帧离线回放通过，每份各三路 240 门，首 bin 15，末门起点 1434/3585/7170 m。静态 QML 检查完成，保留既有 QObject 属性静态提示和编译阶段 Qt C4702。
- 主程序 Release 重建到原 `build/Release/LiDAR_DataACQ.exe`，直接运行与 `build/run_LiDAR_DataACQ.cmd` 启动同一文件均存活八秒。直接运行日志仅有既有 FT_New_Face 提示。证据见 `build/adc0-main-final-build.log`、`adc0-cdl5-test.log`、`adc0-chart-test.log`、`adc0-frame-replay.log`、`adc0-smoke.json`。
- 本轮使用实机文件回放和模拟四束输入，未做现场在线采集或物理标定。仅本地提交，未推送。

## 2026-11-06 CDL5 绘图短标签及远端发布核对（用户定）

新版 10 kHz 的九个图签只显示 6m、15m、30m 与图名。CDL5 Windows Release 构建、CTest 3/3 和九个完整标题比对通过，主程序本地依赖覆盖构建及原启动脚本八秒冒烟通过。证据在 build/cdl5-range-labels-test.log、cdl5-range-labels-main-build.log 和 cdl5-range-labels-smoke.json。

主程序恢复 ChartCore 的 GitHub 地址并固定候选提交 `0a23f5a9fab88d5c19ccd65bf9cb63131d68272e`、`95627238f02d6a6e94161560ec257aeab4a5fec9`。CDL5 候选由桌面修改组成，板端 PS 交付源码保留在本地分支历史。全新目录无覆盖配置在 HandleCore `4b2479b` 报远端无法检出，另核对到其他未发布依赖及 TCM232Device 本地目录依赖。发布和纯远端构建验收待明确依赖范围。日志见 build/cdl5-range-remote-check.log。

## 2026-11-06 CDL5 功率谱距离门轴（用户定）

功率谱恢复距离门下标，径向风速和 CNR 使用各通道的实际斜距。ChartCore 撤回无调用者的斜距曲面选项。Windows CDL5 页面测试 1/1 通过，检查新版三路曲面坐标 0～239、三路径向范围和九个图签。主程序 Release 增量构建及原启动脚本八秒冒烟通过，直接启动日志只有既有字体提示。

候选依赖 ChartCore `d698067`、CDL5 `67e68bd`。证据在 build/cdl5-gate-axis-page-test.log、cdl5-gate-axis-main-build.log、cdl5-gate-axis-smoke.json。远端依赖发布范围沿用上一条记录。

## 附录：维护入口历史停点（2026-11-09 自 AGENTS.md 迁出）

以下为 2026-11-09 重构前 AGENTS.md 的完整原文，仅标题降级以嵌入本页，正文未改。条目均为当时的快照，现行约束以 AGENTS.md、协作与设计约束及各仓库说明为准。

2026-11-06 Windows Release 2.3.0（用户定）：四设备三任务的 Windows 版固定 18 项 GitHub 依赖，TCM232Device 公开采用 MIT，CDL5 板端 PS 源码保留在本地分支。全新构建目录远端拉取、Release、装配和解压包启动与正常关闭通过。版本、校验清单和编译诊断见维护操作。

2026-11-06 用户定：Windows 主程序接入 CDL5 ADC0 的 6/15/30 m 三路规格，九张图按门宽命名，功率谱使用距离门下标，径向风速和 CNR 使用各路斜距，风廓线使用各路换算高度。三路共用 ADC0 零风速标定。原谱按通道标签保存，附逐帧规格 JSON。保留 4/5 kHz、收包、重试和取消链。详见 docs/maintenance/cdl5-adc0-multires-review.md。

2026-11-05 用户定：UI核查结束，主程序恢复单窗口，常驻铭辰转台、CDL5 10kHz、温控网口、激光网口与三个任务。其他官邸库保留但不实例化；任务仅登记铭辰和CDL5。增量构建、单窗装配及八秒冒烟通过，原入口更新，未推送。新ADC0三门宽交付仅只读核查，结论见 docs/maintenance/cdl5-adc0-multires-review.md；未改协议或板卡。

2026-11-05 用户定：UICore统一FormSeparator与FormToolTip，保留原主题留白、独立气泡及400ms延时；任务预览状态行复用FieldRow。业务、按钮横纵排布和组间距保持。增量构建、UICore 3/3、四窗装配及八秒冒烟通过，原入口更新，仅本地提交、不推送。

2026-11-05 用户定：温控1的调节温度、输出开关、错误状态同行三列；风扇1的启动温度、实际温度、实际转速同行三列。型号/SN留在温控1，业务不变。构建、专项、四窗装配及八秒冒烟通过，更新原入口，仅本地提交、不推送。

2026-11-05 用户定：激光参数及操作统一进入激光状态，输出与出光/关光成组、模式与内控/外控成组，横线分隔身份、参数和操作；温控错误状态改为纵向读数。业务不变，专项、四窗装配和八秒冒烟通过，原入口更新，仅本地提交、不推送。

2026-11-05 用户定：公共UI分类为只读、仅设定、回报加输入；型号/SN首排纵向，温控编辑完成设定、持久化按钮改为“设为开机默认”，激光参数三行且保留明确出光/关光。UICore负责布局，官邸持业务；TaskCore四角接入。增量构建、专项、四窗装配与八秒冒烟通过，更新原入口，仅本地提交、未推送。

2026-11-05 用户定：双按钮气泡统一独立实例与400ms悬停，温控双列复用ReadoutRow，铭辰/亚安成组按钮展开多余外层布局。业务、特殊布局及既定组间距不变。Windows增量构建、UICore测试3/3、八秒冒烟与四窗装配通过，更新原入口，仅本地提交、未推送。

2026-11-05 用户定：ConnectionSection 删除局部间距入口，亚安串口去掉覆盖；桌面设备与任务默认累积统一1秒，显式参数保持。CDL5 三规格径向风页删除等待提示和外层布局，标定缺失由官邸日志报告。其他布局不动；Windows 增量构建、八秒冒烟及四窗装配通过，更新原入口，本地固定依赖、未推送。

2026-11-05 用户定：国耀累积与转台定位改为合法编辑完成即提交，删除下发/前往按钮；四角目标框放对应读数下方，回报与草稿独立。公共TaskCore面板统一接入，构建、模拟后端提交检查及冒烟通过，本地固定依赖，暂不推送。

2026-11-05 用户定：路径使用禁用输入框，保留浏览、中间省略和悬停全文；路径显示为本机路径；CDL5 径向风由型号完整门位列表补齐逐门初始零值与悬停，真实数据整帧替换，风廓线不动。增量构建、专项与八秒冒烟通过，本地固定依赖，原入口更新，暂不推送。

2026-11-05 用户定：空设备/任务分组隐藏标题并移除最小宽度占位；功率谱底部复用公共说明文字与列权重，转台图例统一称谓。业务差异、特殊布局和既定组间距保持，设备选择项长文字暂缓。Windows 增量构建、桌面八秒冒烟与四窗口装配检查通过，仅本地固定依赖和提交，不推送。详见维护操作。

2026-11-05 用户定：恢复全部桌面官邸供 UI 核查，以同一进程四个 WorkbenchWindow 分别显示转台与任务、采集卡、串口设备、网口设备。共14设备3任务，每页唯一实例；三个任务共用3个GMB/7个DAQ族引用，不自动连接。沿用原启动入口，暂不推送。验证见维护操作。

2026-11-05 用户定：滑块读数、路径文字复用公共控件，删除累积和预置位输入的局部宽度。提交行为、中间省略、国耀下发按钮和特殊布局保持，提示策略统一暂缓。增量构建及冒烟通过，更新原入口，仅本地提交、不推送。

2026-11-05 用户定：统一多行正文换行与限宽，补齐虚拟卡 FormStyle，任务预览复用公共文字和信息行。特殊布局、业务接线和既定组间距保持，设备选取长名称规则暂缓。Windows 增量构建、UICore 测试及八秒冒烟通过，更新原入口，仅本地提交、不推送。

2026-11-05 用户定：UICore 进一步统一说明、小标题、型号/SN 信息行、读数和连接区纯布局；普通连接区用 ConnectionSection，业务选择与动作仍归官邸。删除无用户的 PcapCard，特殊布局和已定组间距保持。固定本地依赖、增量构建和八秒冒烟通过，更新原入口，不推送。详见维护说明与验证。

2026-11-05 用户定：UICore 统一双按钮、读数、表单宽度/间距和长文字行为；业务状态仍归官邸，方向键、脉宽更新按钮和已定组间距保留。补齐官邸接入，固定本地依赖，Windows 增量构建及八秒冒烟通过，原入口原地更新，未推送。详见维护说明与验证。

2026-11-05 用户定：设备标签统一为功能族·厂家，副标题仅型号/必要规格；亚安YS3081替代此前视强归属，界面云台统一称转台。等宽标签上限160、窄窗可缩至96、超长省略并悬停全文。原入口增量构建及八秒冒烟通过，固定本地依赖、源码覆盖、未推送。协议与查询绘图逻辑未改。见维护说明与验证。

2026-11-04 用户定：Handle 连接入口改为 open/close，Device 删除同名薄转发，isOpen 契约及 setOnConsume 保留；采集 start/stop 不改。同步相关官邸、Bridge 和测试调用，本地固定依赖、增量构建及冒烟通过，未推送。详见维护操作。

2026-11-04 用户定：设备身份改为 DeviceBase 构造传入的 public const displayName/subtitle；占用查询统一 optional<QString> holder()，删除 isLocked。Qt 边界无效 QVariant 表示空闲，空名称仍表示占用；界面不新增缓存。验证见维护操作。

### LiDAR_DataACQ：维护入口

2026-11-04 用户定：删除 logSourceObject、Device.logSource() 和设备 logSource 自引用属性；QML 直接监听具体设备。GMB 标定写入及失败日志归模板层，族基保留契约，不按字符串调用日志信号；唯一标定值与原收发、取消、关闭保持。同步全部官邸及 simonly 接线，本地固定依赖、源码覆盖验证，未推送。证据见维护操作。

2026-11-03 用户定：统一平铺各仓库的 include 目录，本轮迁移 17 个仓库的 123 个文件，同步 BridgeCore 等消费端。独立可选模块保留各自入口，但其 include 内不再叠加 Device/Base、Algorithm、UI/Chart 或型号目录。头文件、QML、构建、验证和说明同步新路径，不保留兼容转发头；CDL5 与激光协议头分别命名 Cdl5Protocol.h、LaserProtocol.h，避免平铺重名。运行、收发、重连和关闭不变。固定依赖更新到已验证的本地提交，继续使用源码覆盖；未推送、不发 Release，不动板卡与交付包。验证见维护操作。

2026-11-03 用户定：SerialConn 删除重复复制禁令，四项编译期断言维持不可复制、不可移动；库测试、PelcoDHandle、LaserHandle 删除无效继承构造声明，串口描述注释按实际枚举用途修正。收发、重连及关闭不变。主程序固定本地 HandleCore 5afbfc6、SqafDevice 2b82125、RayshiningDevice e598020，并继续相邻源码覆盖；未推送，验证见维护操作。

2026-11-03 用户定：仿真 Handle、内部协议和对应测试分别归 SimGimbalDevice / SimCardDevice；运动模型随虚拟云台迁移。HandleCore 只保留 Core、Serial、Pcap；各官邸 handle/ 可仅依赖 Qt Core 独立构建，完整官邸自动包含，不加运行时转发或配置状态。主程序及无界面验证改从官邸取得目标，运行、重连、取消和关闭保持。本轮只本地提交，不推送。

2026-11-03 用户定：SerialHandle 删除重复的 onRX/onTX 纯虚声明，沿用 Handle 约束。固定本地 HandleCore 0f42c2a，继续相邻源码覆盖；收发、重连和关闭保持。Windows 库 CTest 9/9、主程序增量构建与八秒冒烟通过，未推送。仿真 Handle 随后按本页最新停点迁入各自官邸。

2026-11-03 用户定：网口官邸连接区仅保留网卡选择和连接/断开，删除固定 IP/端口说明；PcapForm::connectionParameters() 仅交网卡信息，删除无调用方的 IPv4::toString。型号构参、校验、ARP、收发与关闭不变。固定本地库提交并继续源码覆盖，未推送。

2026-11-03 用户定：SerialPort 删除四个无调用方的档位表、optionTexts 和 toString(BaudRate)，保留 Bridge 使用的数据位/停止位/校验转换、端口枚举及连接参数。固定本地 HandleCore 1b5d138，继续源码覆盖；Windows 库 CTest 9/9、主程序增量构建与八秒冒烟通过，未推送。

2026-11-03 用户定：视强和激光器串口页删除线路规格文本及后端组装接口，只保留端口选择和连接/断开；型号固定通信参数、UDP 页面和 Bridge 规格枚举不变。固定本地 SqafDevice ac84442、RayshiningDevice a63cd36，继续源码覆盖；Windows 增量构建、两页面 qmllint 与八秒冒烟通过，未推送。

2026-11-03 用户定：SerialConn 删除 lock_guard、writeGate_ 和 mutex 头，所有发送仍在所属主线程串行执行，重连和关闭不变。固定本地 HandleCore 337dc97，继续相邻源码覆盖；Windows 库 CTest 9/9、主程序增量构建和八秒冒烟通过，仅有既有字体提示，未推送。

2026-11-03 用户定：SerialConn::write 改为 bool send(data)，完整写入才成功，短写或底层错误只返回 false，不输出错误详情；Handle 只验空连接并统一记录一次“串口发送失败”。固定本地 HandleCore 7451a3a，继续相邻源码覆盖；Windows 库 CTest 9/9、主程序增量构建和八秒冒烟通过，未推送。

2026-11-03 用户定：SerialHandle 删除 Base 别名与继承构造声明，SerialConn 接收循环统一命名 loop，收发和关闭行为保持。固定本地 HandleCore 9f571ab，继续相邻源码覆盖；Windows 库 CTest 9/9、主程序增量构建和八秒冒烟通过，未推送。

2026-11-03 用户定：ResourcePhase 及 Qt 登记合入 HandleBase.h，独立头和旧引用删除；UICore 的 QML 登记同步适配，枚举名与阶段行为不变。固定本地 HandleCore 753f884 / UICore 17ec443，两库用相邻源码覆盖；Windows 库测试 9/9、3/3，主程序增量构建与八秒冒烟通过。未推送，详见维护操作。

2026-11-03 用户定：主线程下发使用可按值保活的 QByteArray，pending 保留隐式共享、不 detach；worker 借用字节跨线程投递前取得所有权，Reject 的 r.detach() 保留。固定本地 HandleCore f8d030f，继续相邻源码覆盖；Windows 构建、库 CTest 9/9 与主程序八秒冒烟通过，未推送。

2026-11-03 用户定：PcapConn 扁平存 deviceMAC/pending，ARP 学习与补发统一在所属线程，删除 ArpState/原子/CAS；worker 仅解析回应并投递原连接与 MAC。原连接排队保活、重连与关闭策略保持。主程序固定本地 HandleCore 60b73ad，继续相邻源码覆盖，Windows 构建和八秒冒烟通过，仅本地提交，未推送。

2026-11-03 用户定：删除 PcapHandle::start 薄转发，运行中拒绝日志统一放入 Handle 基类；已连接且参数不同时仍自动重启。主程序固定本地 HandleCore 0e65ee2，继续相邻源码覆盖；Windows 增量构建与八秒冒烟通过，仅本地提交，未推送。

2026-11-03 用户定：HandleBase 的 Reject 捕获 conn/r 后统一排队回所属线程调用 connSend，Pcap 删除重复转发。回复字节 detach 后取得所有权，执行时直接通过捕获的原连接发送，不复查当前连接；队列强持原连接到执行或销毁，stop 不排空或撤销回复。主程序固定本地 018c939，继续相邻源码覆盖；Windows 构建与八秒冒烟通过，仅本地提交，未推送。验证见维护操作。

2026-11-03 用户定：HandleCore 清理本层重复复制禁令、显式默认构造及无用 concepts/utility 包含，沿用 QThread/QObject 的不可复制移动约束。主程序固定本地 1e41150 并继续使用相邻源码覆盖；Windows 增量构建与八秒离屏冒烟通过。智能指针传参、重连、关闭和裁决逻辑保持，仅本地提交，未推送；证据见维护操作。

2026-11-03 用户定：RXRuling/TXRuling 继承 QByteArray，匿名枚举直接声明 act，删除 payload。HandleParameters 与 ParamType/ConnType 删除，调用处使用实际类型；Device/Bridge 连接入口从实参推导，HandleLike 只检查 Handle 继承关系。原运行语义保持；Windows/Linux 验证通过、原入口更新。配套依赖仍仅本地提交，未推送，版本见 modules/README、证据见维护操作。

2026-11-03 用户定：Handle 上传纯虚化，Device 继承具体 Handle 与纯 C++ DeviceBase 并直接实现 onData；删除 Handle 上传回调和 Device.handle_。唯一 QObject 来自 Handle，具体 Core 末端提供属性/锁信号与预析构，官邸仍组合拥有 Core。任务由锁/完成链取消，QObject 销毁仅移除登记，retiring 删除。Windows/Linux 验证通过，原启动入口更新；依赖固定本地提交并使用相邻源码覆盖，尚未推送，不发 Release、不动板卡及 simonly。版本/证据见 modules/README、维护操作；下方条目为历史。

2026-11-03 Windows Release 2.2.0（用户定）：发布当前 10 kHz/Profile7/240×240 CDL5 官邸与九图平铺版，四设备三任务保持。独立 build/r220 从远端固定版本构建，17 个模块无本地覆盖；Release、15 组 qmllint、D3D11 装配、解压包清洁环境启动及通过启动.cmd 启动/正常关闭验证通过。运行包、第三方源码及校验清单在 dist；笔记本需安装 Npcap。风速标定与门宽功率归一化边界见 docs/windows-release.md，完整证据见维护操作。本轮不更改板卡、旧 Release、simonly 或 Docker。

2026-11-03 发布（用户定）：四采集卡官邸已推送 GitHub，主程序固定 cdl5Device 71b0ec5、HfnlDevice c6f64dd、LidarQDevice 89fdb14、SimCardDevice c7ab92b；完整 SHA 见 modules/README 与 ResidenceDependencies.cmake。原 build 清除全部源码覆盖，从 HTTPS 远端检出上述提交，Windows Release、四模块 qmllint、生产页面 D3D11 八秒装配均通过。原启动入口更新，本轮推送 master，不发 Release；下方本机覆盖记录为发布前阶段。

2026-11-03 图窗整理（用户定）：CDL5 九张图在同一级按 ADC0/1/2 平铺，不再嵌套；所有采集卡统一使用功率谱、径向风、风廓线，有通道则用“通道·图名”。CDL5 副标题缩为网口·UDP·10kHz，保留顶部等宽规则，现有屏幕内完整显示。原 build 以相邻 cdl5Device/HfnlDevice/LidarQDevice/SimCardDevice 源码覆盖接入，远端固定版本未变；Windows 构建、四模块 QML 检查及 D3D11 八秒装配通过，原启动入口已更新。仅本地提交，未推送/发 Release；具体版本与证据见 modules/README 和维护操作。

2026-11-03 FPGA 已更新：用户授权备份并替换 BOOT.BIN 的 PL 分区、正常重启；现场活动逻辑现为 10 kHz/Profile7/240×240/三ADC，匹配现有 Cdl5TenKModule。实际寄存器与一次 1 秒真实采集完整帧均已验证，DMA 驱动及两桥接服务自动恢复。内核、其他启动分区、系统库、root镜像和eMMC不变；旧 BOOT.BIN 在 SD 与本机双份备份。详情见维护操作及 cdl5Device/VALIDATION；下方“当前仍5k”为本次更新之前的历史阶段。

2026-11-03 用户定：CDL5 仓库提供 FourK/FiveK/TenK 三个独立官邸，共用UDP接收、三路处理及DAQ族链；主程序固定远端 00bee6b26bdd9aa5531dc8271e67e194d0e6c3cc，装配 Cdl5TenKModule（10 kHz、240×240、3ADC），为用户后续刷入Profile7准备。4/5k规格保留在库内，当前板卡仍为5k，未刷入10k前不匹配新版页面；不改FPGA、内核或代理驱动。Windows构建、QML检查、D3D11装配和原程序启动验证通过，原build/run_LiDAR_DataACQ.cmd保持。BridgeCore/root镜像升级由相邻仓库记录；本轮推送master，不发新Release。

2026-11-02 Windows Release 2.1.0：主程序装配四设备三任务。CDL5 三路 ADC 各提供原谱、非均匀径向风速/CNR 和四束风廓线，按真实帧头确定斜距与首 bin，目标机在 cdl5-wind.ini 指定各路零风速参考频率，未标定仍有 CNR。17 项固定 GitHub 依赖见 modules/README 与 CMake。新包和第三方源码附件位于 dist，使用说明见 docs/windows-release.md。


2026-11-02 用户定：HandleCore 定义 ResourcePhase；连接和锁各用一个枚举信号，主动 stop 的 AboutToRelease 在所属线程同步关光/撤单，完成阶段回读实际状态。删除 DeviceBase.statusChanged、finished 转发及页面三份状态转交属性；锁只在实际变化后发完成阶段。三个独立任务由协程退出排队刷新既有运行信息，simonly 由 Acquired 启动就绪检查，不加 ready 缓存。库及应用仅本地提交，固定版本和源码覆盖状态见 modules/README 与维护操作；未推送，未改板卡/Bridge 服务/旧 sim-ui/Docker 交付。

2026-11-01 发布用户定：Algorithm `224c784`、ChartCore `91b9b6d`、TaskCore `fce557a` 已推送 GitHub；主程序恢复 HTTPS 完整提交固定引用，所有源码覆盖为空，原 Windows build 已从远端取回并完成构建、装配、保存回归及 8 秒冒烟。AcqSaver 非均匀入口保存真实 Range/High，旧均匀格式及 detached 不排空边界保持。CDL5 物理换算仍待参数确认；具名数据通道及默认不同尺寸的统一方向等用户与师兄商议，不随发布实施。本轮推送主程序 master，不发新 Release、不改旧交付包；验证与完整版本见维护操作、modules/README，仍使用原启动入口。

2026-10-31 发布用户定：推送本轮所有修改仓库；BridgeCore/cdl5Device 新建公开仓库并保留现有许可标记，整体许可后续整理；包含 simonly 的 Web Docker 源码与说明，不改旧 sim-ui 或现有交付包。主程序 CDL5 恢复 HTTPS 固定 8aa7a25a13511eb72ea20cf328b4675d6c31e3f3，激光器恢复 HTTPS 固定 a52e4476eb5bf6ed2abe27e2132e4f44386f7d10。两者均保持已验收生产代码，HandleCore 仍固定无临时日志的 3470a1d。下方“不推送/相邻本地”是此前阶段记录。

2026-10-31 现场诊断结束（用户定）：用户确认主程序实际日志为捕获 7210 字节、上交 UDP 载荷 7168 字节，已排除仅 Wireshark 显示合并。临时逐包长度日志及端口判断已删除，HandleCore 恢复 HTTPS 固定 3470a1d9f3826f4a666b0e53c29c001f0901fbbd；现有接收逻辑保持。原启动入口更新，不推送或发 Release，验证见维护操作。

2026-10-31 最新用户定：CDL5 与激光器 UDP 端点统一改为板端 192.168.100.100、Windows 192.168.100.200，端口仍 55200/55100；系统管理 IP 与网卡卸载设置不变。CDL5 固定相邻本地 Git 4f802cca4ae72ba467e6d51471e1ccecb4a41b52，激光器固定相邻本地 Git a52e4476eb5bf6ed2abe27e2132e4f44386f7d10。用于双端抓包对照，旧地址条目仅为历史。主程序原入口已更新，验证结论见维护操作，不推送或发 Release。

2026-10-31 用户定：Windows 主程序新增 CDL5 UDP 采集卡官邸，当前四设备（铭辰、国实、CDL5、激光器）及三个任务。CDL5 作为 DAQDeviceBase 参与三个任务的设备名单、锁、Collector 工厂/验型、重试/消费/取消，设备页提供单卡控制、三 ADC 原谱与独立 double 保存。实测抓包帧头及板卡只读寄存器均为 Profile 8、450×128、周期 50000；用户确认按实际数据接收，不改板卡，不能把此前未更换 FPGA 的描述当作活动尺寸依据，也未据此推断烧录历史。Collector 允许 7168 等合并批次，保留 32 字节对齐与帧剩余容量校验。风速/CNR、风廓线等待物理标定。cdl5Device 相邻本地 Git 固定 da4d850cacc68cf27f5a2bc6fd33b06b04622858，未发布；其他库维持远端固定版本，无源码覆盖。具体各阶段验证见维护操作。更新原启动入口，仅本地提交，不推送、不发 Release，不改板端、eMMC 或仿真交付。

2026-10-30 发布：ChartCore fa8eb35、RayshiningDevice a95aba1 已推送 GitHub；主程序恢复 HTTPS 完整提交固定引用，清空两库源码覆盖。此次仅推送 master，不发 Release；验证记录见维护操作。下方相邻仓库记录为此前本地联调阶段。

2026-10-30 最新用户定：SD 电流 0x85、PZT 偏移量 0x8F 追加现有 0x31 测量包，官邸按 float32 直接解码并缓存；每包一次八值完整快照，未回报仍 NaN。电流图四线、0–5 A，电压图两线、0–30 V；MCU 与各子图历史结构不动。ChartCore 本地固定 fa8eb35、RayshiningDevice 本地固定 333f828，相邻 Git 获取，不依赖源码覆盖。仅本地更新原入口，验证见维护操作；新寄存器实机值待用户核对，不推送、不发 Release，不改板端/交付包。

2026-10-30 最新：激光状态五列对齐云台的浅色左对齐标题与等宽普通字重数值，“出光”标题改为“激光输出”。RayshiningDevice 本地固定 34f5147393691f3e646c9f2797991b3c77809e63，原 build 从相邻 Git 检出并更新原入口。SD 电流/PZT 本轮只调研，原厂 V3.0.48 直接读 0x85/0x8F 的 float32（A/V），尚未接入两条曲线或改量程，后续边界见待办。原程序增量构建和 8 秒离屏检查通过，无新增诊断；只本地提交，不推送或发 Release，不操作板卡和 eMMC。

2026-10-30 最新用户定：激光器改装配 LaserUdpModule，库内保留串口 LaserModule，共用业务及界面。Windows 192.168.1.102:55100 ↔ 板端192.168.1.11:55100，界面仅选网卡；板端物理 USB 1-1.4（当前 ttyUSB0）已通过拔温控确认。RayshiningDevice 本地固定 97e124f7a2533dedc3be45469d3aadb0adae9b98，从相邻 Git 仓库获取，原 build 清空源码覆盖。实机自动脉宽/身份/测量查询与断开清空通过；服务已运行且持久化到备份后的 SD 镜像，本轮未重启验证。原启动入口更新，不增加启动器、不推送或发 Release，其他页面、任务和交付包不动。详情见维护操作。

2026-10-29 最新本机接入：RayshiningDevice 本地 1d5e1a3 将 LaserHandle 双向统一为 QByteArray 主体；官邸只组主体，Handle 补/验/去 WHLS、CRC、尾标。原 build 通过 FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE 使用相邻新源码，Release 增量构建及 8 秒冒烟通过；正式远端固定版本仍为 697982a，未推送本轮协议改动。BridgeCore 已在相邻独立本地仓库实现 Linux CLI 双向桥接，两个型号复用协议头；本应用未增加桥接器页面或改变直连串口接线。

2026-10-29 最新发布：激光状态五列布局、报警变化日志和统一字重已推送 RayshiningDevice 697982a；主程序更新完整固定 SHA，清除本地源码覆盖，从远端拉取后增量构建及 8 秒冒烟通过。本轮推送 master，不发新 Release，既有交付包不变。下方本机覆盖记录为历史阶段。

2026-10-29 最新本机联调：RayshiningDevice 本地 697982a，五项数值统一普通字重；状态栏改名“激光状态”，出光/模式/脉宽/功率/频率统一两行五列，下方型号/SN 各一行。报警移到日志，复用现有回报缓存，仅在异常变化或解除时记录，不新增缓存或查询。原 build 仅对本仓启用源码覆盖，原启动入口已更新，界面验证和 8 秒冒烟通过。本轮仅本地提交，正式远端固定版本仍为下条已发布版本；未推送或修改 Release/dist、simonly/Docker。

2026-10-29 最新停点：此前多轮 UI、图例与激光控制整理已发布到 UICore 5d4ccc1、ChartCore a12d764、RayshiningDevice 4ef82f4；同时更新 HandleCore 3470a1d、DeviceCore b392e3。Handle.stop 在促断前同步发 false，Device 撤单/释放锁，激光 QML 关光、清状态/脉宽列表并停表；线程退出只刷新状态，不再发迟到 false。true 槽先查脉宽/身份，再启动立即触发的 500 ms 查询；状态三组增加间距。主程序恢复远端完整 SHA、清除本地源码覆盖，原 build/Release 与原启动入口已更新；远端构建、7 项生命周期/任务验证及装配/冒烟通过，细节见维护操作。本轮推送 master，不发新 Release，不改 dist、simonly 或旧 sim-ui。下方本机联调条目保留历史停点，现状以本条及 CMake 固定版本为准。

2026-10-29 最新本机联调：RayshiningDevice 本地 6bb5558，ChartCore 本地 0337e5e。连接/断开、出光/关光、内控/外控三对按钮各铺满一行并等宽；种子状态按大字出光/模式、中等四项数值、小字型号/SN 分层。实际脉宽按设备回报编号查 ns，不使用控制区当前选项。绘图库统一为非空曲线组显示图例，单条电压曲线也显示名称和颜色。原 build 同时源码覆盖这两个相邻仓库，原启动入口已更新且冒烟通过；正式远端依赖、Release/dist、simonly/Docker 不变，仅本地提交。

2026-10-29 最新本机联调：RayshiningDevice 本地 60da54a。激光参数复用波束计划同款 FieldRow，对齐三行输入；标签为脉宽（ns）、频率（kHz）、功率（%），脉宽菜单只显示设备回报数值，空列表留白。连接成功自动查一次六槽脉宽，保留手动更新，不加入周期或确认补查。原启动入口已更新，8 秒离屏通过；正式依赖与交付包不变，仅本地提交。

2026-10-29 最新本机联调：RayshiningDevice 本地 5f73753。激光控制不再因离线或无脉宽置灰，出光时读取候选、缺失即失败；功率使用共享 IntField（0..100%，默认 1），模式用内控/外控两个按钮。删除状态查询分区，在线固定每 500 ms 查种子状态和测量，脉宽仍仅手动更新；单通道设备删除光开关 UI 和发令入口。close 先尝试一次种子关光再同步关闭，失败仍继续；断开才清空种子状态与脉宽列表，关光仍由真实回报更新显示。原 build/Release 与原启动脚本已验证；不推送、不改正式依赖或交付包。

2026-10-29 最新本机联调：RayshiningDevice 本地 405257c。按用户要求，频率改为不可编辑的 5/8/10 kHz 下拉菜单，默认 10；发送直接读取选项，不保存第二份频率草稿。选择不发令或预写状态，回报独立更新状态、不反写选项；编解码保持小端 uint32 kHz 原值。SN/型号/报警保持 Section 整行布局，频率位数不影响其宽度。原启动入口已更新并通过 8 秒冒烟；仅本地提交、不推送，正式依赖及已发布运行包不变。验证见维护操作。

2026-10-29 最新本机联调：RayshiningDevice 本地 30364f2。脉宽改为下拉列表，初始为空，只列设备返回的可选实际 ns 值，发送保留对应原编号；专用“更新”按钮查询六槽，连接初查、定时和型号查询不带列表，普通状态不改当前选择。用户已实测种子支持调功，写入 0..100、回报 0..255；发送保持原百分比，状态栏按真实回报乘 100/255 显示一位小数，草稿不预写状态。继续只显示/查询种子，底层放大解析兼容保留；电流 0–5 A、电压 15–30 V 不变。原 build/Release/LiDAR_DataACQ.exe 已更新，继续使用原 build/run_LiDAR_DataACQ.cmd；build 的 FETCHCONTENT_SOURCE_DIR_LIDAR_RAYSHININGDEVICE 指向相邻开发仓库，正式远端版本仍为 619b699。不新增入口，仅本地提交，不更新已发布运行包，验证见维护操作。

2026-10-29 Release：2.0.0 面向 Windows x64 通信测试，当前三设备/三任务不变。激光器按用户确认公开并采用 MIT；ChartCore 与五官邸新提交已推送，应用全部恢复远端完整 SHA。运行包不分发 Npcap，目标机自行安装，通过启动.cmd 加入其系统路径。新包另用版本目录，保留历史包；说明见 docs/windows-release.md，验证与下载见维护操作。下方本地未发布描述是历史停点。

2026-10-28 连接区裁定：激光器删除串口刷新；视强只选串口，线路规格固定。国实及国耀两规格只选网卡，open 只收下标，其余参数由型号配置决定。国实既定值不变，国耀使用本机 192.168.1.102:57568、设备 192.168.1.10:57568、MAC 00:11:22:33:44:55。铭辰也只选网卡，设备 192.168.6.6:2000、本机 192.168.6.10:1000 固定在 C++，继续通过 ARP 学习 MAC。所有网口显示只读“设备端点 ↔ 本机端点”，不显示 MAC；视强和激光器均显示由实际构参生成的固定串口规格。相关库新提交均仅本地固定接入，当前设备名单和 simonly/Docker 不变；说明与验证见维护操作。

最新停点：2026-10-28 用户定：主程序只实例化铭辰云台、国实采集卡和镭晟激光器，三个任务页仍保留，任务仅接收铭辰/国实族引用。实际装配在 Workbench.qml，不在 main.cpp；其余官邸库、构建入口和历史功能不删除，今后恢复页面只需重新声明实例。激光器不分任务族，由独立 RayshiningDevice 仓库提供完整 QML 页，唯一持有其具体后端，控制与定时读取按此前裁定实现。ChartCore 的多子图共享时间序列仅记录待办，本轮不改数据存储。新激光器和 ChartCore 版本尚未推送，主程序暂按相邻本地 Git 仓库完整提交固定获取；准确版本见 modules/README.md。主程序本地构建/装配/冒烟，独立激光器双平台验证见维护操作；不改 simonly、旧 sim-ui 或 Docker 包。

最新停点：2026-10-27 用户定：两个虚拟设备和三个采集任务仓库同时提供全功能/simonly QML 官邸，共用同一个具体 C++ 实现。新建独立公开应用 LiDAR_DataACQ-simonly，固定引用公共库与五官邸，不再派生主程序分支。仿真页固定设备，取消单卡试采、设备选择、保存开关和目录选择；保留累积/停稳、全部风场和历史采样，任务始终保存当前目录。JSON、CLI、设备就绪后启动及 Ctrl+C/SIGTERM 取消归新应用。全功能主程序只更新六项固定依赖，仍装配原页面；旧 sim-ui 和既有 Docker 交付不变。


最新停点（2026-10-26 用户定）：九个具体官邸已分别公开发布（MIT，2026 周涛 / ZHOU TAO）：六个设备仓库提供七种设备，国耀一仓两型号；三个任务仓库各持自己的计划和独立协程。主程序以远端固定完整提交接入，include/ 只保留 Workbench 启动与静态装配，不保存官邸源码副本。各仓拥有具体类型登记、QML 页面与独立构建/验证入口。共享网口表单转入 TaskCore 可选配套；HandleCore 的 Pcap/SimGimbal 在库内唯一编译 Qt 信号实现。运行、重试、取消与保存策略不变，sim-ui/Docker 未动。现行仓库、版本和维护入口见 [模块说明](modules/README.md)。

本文件供新会话自动读取，技术细节按任务取用。上下文不依赖聊天账户或旧助手目录。
记录更新日：2026-10-27；迁移起点：master `8fe18e7`（现行提交以 Git 为准）。

#### 开始工作

1. 核对当前分支、未提交修改、最近提交；本文件的版本与停点是带日期的快照。
2. 读下面的当前停点，再按阅读表打开相关文件。不默认遍历聊天档案。
3. 区分三种信息：**用户已定**是约束，**代码现状**是可验证事实，**待定**不能擅自落实。
4. 当前用户指示优先。代码与旧裁定冲突时记录差异、核查依据；代码存在本身不等于用户批准。

#### 官邸分仓前的接口收尾（2026-10-26 用户定）

后端改由各具体 QML 页通过 Qt 附加对象创建，中央工厂和 QMLDeviceHub 已删除。任务只接收 GMB/DAQ 族引用，运行参数自持并在启动时固定；AcqSaver、TaskBase、共用任务/族控件已移到 TaskCore 默认关闭的可选目标。设备页直接继承 ModulePage，通用工作台归 UICore。国耀现由独立 LidarQDevice 仓库提供两种设备，九官邸发布与接入见本页最新停点。完整边界见 [模块说明](modules/README.md)，验证与发布状态见 [维护操作](docs/maintenance/validation.md)。

#### 当前停点：设备组合与线程内处理（2026-10-26 用户定）

GMB/DAQ 族组合持有 Device，分别继承 QObject / QThread；Device 的 onStream/onConsume 是回调，onCompleted 已删。各 DAQ 官邸 run 内创建局部锚点和持久处理 lambda，四束环只在闭包内；DAQWorker、sink_、moveToThread 和额外线程成员已删。初始化只做一次同步交接，完成帧先提交消费再通知协程，预析构仍先停线程后清理。QML 只读事实/日志从 backend.device 获取，不增缓存；族的 objectName/parent 仍指官邸身份与页面。回调工厂可类内定义。完整契约及验证见维护说明；旧 DAQWorker/继承形制记录已被本项取代。

#### 当前停点

- 公共模块边界（2026-10-26 用户定）：五个公共库已独立发布，应用按远端完整提交引用。现行所有权、可选模块和页面装配以上方最新停点及 [模块说明](modules/README.md) 为准；三个任务官邸仍在应用。



- 等待器标准智能指针（2026-10-26 用户定）：删除 SoleOwner.h，Cell/Orders 由等待器私有 const shared_ptr 直接持有，回调显式捕获 weak_ptr；保留等待器不可复制移动、局部提升、一次性续体及迟到回调失效。Collector、锁、取消与消费链不变，不新增包装类型或状态；验证与边界见维护操作。

- AcqSaver 保存边界整理（2026-10-26 用户定）：径向风与风廓线补齐建目录、打开、文本流写入及文件刷新检查，失败记录路径与诊断；径向风入口去掉 channels 顶层 const 并 move 交线程，写入端仍只读。删除仅内部使用的 dateText 薄接口，补齐直接依赖并纠正注释。文件路径、字段、精度、NaN 和时间格式保持，独立线程仍不排空、不回传结果；专项及构建冒烟见维护操作。

- DAQWorker 边界与关停接管（2026-10-26 用户定）：消费端只约束 Collector 的公开族归属，完整进料与工厂约束仍归 Device；清理无用包含并补 concepts 直接依赖。DAQ 先声明 QThread、后声明独占处理器，确保处理器先析构；处理线程 quit/wait 完成后，由主线程直接清理，不迁回 QObject 线程归属，不增加 finished 迁回接线或改写 run。消费链、构造失败兜底及退出不排空保持，无新增生产状态或转发层；针对性验证及构建冒烟见维护操作。

- DAQCollector 边界整理（2026-10-25 用户定）：删除本层重复的复制/移动禁令，由 Collector 基类统一约束，补四种具体采集卡规格的编译期断言；明确帧时间在未完成换帧时可更新、完成后冻结、重试另建。清理无用包含并补齐 QByteArray/QString/RxTime 直接依赖；族基构造取消默认上下文，派生必须显式交入，不需要时传 {}，补构造约束断言。采集上下文、重试与消费链保持，验证见维护操作。

- GMBCollector 边界整理（2026-10-25 用户定）：补齐 concepts 直接依赖，明确首次进圈后中途出圈不重置起点，完成仍需新的圈内回报；纠正“连续驻留”等矛盾说明。新增进圈后重试重新计时、出圈再入圈、停止回报不自行完成及完成结果冻结的针对性验证。随后删除本层重复的复制/移动禁令，由 Collector 基类统一约束；Clock 收为 private，kMinHold 保持公开，补三种具体类型的对象身份及接口访问编译期断言。生产判定、makeSelf、重试与取消逻辑保持，不新增状态；实际验证见维护操作。DAQ/GMB 空 Collector 日志继续暂缓。

- GMB 只读工厂与依赖整理（2026-10-25 用户定）：族基与模板层 collectorFor 补 const，保留型号 makeMoveCollector 的行程检查及协议组装。删除无用 QList/QUrl 包含，补齐 QMetaObject/QString 直接依赖，纠正所有权、页面和族接口旧注释。安装标定、收包投递及关闭顺序保持；增量构建与冒烟见维护操作。

- DAQ 只读工厂与测试会话整理（2026-10-25 用户定）：族基与模板层 collectorFor 补 const；测试协程在循环前一次生成会话目录名，各轮共用，不再每轮格式化同一时间。删除 DAQDevice 无用包含和相关旧注释，消费链、关闭顺序、绘图辅助接口及空原型诊断保持。增量构建和冒烟记录见维护操作。

- DAQ 静态工厂与独占处理器（2026-10-25 用户定）：模板层 collectorFor 直接调用 CollectorT::createPrototype，删除型号 makeAcqCollector 虚转发；DAQCollectorLike 要求静态调用交出精确的 shared_ptr<const 自身>。处理器由 DAQDevice 以 const unique_ptr 独持，官邸只借用接线；四种规格与测试夹具同步。消费信号、线程停止、取消及构造失败兜底保持，未新增状态或转发层。绘图参数辅助接口与空原型日志暂不调整；针对性验证见维护操作。

- 等待器完成汇总与份额交接（2026-10-25 用户定）：allCompleted 只检查本轮结果是否全部非空，成品由 Device 完成链保证；析构仍保留空项/settled 判断，覆盖拒收后的未提交原型。HeldLock 移动交出令牌，单设备 RunAwaiter 直接就地构造账本项，删除两处多余份额复制。不增加状态或转发，等待器分层、成功账本复制、异常诊断及取消链保持；纠正旧定时等待与回调寿命注释，针对性验证见维护操作。

- Collector 轻量原型与运行实例（2026-10-25 用户定）：七种具体 Collector 的构造入口收为 private，静态 createPrototype 返回 shared_ptr<const 自身>，DAQ 原型不分配谱数组。makeSelf 只读不可变配置，另建可写实例并在主线程备齐初始收集区；国实两路、国耀两规格及虚拟卡的数组均独立分配，云台重置内嵌观测。DAQ 静态工厂与 GMB makeMoveCollector 同样返回只读份额，完成仍以 const 交 onConsume 与等待器。不增角色标志或类型，不改首启、重试、CAS 与取消链；测试/独立原型调用已适配，验证见维护操作。

- 等待器输入与本轮结果分离（2026-10-25 用户定）：RunAwaiter 构造时暂存原型，await_suspend 中调用 begin 前用 exchange 移出，临时份额保活到提交返回，账本只由完成回调填入本轮结果。已完成 Collector 作为原型复用时不再误判整组完成或漏撤新请求；沿用既有空项验锁撤单，不新增状态或转发。删除 promise_type::locked 查询转发，外层直接检查 held。用户确认首启 makeSelf 必须保留：输入为 shared_ptr<const Collector>，Device 按不可变配置另造独立可写收集区，不写入调用者对象；移空等待器原型槽不改变该边界。等待器合并、成功结果复制和异常诊断保持。验证见维护操作。

- DeviceCoro 所有权与等待契约（2026-10-25 用户定）：成员协程按值接收 LockRequest，promise 移动接管帧内请求的设备名单和名称，不再留重复内容；裸协程句柄构造收为 private。await_resume 只移动返回结果，不重复清空续体。明确完成回调须在 await_suspend 返回后排队到主线程、不支持 begin 内同步完成；正常取消依赖协程体收到空结果后退出，不能把纪律写成语言保证。等待器分层、异常处理及取消链保持，未新增状态、锁或转发；验证见维护操作，暂缓项见待办。

- 空 Collector 收尾与回调契约（2026-10-25 用户定）：RunAwaiter 析构把空原型与未完成结果一并交现有族 stop，沿原令牌验锁撤单，不直接解引用空指针。DeviceLock 的 arm/ring 只在主线程调用，ring 同步执行；回调依赖寿命、弱引用失效与重入安全归安装者，不由 const 或 DeviceLock 自动保证。makeSelf 正常返回必须是非空、独立的新对象，不能套用完成回调的空结果语义。不新增状态、锁或转发层；针对性验证及增量构建、冒烟见维护操作。

- RunBase 类型约束（2026-10-25 用户定）：DeviceLock 禁止对象复制、移动及赋值，shared_ptr 份额仍可共享；holder、取消铃和 ring 的局部保活副本保持。CollectorLike 增加成员指针来源检查，具体 Collector 必须沿用 Collector<Feed> 的 feed，拒绝同名隐藏或重载；makeSelf 的 const 可调用性及精确返回类型约束保持，函数体并发纪律仍靠审查。纠正看门狗重试不发送 buildStop、完成帧跨线程只读及对象存储位置等旧注释。收集、验锁、取消与运行状态均未改，验证见维护操作。

- 启动准入日志与工厂契约（2026-10-25 用户定）：Device.start 的既有拒绝分支分别报告缺少 Collector、未连接或占用不符、已有未结束请求；仅补失败日志，不改变判定顺序和返回值，发送失败仍只由 Handle 报告。makeSelf 的并发安全依赖实现只读不可变配置、不访问正在写入的收集区，并返回独立且初始的收集区；对 makeSelf 的编译期检查仅涵盖 const 对象上的可调用性和返回类型，不能证明函数体。日志源、connectionChanged、状态及转发层保持；验证见维护操作。

- 设备状态文案归 QML（2026-10-25 用户定）：DeviceBase 删除 status() 及属性，现有 holder() 补只读属性，与 isOpen/isLocked 共用 statusChanged；名称仍只归 DeviceLock。七个 QML 官邸转交 holder，CollectionTab 就地生成占用/空闲/未连接文案，不缓存状态。通知位置、TaskBase 排队收尾、连接及重连逻辑保持；测试和说明同步，验证见维护操作。

- 绘图参数归官邸（2026-10-25 用户定）：DeviceBase 删除 chartParameters 纯虚契约及 QVariantMap 包含，七个具体后端各自提供 Q_INVOKABLE 入口给自己的 QML。国耀模板共用参数生成，两个末端仅保留同名 Qt 适配；图表规格和 QML 调用方式不变。原型通过具体对象的元对象读取参数，测试设备删除空实现。验证见维护操作。

- Device 模板入口（2026-10-25 用户定）：open(params)、start、send、stop 收为 protected，仅供族层和官邸实现使用；官邸连接/手动命令与族 begin/stop 的公开入口保持，不增加转发层。close、isOpen、日志源和锁接口保持原访问级别；状态文案与绘图契约见上方停点。清理无用头/前置声明及线程、重试旧注释，增量构建与冒烟结果见维护操作。

- 锁名称归属（2026-10-25 用户重申）：holder 是 DeviceLock 的只读成员，创建令牌时确定，随令牌销毁；DeviceBase 只持锁份额，holder() 从锁读取。tryLock 只收锁，不接收或缓存另一份名称；设备释放份额不清空仍被其他持有者使用的名称。身份鉴权、取消铃和显式释放机制保持。验证见维护操作。

- 固定派发回调（2026-10-25 用户定）：Device 删除 dispatch_ 成员，私有静态 makeDispatch 类内声明、类外定义，构造时生成回调由 Handle 独持。HandleCore 同样删除固定 Sink 成员，每轮 connLoop 接收工厂产物；虚拟云台将 sink 移入定时器槽。收包/CAS/消费/重连/关闭保持；上层按等待、请求或连接持有的回调不机械删除。库改动已发布，应用固定远端提交，版本和验证见 Handle 依赖说明与维护操作。sim-ui 和 Docker 交付保持现状；以后有新需求时优先从届时最新 master 派生，不自动回移本轮改动。

- 断开通知统一收尾（2026-10-29 更新）：Handle.stop 在所属线程促断前同步发 connectionChanged(false)，Device 撤运行、释放锁，关闭与换参 open 均共用此路径、不验占用。worker 退出不再发 false，finished 只刷新事实状态，旧通知不再误撤新任务或停新看门狗。通知槽不递归启停/销毁 Handle，stop 返回前仍保活回调依赖；不新增状态位、连接代数或退出排空。验证见设备生命周期测试与维护操作。

- HandleCore 公开发布（2026-10-24 用户定）：采用 MIT，版权署名周涛（ZHOU TAO），公开仓库为 https://github.com/Lateef-ZHOU/HandleCore。公共 HandleDependency 默认从 HTTPS 远端拉取并固定完整提交；可选模块仍默认 OFF，由各实际构建入口选择。支持 Qt Core >= 6.8.3、libserialport >= 0.1.1、libpcap >= 1.10.0；本地/CI 共用六配置验证。Windows Npcap 全模块 job 使用预置环境，尚未登记专用 runner。旧构建目录可清除 LIDAR_HANDLE_CORE_REPOSITORY 缓存采用新默认值。运行代码不变，后续推送仍须指示；实际固定版本、双平台拉取构建及 CI 结果见 Handle 依赖说明和维护操作。

- 虚拟采集执行抽库（2026-10-24 用户定）：HandleCore 可选 `Lidar::SimCard` 承担主线程固定窗口计时与后台执行，强类型 `SimCardHandle<SimSpectrumGenerator>` 接入；应用 `LidarSimCardHandle` 只提供 Qt 信号及末端析构关闭，`Algorithm/Sim/SimSpectrumGenerator.h` 保留输入快照、LiDAR 合成与随机状态。合成器按值随连接生灭、跨请求保留序列；风场/角度历史及查询留应用。删除原混合头及输入元类型/信号中转，快照直接移动入原连接上下文。请求号、缺数据静默、取消/重试、关闭和 quint16→double 消费链保持；固定版本和两端验证见 Handle 依赖说明与维护操作。

- 虚拟云台抽库（2026-10-24 用户定）：HandleCore 增加可选 `Lidar::SimGimbal`，迁入 SimGimbalHandle、进程内协议和两轴运动模型；只依赖 Qt Core，运动模型仅标准库，解除 PanTiltModel/QML 依赖。库校验有限角度、非负有限速度、1..INT_MAX 毫秒节拍及指令类型/大小；型号行程、界面初值、坐标转换和 Collector 留应用。原最短路、两轴限速、调速不重连、收发与同步关闭保持。旧生产头删除，固定版本、验证及契约见 Handle 依赖说明和维护操作。

- Pcap 抽库（2026-10-24 用户定）：HandleCore 增加可选 `Lidar::Pcap`，迁入 PcapHandle、ARP/UDP 协议及 Windows/Linux 网卡枚举；主程序 `PcapForm.h` 保留表单默认值、枚举下标缓存及输入校验，四台网口设备共用。固定库版本见 HandleDependency。单句柄、worker 收包；实际发送统一归所属主线程，应答深拷贝排队并弱持原连接，关闭/重连后丢弃旧回包。模块要求 libpcap >= 1.10.0，Windows 检查 Npcap 内 libpcap 版本；核心与串口可独立构建。VLAN/其他链路头暂缓，基类重连/关闭/裁决和实例所有权不变。两端验证、适用边界见依赖说明和维护操作；实物/ARM 不算已测。

- Handle 独立依赖（2026-10-24 用户定）：HandleCore 已提供核心及通用串口目标 `Lidar::HandleCore` / `Lidar::Serial`，应用统一由 `cmake/HandleDependency.cmake` 固定提交。SerialHandle 实现共用 I/O，onRX/onTX 保持纯虚；PelcoDHandle/PelcoDProtocol 留在本应用，成帧器按值随连接生灭，一次读取的完整帧同步逐一交付，重连清空半帧。通用串口支持显式波特率、流控和有限写超时，写互斥归连接，基类重连/关闭/裁决不变，Pcap 随后按上条迁移。两端共用传输和协议类型，真实系统 API 差异才适配。公开远端与固定版本接入见 `docs/maintenance/handle-dependency.md`，串口专项见 `tests/serial-protocol`，ARM/实物仍待验证。Docker 交付仍留 codex/sim-ui。

- 撤单与发送边界（2026-10-24 用户定）：teardown 删除 isOpen 预判，停机命令交 Handle 检查和报告失败，随后仍以空结果通知等待者；空命令表保持零发送。Device.send 保留 canEngage，统一准入拒绝日志，不再二次读连接状态区分文案；界面状态读取保持。验证与说明见设备生命周期测试及维护操作。

- 线程源关闭入口（2026-10-24 用户定）：每个执行源统一负责调用约束、唤醒、停止和同步等待。Device 预析构直接调用 Handle.stop，删除 stopReceiving 薄转发；Handle 统一检查所属线程及禁止自等待，connBreak 按所属线程契约执行。DAQ 自有处理线程仍由 stopWorker 关闭，先停处理、再 cancelTest、最后接续父层；收包不访问 DAQ 本层成员，不提前重复停 Handle。未增加任意线程调度、状态位或第二条停止链。详情见技术说明与维护操作。

- Device 运行槽收紧（2026-10-23 用户定）：删除 watchdogState_，主线程完成消息只在 run_ 为空时停表；完成结果仍由捕获的 st 保活并先消费、后通知。start/store、stop/exchange、收包完成 CAS 摘空和看门狗 makeSelf/CAS 替换保持；不增加取消或析构状态。只在主线程装入新状态，判空与停表之间不泵事件或调用业务。验证入口仍为 tests/device-lifecycle，具体时序与记录见技术说明、维护操作。

- 无界面交付范围（2026-10-23）：对方尚无详细环境要求，用户暂定 Linux 容器、仅仿真设备、不提供 UI 页面，预计保留数据保存。用户选择最小改动方向：允许打包绘图及其依赖，保留采样所需的数据接收/历史对象，仅抑制实际绘制；不把抽离角度历史作为先决改造。当前仅分析，未实现，无窗口装配和 Linux 运行仍待验证。sim-only 仍是 Windows 图形版本，不直接当作容器入口。具体待定点见待办“Linux 容器中的无界面数字样机”。

- 最新页面分层：2026-10-23 用户定：QML 与 C++ 各自分层，仅在具体官邸处连接。ModulePage 统一持有左侧 TabPane、右侧收缩栏与末尾日志，接收原生 list<Page> / list<Section> 实例，只调整可视父项，不改变 QObject 所有权；不认识业务字段或计划角色。DeviceModule 只定义设备身份，不强制图窗与连接内容；GMB/DAQ 族组织公共控制位置，具体内容允许留到官邸确定。TaskModule 提供设备选取、落盘、运行控制、每实例独立的设置与退场清理，required Section planPage 由三个官邸各自创建；预览和运行直接引用同一个计划对象。删除生产 QmlTemplate.js、viewTemplate/sectionTemplates 与 provider/consumer 装配；不保留备用入口。末端内部以只读精确类型属性拥有唯一 final C++ 后端，根属性不借出，工厂只处理 Qt 创建和 QObject 所有权。三个计划输入页及 C++ 独立协程保持。 详情与验证见技术说明、维护操作。

- 最新任务设置归属（2026-10-23 用户定）：设备选择、累积/停稳时间、保存开关与 URL 由 TaskModule 声明、各具体任务页面独持一份；分区只编辑官邸，官邸 start 统一提交启动快照。TaskBase 仅保留设备身份登记、retiring 撤单、启动校验与协程/运行状态，旧表单成员和选择接口删除。QML 直接供预览所选云台；累积范围仍取全部登记卡交集，三个计划页、唯一 plan 和独立协程保持。运行中修改只影响下次启动。详情及验证见技术说明、维护操作。

- 最新共享网口表单（2026-10-23 用户定）：铭辰、国实和国耀两规格各自在 QML 官邸持网卡下标、两端 IP/端口及可选 MAC，PcapCard 编辑同一份草稿，连接时显式传给 open，断开直接 close。C++ 只交固定创建参数，保留同表网卡枚举、输入校验与构参；删除 PcapNetworkCard、network/net_ 和连接/设置日志中转。非法输入先拒绝，不触碰当前连接；重复连接或自动重连间隙的拒收有明确日志，QML 成功只表示请求已提交。Handle 的已接受快照、自动重连及 PcapConn/ARP 状态不变；表单编辑不影响当前连接，显式再连接才采用新值。详情见技术说明与维护操作。

- 最新虚拟云台速度归属（2026-10-23 用户定）：SimGimbalModule 独持两轴速度，控制区/连接区共用，范围、步距和默认值由 controlParameters 交入。open(panSpeed, tiltSpeed) 携初值，setSpeeds(panSpeed, tiltSpeed) 下发完整两轴限速；离线只改 QML，在线发送成功才接受设置，占用时拒改。连接通知到达时同步最新 QML 值，初次同步失败关闭该连接；Handle 首连先登记可发送连接再通知。删除设备速度缓存/属性/通知，GimbalMotion 保留工作线程运行限速。目标命令、任务和 Collector 链不变，共享网口按上条迁移。详情见技术说明与维护操作。

- 最新铭辰速度归属（2026-10-23 用户定）：McztModule 独持 panSpeed/tiltSpeed，创建参数提供范围、步距和默认值，控件占用时拒改并回读旧值。手动定位/扇扫/循环显式传值；任务启动从所选 QML 官邸取运动参数，边界转换为 GMBMoveParameters 后按值进入三个独立协程，再交 collectorFor(target, hold, parameters)。铭辰缺速度拒绝造斗；预览只检查角度。速度量化/钳制与协议组装留在 C++，后端旧速度成员、属性、通知和写口删除。Collector 指令、重试、消费链不变；虚拟云台速度随后按上条迁移，共享网口设置按上条迁移。详情见技术说明与维护操作。

- 最新视强设置所有权（2026-10-23 用户定）：SqafModule.qml 独持五个串口选中下标、两个点动速度和预置位编号；连接/控制分区只编辑官邸状态，设置日志由 QML 发出。connectionParameters/controlParameters 仅提供选项、范围和默认值；open 显式收五个下标，方向命令收使用轴速度，预置位命令收编号。C++ 保留枚举、索引/编号校验、速度钳制和协议组装，删除对应设置成员、属性、通知与无参旧入口。铭辰速度随后按上条迁移，共享网口设置按上条迁移。

- 最新命令入口（2026-10-23 用户定）：供 QML 主动调用的命令使用动作名，视强、虚拟云台和虚拟卡连接统一 open/close；末端同名槽显式调用父层，虚拟卡连接实现合入 open，换云台共用该入口。视强预置位/自检/回报模式/查询/点动及铭辰扫描入口均去掉 on 前缀。网口表单随后按上条直接调用 open/close，连接请求信号和中转删除。真正的回调、虚函数钩子、onConsume 和必要 Qt 槽适配保持。此类改名、接线与薄转发整理只需构建新程序后冒烟；详见维护操作。

- 最新单卡设置所有权（2026-10-23 用户定）：DAQModule.qml 独持累积时间、目录 url 和保存开关；DAQControl 只编辑该官邸状态。型号以 acquisitionParameters 交范围、初值及当前工作目录的初始 URL，不保存可编辑副本。startTest(accumSec, save, folder) 一次交入协程快照，C++ 仅在启用保存时校验本地 URL 并转 QDir；国耀 sendParams(accumSec) 显式接值。删除 DAQ 的 accum_/saveDir_、getter/setter/通知/属性及累积默认值构造参数，设置日志由 QML 发出。单卡停止统一为公开 cancelTest()，直接 reset 协程；删除 stopTest/onTestStop 和空闲判断，停止按钮日志归 QML，末端同名槽只用于 Qt 元对象接入。任务设置随后也按本页最新停点迁入各自 QML 官邸。

- 最新 DAQ 接口与预析构收紧（2026-10-23 用户定）：只保留 PreDestruction 一条清理链，关停位置按线程访问和实际清理边界判断。七个末端不再重复关闭线程；DAQ 先 stopWorker，再 cancelTest 结束本层测试协程，最后接续 Device 关闭收包、统一发 retiring、撤运行槽和锁。虚拟卡先停自身主线程定时器，再接续 DAQ；各层本地清理完成后才调用父层。父层预析构仍在末端析构体内执行，早于角度缓存/报警状态等派生成员销毁；虚拟卡历史查询只在主线程，后台持输入快照。关闭入口归各线程源且不逐级接续；DAQ 析构保留末端构造失败所需的 worker 关停。prepare/prepareAll、族级 accumMin/Max、connectConsumer 已删。范围由官邸 acquisitionParameters 交 QML，任务在 QML 取已登记卡范围交集；Collector 钳制实际值，国耀随 buildStart 发参数。单卡保存开关仅由 QML 持有，启动按值交协程；onConsume 在具体构造函数接 worker。详情见技术说明、协作约束与维护操作。

- QML/C++ 所有权边界（2026-10-23）：末端内部只读属性拥有唯一且精确型号的 C++ 后端，工厂创建时检查族归属并设置 QObject parent，QMLDeviceHub 以族类型列表接入；根属性不借出后端。QML 继承页面类型，同时组合持有后端，不跨语言多重继承。直接静态装配中，型号控件借用表单对象以避免反向依赖所属具体页面类型；后端和名单约束不放松。

- 最新设备管理（2026-10-23 用户定）：DeviceHub.h 已删除，QMLDeviceHub 声明七个设备 QML 官邸，各自拥有 final C++ 业务子对象；三个任务也由 QML 入口持有。Workbench.h 仅启动引擎，pages 是 QML 模块列表，顶层只摆放页面并订阅只读状态，不接收内部设备指针或原始模板参数包。任务发起经 QML，协程内部 Collector/begin/锁/消费链保持。设备 stop/wait 收包后通过 retiring 同步撤销任务和虚拟卡借用，再继续清理；不依赖兄弟模块析构顺序，不加预析构状态或退出排空。仍为七设备三任务常驻页面，未新增动态 Tab 按钮。详情见技术说明、协作约束和验证记录。


- 最新虚拟采样（2026-10-23 用户定）：SimCardHandle 的累积 QTimer 移到主线程，收命令时固定 RxTime 起止窗口，到点经虚拟卡 QML 官邸、所选云台 QML 官邸向角度图同步取数，并读取设备场景历史，再异步交 Handle 工作线程合成；无阻塞取数/超时封装。缺数据静默不产帧，保留既有看门狗重试。GMB 删除 currentWorld/latestWorld_/worldGate_，publishPose 薄转发删除，主线程投递内直接换算并发信号；GMB 后端不持图窗指针，angleHistory_、属性读写口和反向登记已删除；到点取数经 QML 官邸查询，图表缺席返回空数据；独立采前 prepare 已随最新接口收紧删除。角度图保留原始 RxTime，并按型号配置保留一小时历史，显示窗仍两分钟；风场历史改主线程值持有，删除共享槽和锁。后台按角度/风场变化点累积，帧数累计后取整，避免高频回报令每段舍成零。虚拟线协议携带请求号，makeSelf/重试生成新号，旧结果由 Collector 拒绝；停止先撤 GUI 定时器，再等独立后台退出。文件格式和真实卡协议不变。详情与验证见技术说明、维护操作和 tests/device-lifecycle/。

- 最新云台行程边界（2026-10-23 用户定）：四个行程常量只归各型号，官邸直接给定位区及铭辰控制区的 QML 属性赋值；GMBDevice 删除范围成员、getter、构造参数，官邸删除对应 Q_PROPERTY。族层只排列连接、定位、控制三个分区。任务预览调用官邸只读 withinTravel(pan, tilt)，与协程造 Collector、手动发令共用型号判据；预览不创建 Collector、不发令或记日志。生产 Collector 请求仍由协程发起，未增加 UI 工厂入口。模板与 QML 按值保存范围，无额外保活状态。详情及验证见技术说明与维护操作。

- 公共页面与顶层装配（2026-10-23）：ModulePage 是业务页面基类，左侧 TabPane、右侧 Rail 与末尾 LogSection；Workbench 只摆放已有设备/任务实例。页面常驻、标签直接订阅状态、currentPage 只在窗口；保留设备 480/0、任务 560/12、侧栏 400 及最小宽度汇总。切页不创建/销毁后端，不恢复 C++ pages/statuses/refresh 缓存。

- UI 目录边界（2026-10-23）：UI/Controls 提供基础输入和 Section，UI/Chart 提供绘图，UI/Page 提供公共页面、子标签、侧栏和日志，UI/Workbench 只负责主窗口及页面摆放。Task 提供设备选取、落盘和运行业务；具体计划与协程各自独立。生产 QmlTemplate.h/js 均删除，原生 QML 类型实例化取代地址与创建闭包。



- 最新风廓线存储（2026-10-21 用户定）：`VerticalWindProfileUnit` 按值保存 RxTime、起始高度、层间距和 `vector<LinAlg::Vec3>`（ENU）；删除 WindLayer 和逐层高度/风速/风向。高度等间隔，帧按索引算高度、按高度直接定位并插值向量；单点仍保留正层间距，空/非法网格不可采样。VerticalWindProfileQml 的元类型与 QML 登记已合入 VerticalWindProfile.h，删除独立注册头。定长环、绘图/保存/虚拟采样继续共享 const 整帧；反演直接存 ENU，风羽从水平分量画图，风文件在保存边界转换原字段。虚拟源与真值图共享固定网格帧，源历史的探测器参数按值存；查询与追加现均归主线程；角度历史和虚拟采样按上方 10-23 决定完成，不采用阻塞采样。入口见 tests/wind-profile/、技术说明与待办。

- 最新时间边界（2026-10-20 用户定）：云台 onStream、主线程投递和 anglesReady 全程按值传 RxTime，QML 原样转交；仅 AngleChartItem::append 内部转横轴 double 秒。RxTimeQml 只登记原类型，不增加字段或转换口；2026-10-21 按用户要求合入 RxTime.h，删除独立注册文件，该头直接依赖 Qt Qml。设备不再暴露绘图的时间表示。

- 绘图装配（2026-10-23）：具体 QML 官邸直接声明图窗，内部 C++ chartParameters() 交固定规格值，不向顶层交业务指针或模板参数包。GMB 不恢复 angleConfiguration_ 或规格缓存，Surface/2D 控制与显示分层保持。图窗和信号在末端连接，公共页只排列子标签。

- 最新整理（2026-10-20 用户定）：安装标定与云台手动命令均由下层报告失败、最终 QML 调用处记录成功。世界角定位由 QML 用 mounting.gimbalAngles 换算后调用 bool issueGoTo，删除 goWorld/goGimbal 与定位链的 what；停止、扇扫、方向点动等共用发送路径也返回 bool。安装标定的 applyMounting/onApplyMounting 中转已删；变化通知用族基纯虚、官邸 Qt 信号 mountingChanged(const WorldModel &)，QML 直接消费完整姿态。三个 mount* 读口已收敛为 mounting 值属性；2026-10-21 按用户要求将 WorldModelQml 合入 GimbalModel.h，模型头直接依赖 Qt Qml，删除独立注册文件；删除通用 taskSettingChanged，速度变化不再触发计划预览。DAQ/GMB begin 直接 move 完成回调，删除手写转参 lambda。详见技术说明“面板日志”及维护操作。

- 最新任务整理（2026-10-20 用户定）：Task 已改为 TaskBase → FixedTask / CycleTask / SnakeTask 两层。C++ 族基负责设备登记、启动校验、启停、唯一协程持有者、进度与 logMessage；设备选择和保存草稿归 QML 官邸；三个官邸的 QML 持世界角输入/预览，C++ 各有独立 run 协程。BeamPlan/RunPlan 已删除；协程按输入顺序生成云台 Collector，等待器经 begin 验型启动，结果仍返回 Collector 供读取实测角和生成 DAQ 上下文，不合并生成/提交或新增 goWorld 工厂重载。设备验锁仅 lockMatches/canEngage 两级；DAQ/GMB 的原型工厂统一叫 collectorFor，等待器仍经 begin 分开提交。旧 AcqTask、TaskShape 和 C++ TaskPage 已删除，Workbench 只装配；任务页直接监听任务自身日志。具体任务析构首句取消协程，先于派生状态及设备拆除。准确接口、快照及验证见技术说明与 tests/device-lifecycle/。
- 最新页面拆分（2026-10-20 用户定，目录按 10-21 边界更新）：单轴采集、环形四轴、蛇形四轴三个常驻任务页各持具体任务，设置、状态与日志独立；公共外壳 WorkbenchPage 归 UI/Workbench，计划预览和罗盘留在 Task，官邸向工作台交主区与计划区 QML；计划输入页分别放入 Fixed、Cycle、Snake，环形与蛇形各自维护，不抽取共享四束页面。停稳等待、累积时间及设置生效提示直接放在公共运行控制区，TaskTimingFields 已删除；原 SaveSection 已删除；按 10-21 业务边界，落盘现由 Task/TaskSaveSection.qml 提供，时间设置与启停归 Task/TaskRunSection.qml，均不写入顶层公共页面。顶部设备左对齐、任务右对齐，两端组名保持；全部标签取最大自然宽度等宽排列。设备官邸各提供主名称、副名称，名单与身份提示统一组合，国实副名称补全 UDP · HOM|CDL。蛇形先采 0，再循环 1→2→3→2→1→0，在 3/0 后同步并更新会话；锁、取消、消费链保持。
- 主线是 Windows / MSVC / C++20 / Qt 6 QML + QRhi / Direct3D11，头文件为主。七台设备，三个固定编排的任务对象；详见技术说明。
- 最近完成：Collector 解析前移，Collector/worker/绘图/落盘统一 double（Handle 仍传字节）；退出按现状保留依赖安全约束。下述记录按主题保留完成依据，未完成事项以待办导航为准。
- 当前接续：**新版 QRhi Surface 已通过主程序验收，VTK 已移除，主窗口切到 Direct3D11**（2026-10-17 用户定）。原型外观已验收：三轴同算法的字顶朝轴文字、无 Roll 旋转、网格与轴同色、按数据/显示尺寸换算网距、固定宽高各 2 倍 SSAA。生产与独立程序共用 `include`，演示源独立在原型目录。新裁定：不提供 X/Y 数据域缩放或颜色选择；保留整幅视图滚轮缩放，Z 用 double 钳值范围，两端相等 = 不钳/自动全范围。worker、算法、控制层统一 `QVector<double>`；绘制层按实例行列 reshape，短帧补零、超长取前 N 项，double 钳值/归一化后才转 GPU float。`SurfaceChart.qml` 持最新原谱、Z 范围并负责切页/窗口隐藏/最小化门控；隐藏只留最新谱。各采集卡只保留共享 Surface；旧图、颜色表、旧成员/属性/数据监听接线与构建打包依赖均已移除。新谱文件现已统一小端 double，保留无头格式和路径；允许小数，拒绝非有限或负值，详见下方落盘停点。主窗口与独立程序统一 D3D11；CMake 不查找、不链接 VTK，窗口 4× MSAA 保留 2D 图的抗锯齿，Surface 保持固定 SSAA。HOM 现码是 80 门×160 频点，未因口头 160×80 而改变协议。详情见[绘图说明](prototypes/rhi-spectrum/README.md)、[在线验证](prototypes/sim-surface/README.md)与[待办](docs/maintenance/backlog.md)。
- `sim-only` 核查基线为 `78131b8`。主线虚拟设备显式连接，精简版自动连接；不要把两支行为混写。主线版本 1.1.0，精简版后续按 1.1.x-sim。
- 功能议程和硬件实测都在 [待办](docs/maintenance/backlog.md)。用户问“下一步”时读它；主线封存清单中的动画、时钟、主题与坐标标题已完成，不重开。
- 最新完成（2026-10-18 用户定）：**2D 独立控制器已删除；3D 原谱和 Z 范围已移到 SurfaceChart.qml**。QML 直接创建绘图器，配置在组件完成前一次交入；设备只发 GUI 线程数据和固定规格，不持图表。2D QML 只装配、接线和联动，隐藏仍收齐角度/风羽历史。SurfaceItem 只留处理后的 float 显示快照；旋转、缩放由 C++ 监听，resetCamera() 无参，均不重传原谱。chartItems 借出清单、ChartHolder 与 Workbench 摘还流程已删；虚拟风场首列取现有业务快照。详情与验证见绘图说明和待办完成记录。
- 最新整理（2026-10-18 用户定）：按复查统一创建配置，角度/风羽 C++ 与 QML 共用校验及初始化、设计窗仅在基类；私有化时间锚/交互标志与具体图的点列。2D resetView 只供双击，Surface 删除 QML 重复准备计数、诊断帧号参数和自接的 viewChanged 信号；旧注释已更新。详细接口与验证见绘图说明。同期提出的解析前移及功率谱统一 double 均已完成，见下述阶段与[待办完成记录](docs/maintenance/backlog.md)。
- 生命周期入口（2026-10-20 用户定，关停顺序按上方 2026-10-23 停点）：末端 PreDestruction 为 private，父层为 protected，外部只能正常析构；虚析构进入 final，析构首句执行预析构，先停止并等待实际访问源，再清理其依赖。预析构状态位及业务门禁已删。DeviceLifecycleLayer / FinalDevice 在类内检查实际成员指针类型，函数体顺序仍靠纪律。onStream 为必传回调，decodeStream 仍纯虚；QML 所有权及 retiring 撤借用取代旧 Hub 的成员顺序依赖。验证见 tests/device-lifecycle/；退出排空和保存等待保持现状。

- 最新完成（2026-10-18 用户定）：面板日志缓存与接收时间已移到 `LogSection.qml`；设备各层直接共用现有 Handle 的 `logMessage`，QML 经只读 `device.logSource` 属性监听，由 Qt 把跨线程发射送回 GUI 处理；任务重整后，任务官邸转交 TaskBase 的 `logMessage`，设置日志直接由 QML 官邸发出，公共页监听官邸信号，不再需要 task.logSource 借出层。DeviceLog、poster、日志回调、logRequested、自身中继、Handle→Device 与 AcqTask→TaskPage 日志转发已删除。常驻页隐藏仍接收，最近 50 条；组件销毁释放历史。采集时间与日志落盘待办不变。

- 最新完成（2026-10-18 用户定）：**类型化 Collector 与自动消费链已接通**。DAQ/GMB 仅在 `begin()` 族入口验型，内部启动、重试及 DAQ worker 均保持具体 Collector；国耀两规格为不同模板类型，三种云台也各有类型。const makeSelf 精确返回自身类型并保留不可变上下文。DAQ 开采前写入朝向/保存/会话/sync，主线程收到完成消息先发具体 `onConsume` 排队给 worker，再交结果给协程；旧 consume、任务 deliver 与单卡回送已删。完成消息按 run_ 判空停表，旧完成消息不影响仍在运行的新尝试；已完成卡不因整组失败或普通任务取消而丢失，未完成/被重试替换的尝试不消费。GMB 仍由 onStream 连续画图，无处理器。随后已完成下述 Collector 解析前移及 double 落盘。

- 最新完成（2026-10-18 用户定）：**解析已前移到 Collector**。Handle 仍传 QByteArray，国实直接保存 HOM/CDL 双 double 数组，国耀与虚拟卡保存单 double 数组，各型号 constFrame() 只读交完整帧。DAQCollector 的统一字节缓冲/旧 frame() 已删，worker 的旧解包/加宽函数已删；拟合、反演与保存留在 worker。国实要求整元素包并拒绝超过剩余容量的包，国耀原有帧号/包序规则保持。虚拟句柄量化未变。入口见 [Collector 验证](tests/collector-data/README.md)与待办。

- 最新完成（2026-10-18 用户定）：**新功率谱统一小端 double 直接落盘**，路径、行主序、尺寸和无头格式保持；删除 uint64 中转及非 const 访问造成的深拷贝，入口 move 共享份额给线程，校验有限/非负后直接写入。建目录、打开、写入字节数及 flush 均检查。只负责新数据，不兼容旧文件；未来按需写转换工具。模拟量化、风文件及 detached 退出等待未改；三份格式/操作说明和测试已同步。入口见 [保存专项验证](tests/spectrum-save/README.md)与待办完成记录。

- 最新范围（2026-10-18 用户定）：**退出只要求生命周期安全，接受未处理数据丢弃和未完成保存中断**。保留现有同步预析构及收包/在途 worker 的停止等待；不新增全局禁入状态、完成帧队列、排空编排、保存等待或结果汇报。只在查明实际依赖错误时再改实现；具体边界见待办“退出收尾的范围”。普通取消/整组失败保留已完成帧的行为不变。

- 协议澄清（2026-10-18 用户定）：国实单次发完即停，缺包由看门狗重采；国耀常发流已经按功率谱 FrameID 区分帧。不把这两项列为尾包混帧的待修问题。当前文档与旧注释已按职责整理；细节见技术说明“谱与风”，历史选型及验证记录保留当时口径，不作为现状。

#### 按任务阅读

| 任务 | 先读 |
|---|---|
| 改任何代码 | [协作与设计约束](docs/maintenance/working-agreements.md)，再读相关源码 |
| 设备、任务、线程、生命周期 | [技术说明](docs/maintenance/project-context.md)的“设备与任务” |
| 云台角度、坐标换算、反演 | 技术说明的“坐标与数据” |
| 图表、缩放、主题、QML | 技术说明的“显示层” |
| 数字样机 | 技术说明的“仿真链路”；对外交付另读 `docs/sim/` 两份说明 |
| 构建、验证、打包、汇报材料 | [维护操作](docs/maintenance/validation.md) |
| 查阅 3D 选型依据 | 现行实现先读 [共享绘图库](prototypes/rhi-spectrum/README.md)；历史依据见 [最小需求与两案成本](docs/maintenance/3d-graphs-vs-qrhi.md)、[Graphs 旧功能核对](docs/maintenance/3d-graphs-feature-audit.md)和[方案总表](docs/maintenance/3d-rendering-options.md)，不据旧文重开选型 |
| 上下文覆盖与迁移边界 | [迁移覆盖记录](docs/maintenance/context-sources.md)、[迁移核查](docs/maintenance/context-migration.md)；不作为旧聊天检索入口 |

#### 必须保持的协作约定

- 用中文沟通。已有“用户定”不自行推翻；确需改变，先解释具体原因。注释描述当前行为与理由，历史放提交说明。
- 提交说明用中文 `type(scope): 标题`，正文写改动、理由、验证；用户裁定的标题保留“（用户定）”。不得用“验证同上”暗示未执行的检查已执行。
- 当前是本机桌面环境：本地历史约定在 master 工作、提交改动，**推送须有用户指示**。云端约定是每轮提交并推送工作分支，合并 master 由用户决定。按实际环境执行，不把两套规则互相套用；用户本轮另有要求时从其要求。
- 不用 `friend`；不为未来假想需求加抽象或公开接口；可变数据通常私有。既有基类例外和尚未对齐的地方见协作约束，不能凭一句简写批量改代码。
- 启用 `QT_NO_KEYWORDS`：用 `Q_EMIT / Q_SIGNALS / Q_SLOTS`。同模块 QML 不写 `import Lidar`。
- 验证范围（2026-10-23 用户定）：此类命令改名、接线和薄转发整理的小改，增量构建新程序后只跑 8 秒离屏冒烟并比对基线，不默认跑完整四件套。其他改动仍按既有四件套：Release /W4 零警告、单头编译、离屏冒烟、CMake 配置 qmllint；新增验证按改动风险选择。
- 新决定写进对应说明；用户搁置的事立即写入 [待办](docs/maintenance/backlog.md)，包含日期、意图、现状和待定点。根入口只同步停点，避免多份清单漂移。
- 汇报材料采用单文件 HTML；内容面向非软件背景老师，讲可感知变化。规则与产物位置见维护操作。

#### 文件保存边界

日常工作只需要本仓库与 `C:/Users/lateef_zhou/.codex/lidar-tools/` 的已核查工具。
2026-10-17 用户明确要求一次迁移完成，不以长期存档或回查 Claude 聊天补足上下文。新会话依据这些维护文件、源码和 Git 提交继续工作，不读取旧助手笔记或聊天。未决技术事实用当前源码/官方资料核实；若缺少用户意图则直接问清，不猜测历史决定。
需要保留的验证记录和少量项目素材统一放 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`，不含旧聊天库。旧 `CLAUDE.md` 退出当前工作树；Git 已有提交仍保留正常项目历史，不改写。
2026-11-04 用户定：Device.start 先验 canEngage 再验原型，允许在线替换未完成请求；HandleT::send 后统一以 if/else 设置看门狗，正超时重启、非正超时停旧表；发送失败不自动撤单，返回 true 仅表示请求已接受。旧请求已取得的完成权仍交付，未完成旧回调不通知，调用方负责旧等待寿命。专项、增量构建和冒烟通过；本地提交，未推送。

### 2026-11-13 通道规格尺寸命名（用户定）

DAQChannelSpec 的尺寸改为 rangeGateCount（距离门数量）和 frequencyBinCount（每门频点数量），同步 Algorithm、TaskCore、四类采集卡规格及主程序测试。静态 Spectrum 的数组长度与行主序不变；通用二维传输对象及 SpectrumLike 的 rows/columns 读取接口保持。

本地源码覆盖下，主程序 build/virtual-lifecycle Release 增量构建通过，daq_request_lifecycle 1/1 通过。算法库和各官邸的独立验证记录见各自提交。未更改远端固定版本，暂不推送。

### 2026-11-13 不可变墙钟数组与静态风廓线（用户定）

WallClockArray 的固定数组元素和时间戳均为 const；VerticalWindProfileUnit<Spec> 定义在 DAQChannelSpec.h，继承规格与墙钟数组，高度角为 const。算法先完成局部结果数组，再一次构造整帧。不可赋值对象由历史中的共享指针替换；WallClockElement、历史单调追加及区间抽取未改。异构 Qt/绘图/保存入口用保活原帧的 WindProfileView，只借用数组，不复制风矢量；动态仿真风场保留自己的不可变 Frame。

Windows/MSVC Release 验证：Algorithm 5/5（新增不可写、不可赋值、右值借用拒绝、历史覆盖后共享保活），ChartCore 4/4，TaskCore 5/5（含静态帧落盘），SimCardDevice 2/2，HfnlDevice 1/1，LidarQDevice 1/1，cdl5Device 3/3，主程序 wind-profile 1/1，共 22 项通过。相关独立头文件目标随模块构建通过。原 build 的 LiDAR_DataACQ 与 laser_assembly 构建通过，无编译器 warning C/error C；qmllint 目标通过。

原程序八秒离屏冒烟通过；装配验证确认四设备、三任务、唯一后端、CDL 九图与整帧共享历史，八秒正常退出。离屏日志有 Qt 字体目录缺失提示；装配使用 Null 图形后端另有 No QRhi 提示，不作为真实 GPU 渲染验证。测试发现旧 editor-submit 替身仍按旧对象读取速度，已同步为数值参数；radialReady/FirstBin 的旧测试引用也已适配。

证据：build/immutable-final-build.log、immutable-qmllint.log、immutable-smoke.err、immutable-assembly.log，以及各模块现有构建目录的 CTest 记录。本轮仅本机源码覆盖验证，未验证 Linux 或操作实物；远端固定提交未更新，不推送、不发 Release。


### 2026-11-13 合并风廓线整帧中间层（用户定）

删除 WallClockArray，VerticalWindProfileUnit<Spec> 直接公开继承 Spec 与 std::array<const optional<Vec3>, Spec::rangeGateCount>，直接持有 const 时间和高度角。数组遍历、下标、尺寸接口直接使用基类；共享指针替换、算法和 WallClockElement 保持。公开数组借用遵循标准容器寿命，不能借临时帧后长期保存迭代器。

Algorithm Windows Release 及独立头文件构建通过，CTest 5/5；TaskCore 重新构建 processing_contract/saving_contract，2/2 通过。主程序原 build Release 增量构建通过（无编译器 warning C/error C），八秒离屏冒烟通过，仅有原有 Qt 字体目录提示。证据：build/profile-flat-build.log、profile-flat-smoke.err，模块构建目录对应 profile-flat-build.log 与 CTest 记录。本地提交，不推送，远端版本未更新，未操作实物。

### 2026-11-13 最终帧内填充与大数组禁拷贝（用户定）

VerticalWindProfileUnit 构造时固定 const at/elevationDeg，数组元素可写；反演直接填入最终对象，完成后发布只读共享份额，不搬运临时整帧。Spectrum、RadialWind、VerticalWindProfileUnit 显式禁拷贝且不提供整对象移动；WindField::Frame 与 WallClockHistory 禁拷贝，保留转移动态缓冲的移动。旧动态传输类型与小值 Vec3 本轮保持。

Windows/MSVC Release 验证：Algorithm 5/5、TaskCore 5/5、ChartCore 4/4、SimCardDevice 2/2、主程序 wind-profile 1/1，共17项通过；模块公开头独立编译随构建通过。覆盖固定数组禁拷贝/禁移动、构建期元素可写、const 元数据、发布前后数组地址不变、动态风场缓冲移动、历史保活和实际静态帧保存。

原 build 的 LiDAR_DataACQ 与 laser_assembly 增量构建通过，无 warning C/error C。装配验证通过（四设备、三任务、九个 CDL 图页、共享帧历史），原程序八秒离屏冒烟通过。日志保留原有 Qt 字体目录提示，Null 后端装配另有 No QRhi 提示；不代表实际 GPU 绘制验证。证据：build/profile-inplace-build.log、profile-inplace-assembly.log、profile-inplace-smoke.err.log，各模块构建目录 inplace-build.log 与 CTest 记录。

说明和测试同步，保持保存格式、反演公式、历史抽取和取消链；未操作实物、未做 Linux 实测、不推送，远端固定依赖未变。
## 2026-11-14：数组无用户入口与径向风直接依赖（用户定）

- Algorithm 删除 `LinearArray2D::axes()`；绘图轴继续直接构造。FamilyCore 的 `RadialWind.h` 补齐 `<memory>`、`<utility>`。算法、数据布局与共享份额传输不变，UICore 依赖拆分仍暂缓。
- Windows/MSVC Release：Algorithm/build-core、FamilyCore/build-family 与主程序原 build 增量构建通过；两库公开头独立编译通过，module_smoke 各 1/1 通过。构建日志未发现 C++ 编译警告或错误。
- 主程序原入口的可执行文件已更新，8 秒离屏存活检查通过，stderr 为空；随后仅终止本次测试进程，不作为自然退出或硬件验证。
- 证据：三个 build 目录的 axes-cleanup-build.log，两库 Testing/Temporary/LastTest.log；主程序 build/axes-cleanup-smoke.{out,err,json}。未运行 Linux、板端或远端拉取验证。本地源码覆盖与远端固定版本保持，仅本地提交，不推送、不发 Release。

## 2026-11-14：二维谱行借用入口收紧（用户定）

- Algorithm 的 LinearArray2D::row 限定 const &，const && 重载显式删除；补充普通与 const 左值可调用、两种右值拒绝的编译期断言，以及 span 不保活数组、借用期间存储和布局须有效的契约。
- 算法、数据布局和共享份额传输保持不变，UICore 依赖拆分继续暂缓；本地源码覆盖与远端固定提交未改。
- Windows/MSVC Release：Algorithm/build-core 增量构建及公开头独立编译通过，object_policy、module_smoke 2/2 通过；主程序原 build 增量构建通过。两份构建日志未发现 C++ 编译警告或错误。
- 原入口可执行文件已更新；8 秒离屏存活检查通过，stderr 为空，随后仅终止本次测试进程。不代表自然退出或硬件验证。
- 证据：Algorithm/build-core/row-borrow-build.log 和 Testing/Temporary/LastTest.log；主程序 build/row-borrow-build.log、row-borrow-smoke.{out,err,json}。未做 Linux、板端或远端拉取验证。本地提交，不推送、不发 Release。
