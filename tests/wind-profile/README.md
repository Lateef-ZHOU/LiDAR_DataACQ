# 统一垂直风廓线存储验证

`VerticalWindProfileUnit` 按值保存 RxTime、起始高度、层间距和 `vector<LinAlg::Vec3>`（ENU），发布和环形历史使用 `shared_ptr<const VerticalWindProfileUnit>`。删除 WindLayer，每层不再带高度或风速/风向。高度直接由 start + i × step 生成，单层也保留正间距；空/非法网格不可采样，不再用层数作分母。阻塞采样不在本次范围内。

在仓库根执行，CMake 路径见[维护操作](../../docs/maintenance/validation.md)：

```powershell
& $lidarCmake -S tests/wind-profile -B build/wind-profile -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/wind-profile --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/wind-profile -C Release --output-on-failure
```

Release `/W4 /WX`；不连接硬件。覆盖：

- 四束已知 ENU 风反演，逐层检查高度、ENU 和完整 RxTime；未知朝向拒绝，缺测使用无效向量。
- 均匀网格节点/半格定位、覆盖外取端值、跨 0° 来向的 ENU 插值；单层静风、空帧、负/零/非有限步长和缺测邻点；径向点乘直接读取共享帧。
- 环满覆盖顺序、对象和数组指针不变、已交出帧跨环覆盖/析构仍有效、最后一份释放后回收。
- 实际异步风廓线文件保存，保持 High/HSpeed/HDir/VSpeed/Date 五个字段。

各型号实际 Collector → worker → 排队信号的整帧产物、真实 QML 中的类型/指针身份/原生时钟刻度、垂直风速保留、虚拟真值首列复用、绘图环覆盖、四向风羽图元、垂直风不影响水平风羽、静风/缺测区分与风羽像素另由 [sim-surface](../../prototypes/sim-surface/README.md) 验证；Collector 原始到料时刻由 [collector-data](../collector-data/README.md) 覆盖。采样线程调度、硬件精度和长期运行不由本测试证明。
