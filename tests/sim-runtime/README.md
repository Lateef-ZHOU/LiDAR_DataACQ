# 仿真 JSON / 命令行验证

复用 tests/sim-ui 的生产 QML 模块和类型注册，不复制应用页面。运行前按主程序开发环境提供 Qt、libserialport 和 Npcap DLL 的 PATH。

```powershell
cmake -S tests/sim-ui -B build/sim-ui -G "Visual Studio 18 2026" -A x64
cmake --build build/sim-ui --config Release
$env:QT_QPA_PLATFORM = "offscreen"
.\build\sim-ui\Release\sim_ui_probe.exe C:/临时目录/runtime --runtime
python tests/sim-runtime/cli.py --exe build/Release/LiDAR_DataACQ.exe --out C:/临时目录/cli
```

每轮使用新输出目录，避免旧谱文件影响产帧判据。runtime-results.json / cli-results.json 记录逐项结果。

- `probe.h`：默认配置生成、显式缺文件拒绝、未知字段/枚举、数值类型与温区校验；两种空间风场 × 四种时域类型逐项从生产官邸写回并重新加载，未启用类型的参数不丢失；三个任务各自无窗口自动启动、真实历史驱动出谱；CRT `raise(SIGTERM)` 经 ProcessSignals 回到主线程取消，验证协程停止、设备锁释放和退出通知。
- `cli.py`：直接启动产品 exe，非法输入和损坏 JSON 返回非零；8 秒图形模式离屏冒烟；命令行产出 720000 字节 double 谱；30 秒累积未完成时 Ctrl+C 能立即停止。每个被测进程使用独立隐藏控制台，辅助进程只向该控制台发送真实 CTRL_C_EVENT，不向测试者终端发送信号。
- `tests/sim-ui` 原 59 项仍覆盖带 UI 的三种任务、实际风产品、页面常驻、隐藏恢复及运行中销毁页面。
- `tests/device-lifecycle` 继续覆盖取消、锁、旧完成消息、已完成卡消费与独立协程序列。

Windows 没有 Unix 进程 SIGTERM；`raise(SIGTERM)` 验证跨信号边界及原取消链，不代表已经测试 Linux 的 kill/docker stop。Linux 构建、信号投递及容器退出在 Docker 阶段另测。普通退出不要求保存排空。
