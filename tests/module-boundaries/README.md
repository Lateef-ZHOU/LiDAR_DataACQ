# 后端模块独立验证

在仓库根配置：

```sh
cmake -S tests/module-boundaries -B build-core-check -DCMAKE_PREFIX_PATH=<Qt目录>
cmake --build build-core-check --config Release --parallel 4
ctest --test-dir build-core-check -C Release --output-on-failure
```

只启用 HandleCore 基类，显式查找 Qt Core；如依赖链加载 Qt GUI/QML，配置即失败。每个后端公共头单独编译，不借用应用或界面头文件补齐声明。探针检查时间为原生标准库值、风廓线高度网格与设备锁身份约束。没有硬件连接、页面或图表。

2026-10-26：公共头从 FetchContent 实际拉取的源码目录逐个编译，不再引用仓内 modules 源码；拒绝 UI 与应用 Acquisition 保存层的直接包含。版本入口为 cmake/ModuleDependencies.cmake。
