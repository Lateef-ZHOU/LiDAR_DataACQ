# 统一垂直风廓线存储验证

`VerticalWindProfileUnit<Range>` 在 FamilyCore 的 `DAQFamily/DAQChannelSpec.h` 中定义，`Range` 为编译期距离映射（`UniformMapping` / `NonUniformMapping`）。风廓线保存墙钟时间、高度角和静态定长 ENU 数组，缺测用 nullopt，零向量为静风。整帧禁止复制和移动，先在最终对象内计算，再交出只读共享份额。DAQ、绘图和保存直接持有该具体帧的只读共享份额。仿真采样持有相同的具体风廓线帧，由 FamilyCore 的 WindProfile::windAt 采样。历史由 `WallClockHistory<帧份额, 时间提取器>` 持有，复用 Boost 环形容器。

在仓库根执行，CMake 路径见[维护操作](../../docs/maintenance/validation.md)：

```powershell
& $lidarCmake -S tests/wind-profile -B build/wind-profile -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/wind-profile --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/wind-profile -C Release --output-on-failure
```

Release `/W4 /WX`；不连接硬件。覆盖：

- 四束已知 ENU 风反演，逐层检查高度、ENU 和完整 RxTime；未知朝向拒绝，缺测使用 nullopt。
- 均匀网格节点/半格定位、覆盖外取端值、跨 0° 来向的 ENU 插值；单层静风、空帧、负/零/非有限步长和缺测邻点；径向点乘直接读取共享帧。
- 环满覆盖顺序、对象和数组指针不变、已交出帧跨环覆盖/析构仍有效、最后一份释放后回收。

当前跨库验证分布于 FamilyCore/tests/processing.cpp 与 saving.cpp、ChartCore/tests/wind.cpp、各官邸 tests/smoke.cpp 和主程序 tests/laser-assembly.cpp，覆盖实际四束反演、保存、Qt 排队、QML 原帧传递和风羽绘制。旧 sim-surface 保留为历史原型，不作为当前接口的验证依据。采样线程调度、硬件精度和长期运行不由本测试证明。

2026-11-13：适配 WallClockHistory 与 WindProfile.h 的新入口；使用本地 Algorithm/DeviceCore，在 build-wind-history 重新配置（旧 build/wind-profile 缓存仍指迁移前路径），MSVC Release /W4 /WX 构建及风廓线专项 1/1 通过。未更改主程序依赖固定版本，未推送。

2026-11-14：删除旧视图用例，静态反演帧直接检查值、时间和高度轴；插值/缺测邻点由 WindField::Frame 验证。build-wind-history Release 构建与 CTest 1/1 通过。
