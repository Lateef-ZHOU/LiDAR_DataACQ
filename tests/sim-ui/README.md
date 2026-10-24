# 带 UI 的仿真版验证

本探针加载生产 Workbench 和全部真实 QML 页面，不另建简化装配。验证两台虚拟设备自动连接、五页布局、任务默认选取、任务的不同累积时间、三个任务的采集及风廓线、自动文件落盘、启动目录快照、删除测试/保存表单接口、隐藏曲面恢复和运行中页面析构。

使用本机 MSVC / Qt 配置本目录，构建 sim_ui_probe。运行时传入一个新的输出目录；程序保存检查结果 result.json、五页截图及 data 下的三类数据。测试直接触发生产按钮，测试期间会显示窗口。GUI 冒烟另用主程序，不能以本探针代替。

    cmake -S tests/sim-ui -B build-sim-ui -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:/CPPLibrary/Qt/6.11.2/msvc2022_64
    cmake --build build-sim-ui --config Release --parallel 4
    build-sim-ui/Release/sim_ui_probe.exe <新输出目录>

运行时只需 Qt 与编译器运行库，实物型号及串口/抓包依赖已删除。

全设备在线原型已随实物型号移出本分支；这里是保留 UI 的仿真生产页面验证入口。算法、Collector 和生命周期测试仍可独立运行。

Linux 构建同样通过 CMAKE_PREFIX_PATH 指定 Qt；--runtime 使用 offscreen，UI 截图专项仅记录实际执行的平台。
