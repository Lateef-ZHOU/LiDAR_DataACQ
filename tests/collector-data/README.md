# 虚拟 Collector 验证

本仿真分支只保留 SimCardCollector；实卡协议测试与性能基准随型号退出。生产字节流仍经过请求号检查、quint16 到 double 转换和 constFrame 只读交付。

覆盖非法长度、未对齐输入、全量值与精确时刻、完成帧不可变、QVector 隐式共享与写时复制、重试拒绝旧请求号、累积时间钳制和上下文继承。

```sh
cmake -S tests/collector-data -B build/collector-data -DCMAKE_PREFIX_PATH=/path/to/Qt/6.11.2/gcc_64
cmake --build build/collector-data --config Release
ctest --test-dir build/collector-data -C Release --output-on-failure
```

Windows 指向 msvc2022_64 的 Qt。完成帧消费、看门狗与取消见 device-lifecycle；实际采样/落盘见 sim-runtime。
