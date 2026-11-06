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

# LiDAR_DataACQ：维护入口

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

## 开始工作

1. 核对当前分支、未提交修改、最近提交；本文件的版本与停点是带日期的快照。
2. 读下面的当前停点，再按阅读表打开相关文件。不默认遍历聊天档案。
3. 区分三种信息：**用户已定**是约束，**代码现状**是可验证事实，**待定**不能擅自落实。
4. 当前用户指示优先。代码与旧裁定冲突时记录差异、核查依据；代码存在本身不等于用户批准。

## 官邸分仓前的接口收尾（2026-10-26 用户定）

后端改由各具体 QML 页通过 Qt 附加对象创建，中央工厂和 QMLDeviceHub 已删除。任务只接收 GMB/DAQ 族引用，运行参数自持并在启动时固定；AcqSaver、TaskBase、共用任务/族控件已移到 TaskCore 默认关闭的可选目标。设备页直接继承 ModulePage，通用工作台归 UICore。国耀现由独立 LidarQDevice 仓库提供两种设备，九官邸发布与接入见本页最新停点。完整边界见 [模块说明](modules/README.md)，验证与发布状态见 [维护操作](docs/maintenance/validation.md)。

## 当前停点：设备组合与线程内处理（2026-10-26 用户定）

GMB/DAQ 族组合持有 Device，分别继承 QObject / QThread；Device 的 onStream/onConsume 是回调，onCompleted 已删。各 DAQ 官邸 run 内创建局部锚点和持久处理 lambda，四束环只在闭包内；DAQWorker、sink_、moveToThread 和额外线程成员已删。初始化只做一次同步交接，完成帧先提交消费再通知协程，预析构仍先停线程后清理。QML 只读事实/日志从 backend.device 获取，不增缓存；族的 objectName/parent 仍指官邸身份与页面。回调工厂可类内定义。完整契约及验证见维护说明；旧 DAQWorker/继承形制记录已被本项取代。

## 当前停点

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

## 按任务阅读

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

## 必须保持的协作约定

- 用中文沟通。已有“用户定”不自行推翻；确需改变，先解释具体原因。注释描述当前行为与理由，历史放提交说明。
- 提交说明用中文 `type(scope): 标题`，正文写改动、理由、验证；用户裁定的标题保留“（用户定）”。不得用“验证同上”暗示未执行的检查已执行。
- 当前是本机桌面环境：本地历史约定在 master 工作、提交改动，**推送须有用户指示**。云端约定是每轮提交并推送工作分支，合并 master 由用户决定。按实际环境执行，不把两套规则互相套用；用户本轮另有要求时从其要求。
- 不用 `friend`；不为未来假想需求加抽象或公开接口；可变数据通常私有。既有基类例外和尚未对齐的地方见协作约束，不能凭一句简写批量改代码。
- 启用 `QT_NO_KEYWORDS`：用 `Q_EMIT / Q_SIGNALS / Q_SLOTS`。同模块 QML 不写 `import Lidar`。
- 验证范围（2026-10-23 用户定）：此类命令改名、接线和薄转发整理的小改，增量构建新程序后只跑 8 秒离屏冒烟并比对基线，不默认跑完整四件套。其他改动仍按既有四件套：Release /W4 零警告、单头编译、离屏冒烟、CMake 配置 qmllint；新增验证按改动风险选择。
- 新决定写进对应说明；用户搁置的事立即写入 [待办](docs/maintenance/backlog.md)，包含日期、意图、现状和待定点。根入口只同步停点，避免多份清单漂移。
- 汇报材料采用单文件 HTML；内容面向非软件背景老师，讲可感知变化。规则与产物位置见维护操作。

## 文件保存边界

日常工作只需要本仓库与 `C:/Users/lateef_zhou/.codex/lidar-tools/` 的已核查工具。
2026-10-17 用户明确要求一次迁移完成，不以长期存档或回查 Claude 聊天补足上下文。新会话依据这些维护文件、源码和 Git 提交继续工作，不读取旧助手笔记或聊天。未决技术事实用当前源码/官方资料核实；若缺少用户意图则直接问清，不猜测历史决定。
需要保留的验证记录和少量项目素材统一放 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/`，不含旧聊天库。旧 `CLAUDE.md` 退出当前工作树；Git 已有提交仍保留正常项目历史，不改写。
2026-11-04 用户定：Device.start 先验 canEngage 再验原型，允许在线替换未完成请求；HandleT::send 后统一以 if/else 设置看门狗，正超时重启、非正超时停旧表；发送失败不自动撤单，返回 true 仅表示请求已接受。旧请求已取得的完成权仍交付，未完成旧回调不通知，调用方负责旧等待寿命。专项、增量构建和冒烟通过；本地提交，未推送。
