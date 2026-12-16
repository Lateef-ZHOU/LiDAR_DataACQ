# LiDAR_DataACQ

现行应用入口为 [板端 HTTP 总控](board/workbench/README.md)。板端原生业务使用 Linux ARM64 工具链与 Qt Core；网页由 `board/workbench/serve.mjs` 提供。构建、启动和 HTTP/WebSocket 替身测试见总控说明。温控和转台的独立板端入口仍保留。

## 无界面源码检查

安装 CMake 3.28+、C++20 编译器和 Qt Core 开发包后，可在主仓检查共享原生头文件和 Qt Core 边界。此目标不是板端业务进程或 Windows 安装包：

```powershell
cmake -S . -B build/core -DCMAKE_PREFIX_PATH=C:/CPPLibrary/Qt/6.11.2/msvc2022_64
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

当前主仓不再构建 Windows/QML 桌面应用或生成相应安装包。已有正式发布和历史 Git 标签不变。
