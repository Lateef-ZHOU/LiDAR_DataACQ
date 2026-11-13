# 统一垂直风廓线存储验证

`VerticalWindProfileUnit` 在 Algorithm 的 `WindProfile.h` 中定义，按值保存墙钟时间和 `LinearArray<std::optional<LinAlg::Vec3>>`（起始高度、层间距、ENU 层数组）；缺测用 nullopt，零向量为静风。历史改用 `WallClockHistory<帧份额, 时间提取器>`，复用 Boost 环形容器；发布和后台快照仍持有 `shared_ptr<const VerticalWindProfileUnit>`。高度、插值和反演行为不变。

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

各型号实际 Collector → worker → 排队信号的整帧产物、真实 QML 中的类型/指针身份/原生时钟刻度、垂直风速保留、虚拟真值首列复用、绘图环覆盖、四向风羽图元、垂直风不影响水平风羽、静风/缺测区分与风羽像素另由 [sim-surface](../../prototypes/sim-surface/README.md) 验证；Collector 原始到料时刻由 [collector-data](../collector-data/README.md) 覆盖。采样线程调度、硬件精度和长期运行不由本测试证明。

2026-11-13：适配 WallClockHistory 与 WindProfile.h 的新入口；使用本地 Algorithm/DeviceCore，在 build-wind-history 重新配置（旧 build/wind-profile 缓存仍指迁移前路径），MSVC Release /W4 /WX 构建及风廓线专项 1/1 通过。未更改主程序依赖固定版本，未推送。
