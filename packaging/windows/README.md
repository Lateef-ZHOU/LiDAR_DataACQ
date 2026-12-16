# LiDAR_DataACQ 3.3.0 第三方源码与许可

> **仅用于核对历史发布。** 下方打包命令属于对应版本标签，不适用于当前主仓。

这些材料配套 Windows x64 3.3.0 UDP-only 运行包。主程序源码见注释标签 `v3.3.0`。默认装配四台网口设备和三个任务。

- `module-commits.json` 记录正式构建实际使用的 13 项自有依赖、GitHub 来源和完整提交。
- Qt 使用官方 6.11.2 msvc2022_64 动态库。附 qtbase、qtdeclarative、qtsvg、qtshadertools、qttranslations 和 qtquick3d 原始源码归档、构建配置及许可材料。
- 随附 RapidJSON v1.1.0 原始源码与许可、Boost 许可及 VC 运行库归属说明。`licenses/` 保留所用模块的原许可与归属材料。Npcap 由使用者独立安装。
- `SHA256SUMS.txt` 的路径以本源码附件目录为基准，列出各份源码归档、许可、构建配置和说明的 SHA-256。

## 备料与打包入口

将与实际构建相符的材料准备到 `build/release-sources-3.3.0/`，逐项对照 `SHA256SUMS.txt` 后打包源码附件。

运行包使用同一批材料的 `licenses` 子目录。可显式指定 Ninja 产物，QML 构建目录分开放置时通过 `-BuildDir` 指定。

```powershell
.\scripts\make_dist.ps1 -Exe .\build\udp-only-3.3.0\compile\LiDAR_DataACQ.exe `
    -LicenseDir .\build\release-sources-3.3.0\licenses -Out .\dist\udp-only-3.3.0\LiDAR_DataACQ
```
