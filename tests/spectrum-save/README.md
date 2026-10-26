# 采集结果保存验证

在仓库根执行，CMake 路径见[维护操作](../../docs/maintenance/validation.md)：

```powershell
& $lidarCmake -S tests/spectrum-save -B build/spectrum-save -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/spectrum-save --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/spectrum-save -C Release --output-on-failure
```

Release 使用 `/W4 /WX`。通过公开 `AcqSaver::saveSpec`、`saveRadialWind`、`saveWindProfile` 进入真实异步保存路径，不开放生产测试口、不修改线程模型；探针首先包含 AcqSaver.h，同时检查头文件自包含。

功率谱：

- 真实临时文件：0、0.5、1、30、2^53、最大有限 double、最小正规正 double，和固定十六进制字节比较，验证小端、无头、8 字节元素；验证同名覆盖截断旧尾部、空谱保存为空文件。
- 负数、NaN、无穷在文件创建前拒绝，并报告包含路径的错误；不再要求整数性或限制 2^53 上界。
- 文件引擎屏障：90000 个元素写入时，底层收到的指针与来源 constData 相同，来源仍共享；在 IO 阻塞期间改写并释放来源，解除屏障后保存的仍是完整原快照。
- 故障注入：建目录失败、打开失败、部分写入、零写入、写入返回 -1、缓冲刷新失败均报告对应错误。刷新故障使用小写入，并在引擎实际收到数据之后触发，区分 Qt 写入前的预先刷新和显式 flush。

2026-10-26 新增径向风与风廓线验证：

- 真实临时文件与固定预期字节比对，覆盖双通道字段及顺序、6/4 位小数、缺测 NaN、高度、毫秒/秒级 Date、文件路径和平台文本换行；既有缺测格式不转换成其他 JSON 编码。
- 径向风在首个底层写入屏障中仍与来源共享通道数组；调用方修改并释放自身份额后，落盘内容保持原快照。风廓线在来源释放后仍持有原帧及同一层数组，写入结束释放最后份额。
- 两种文本产物各覆盖建目录、打开、短写、零写、写入返回 -1、文本流内部刷新失败及后续文件刷新失败，共 14 个故障场景，核对具体诊断和路径，等待文件引擎清理。Qt 6.11.2 的 QTextStream::flush 内部也会刷新 QFile，该步骤失败使文本流进入 WriteFailed；测试另在后续显式文件 flush 处注入失败，分别验证两条诊断路径。

只有本探针使用当前 Qt 6.11.2 的私有 `QAbstractFileEngineHandler`，用来接管测试临时目录下的虚拟子路径并模拟故障；主程序没有增加 Qt 私有依赖或替换 QFile。引擎销毁/屏障均被等待后才退出测试。测试不连接设备、不操作用户采集目录。

各型号真实 Collector/worker 输出（HOM、CDL、国耀两规格、SIM）及小数谱保存由 [sim-surface](../../prototypes/sim-surface/README.md) 在线探针逐字节验证。新文件不兼容旧 uint64，测试不再比较旧编码。

这里的失败注入不等于实测磁盘写满、断电或进程强制终止。生产仍是 detached 线程；写入结果/flush 检查不承诺断电持久化，也不解决退出前等待全部文件写完。真实文件写入可能经过 Qt/系统缓冲；指针检查只证明该大谱没有另建整帧转换/分离数组。
