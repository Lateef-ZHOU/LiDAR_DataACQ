# 仿真设备生命周期与协程验证

本分支不加载实物型号或串口/抓包库。仅保留虚拟设备以及测试专用 Handle、Collector、worker；真实实现的设备族、等待器和三个协程仍参与验证。

```sh
cmake -S tests/device-lifecycle -B build/device-lifecycle -DCMAKE_PREFIX_PATH=/path/to/Qt/6.11.2/gcc_64
cmake --build build/device-lifecycle --config Release
ctest --test-dir build/device-lifecycle -C Release --output-on-failure
```

Windows 指向 msvc2022_64，使用 Release /W4 /WX；Linux 使用 GCC 的 Wall/Wextra/Wpedantic/Werror。缺失流钩子的负向目标 reject_missing_stream / reject_missing_decode 应编译失败，不属于默认构建。

## 保留的检查

- 用信号量固定收包、主线程完成消息、worker 执行和析构的交错；同步关闭后才清理被访问成员。禁止异线程关闭和线程自等待。
- 设备族入口拒绝不属于自己的 Collector，重试保留上下文；旧完成消息不能停止新任务看门狗，旧尝试不能重复消费，已完成卡不因组失败或普通取消丢失。
- 固定、循环、蛇形分别调用独立协程，验证束序、两端同步/会话边界、锁、撤单、重启及任务启动时工作目录快照。
- 精确 RxTime 传递，QML 主线程日志接收；角度图窗口查询、主线程定时取数、窗内角度/风场变化、空输入静默、取消/重试/销毁和旧结果隔离。
- 虚拟设备的连接、发令失败日志、安装标定验锁、借用设备退场取消和锁释放。

实卡类型组合、铭辰速度报文及 Pcap 表单/重连快照测试已随实物型号移出本分支；不把未执行的主线硬件检查列为通过。完整 QML 官邸采样链见 tests/sim-ui 和 tests/sim-runtime。
