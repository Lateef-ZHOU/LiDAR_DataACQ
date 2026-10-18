# 设备预析构验证

本探针只连接自己创建的虚拟设备，不连接真实硬件、不写采集文件。生产接口不为测试开放内部状态。

在仓库根运行（CMake/CTest 路径见 `docs/maintenance/validation.md`）：

```powershell
& $lidarCmake -S tests/device-lifecycle -B build/device-lifecycle -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/device-lifecycle --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/device-lifecycle -C Release --output-on-failure
```

覆盖：

- concept 正反例：本层覆写、继承父实现、非 final/抽象类型；两个纯虚钩子补齐后可构造。
- 四个场景各 12 轮：阻塞中的收包回调遇到显式预析构、末端析构首句关停、建连未完成时关停、重连间隙关停。信号量控制次序，检查回调退出后才清理、成员销毁时无在途访问，取消/放锁/清理只发生一次。
- 阻塞中的 DAQ worker 必须退出后才清理设备；预析构之后的 consume 不再投递。
- Handle 连接/断开日志与设备收包日志直接共用 Handle 信号，真实 QML Connections 处理器调用测试审计对象断言当前线程为主线程；主线程不处理事件时 QML 不提前执行，顺序正确且没有重复。
- 同一处理器直接监听 AcqTask，验证任务设置、停止操作和工作线程发出的任务日志在 GUI 线程处理，既不遗漏也不重复。
- 虚拟云台连断 5 轮；预析构后积压的角度消息不再发布。
- 实际 DeviceHub 运行虚拟云台和虚拟采集卡，收到一帧完整、经 worker 处理的谱后，在测试采集仍运行时销毁，重复 3 轮。

下列两个目标不参加正常构建，**必须编译失败**。检查 MSVC C2259 指向 MissingStream::onStream / MissingDecode::decodeStream，不能把任意编译错误视为通过：

```powershell
& $lidarCmake --build build/device-lifecycle --config Release --target reject_missing_stream --parallel 4
& $lidarCmake --build build/device-lifecycle --config Release --target reject_missing_decode --parallel 4
```

析构首句的屏障测试验证成员清理顺序，不证明任意析构入口与跨线程虚派发都安全。生产和独立所有者仍须在设备完整时提前 PreDestruction；重复调用由末端幂等返回。新增/修改设备时人工检查：析构首句调用、所有执行源先停并等待、父层显式接续。真实串口/Npcap 的阻塞唤醒与耗时需硬件验证，测试不代表 detached 落盘线程已等待完成。
