# 带 UI 的仿真版验证

本探针加载生产 Workbench 和全部真实 QML 页面，不另建简化装配。验证两台虚拟设备自动连接、五页布局、任务默认选取、任务的不同累积时间、三个任务的采集及风廓线、自动文件落盘、启动目录快照、删除测试/保存表单接口、隐藏曲面恢复和运行中页面析构。

使用本机 MSVC / Qt 配置本目录，构建 sim_ui_probe。运行时传入一个新的输出目录；程序保存检查结果 result.json、五页截图及 data 下的三类数据。测试直接触发生产按钮，测试期间会显示窗口。GUI 冒烟另用主程序，不能以本探针代替。

    cmake -S tests/sim-ui -B build-sim-ui -G "Visual Studio 18 2026" -A x64
    cmake --build build-sim-ui --config Release --parallel 4
    build-sim-ui/Release/sim_ui_probe.exe <新输出目录>

Qt、Npcap、libserialport 的 DLL 目录须在运行 PATH 中。本分支暂时保留实物型号源码与链接依赖，但生产页面只创建两台虚拟设备。

主线 prototypes/sim-surface 的全量页面数量和显式连接断言不适用于本分支；本轮使用这里的生产界面专项，不将未执行的主线探针记为通过。算法、Collector 和生命周期测试仍可独立运行。
