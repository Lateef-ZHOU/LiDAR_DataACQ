# Windows UDP 构建的源码与许可清单

本目录记录四设备、三任务的 Windows UDP 构建所用材料。对应本地验证产物见 `build/udp-only-20261207/compile/LiDAR_DataACQ.exe`。当前只整理清单，待打包时按清单备料。

- `module-commits.json` 记录实际参与正式构建的 13 项自有依赖及完整提交。其中 HandleCore、温控和镭晟来自本地覆盖，其余沿用 3.2.0 固定提交。主程序的 CMake 固定提交保持原值。
- `SHA256SUMS.txt` 以未来源码附件的根目录为基准。Qt 6.11.2 的 qtbase、qtdeclarative、qtsvg、qtshadertools、qttranslations、qtquick3d 原始归档及构建配置、RapidJSON v1.1.0 归档和许可、Boost 许可及运行库归属说明沿用已核验的发行材料。
- `licenses/` 下的清单条目是运行包需要的许可材料。所选库的上游许可与归属说明按原文保留，Npcap 由使用者独立安装。

## 备料与打包入口

按 `SHA256SUMS.txt` 中的相对路径准备新目录。源码归档、Qt 构建配置和许可文件可从已核验的 3.2.0 材料目录 `build/v320-release/sources` 取得。README、模块清单和 SHA256 清单使用本目录的文件。核对每条哈希，再用新目录作为源码附件的根。

运行包使用同一批材料中的 `licenses` 子目录。 显式传入许可目录时，以该目录为运行包许可材料的唯一来源。可以显式指定 Ninja 生成的 exe。若 exe 和 QML 构建目录分开放置，可另外传 `-BuildDir`。

```powershell
.\scripts\make_dist.ps1 -Exe .\build\udp-only-20261207\compile\LiDAR_DataACQ.exe `
    -LicenseDir .\build\windows-udp-sources\licenses -Out .\dist\LiDAR_DataACQ-udp
```
