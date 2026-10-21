# 统一垂直风廓线存储验证

`VerticalWindProfileUnit` 是 `pair<RxTime, vector<WindLayer>>`，发布和历史环使用 `shared_ptr<const VerticalWindProfileUnit>`。层表按值属于帧，Layer 暂保留高度、水平风速、气象来向和垂直风速四个 double。真实与虚拟源使用相同格式；布局优化和阻塞采样不在本次范围内。

在仓库根执行，CMake 路径见[维护操作](../../docs/maintenance/validation.md)：

```powershell
& $lidarCmake -S tests/wind-profile -B build/wind-profile -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/wind-profile --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/wind-profile -C Release --output-on-failure
```

Release `/W4 /WX`；不连接硬件。覆盖：

- 四束已知 ENU 风反演，逐层检查高度、水平风速、来向、垂直风速及完整 RxTime；缺束拒绝和缺测层 NaN 保持。
- 虚拟层表排序、同高度取末值、跨 0° 来向的 ENU 插值，以及同一共享帧直接供采样读取。
- 环满覆盖顺序、对象和数组指针不变、已交出帧跨环覆盖/析构仍有效、最后一份释放后回收。
- 实际异步风廓线文件保存，保持 High/HSpeed/HDir/VSpeed/Date 五个字段。

各型号实际 Collector → worker → 排队信号的整帧产物、真实 QML 中的类型/指针身份/原生时钟刻度、垂直风速保留、虚拟真值首列复用、绘图环覆盖与风羽像素另由 [sim-surface](../../prototypes/sim-surface/README.md) 验证；Collector 原始到料时刻由 [collector-data](../collector-data/README.md) 覆盖。采样线程调度、硬件精度和长期运行不由本测试证明。
