# 入口装配与仓库布局

## 当前实际装配

| 入口 | 当前职责和装配 |
| --- | --- |
| Linux 采集板 HTTP 总控（`board/workbench`） | Node 提供总控和设备页，管理原生业务子进程及独立温控服务。原生子进程装配 CDL5、铭辰和单轴、环形四轴、蛇形四轴任务，并使用板端 DMA/控制接口。 |
| Linux 独立设备入口 | `board/gimbal` 装配铭辰转台；`board/temperature` 装配 TCM232 温控，可独立部署。 |
| Windows 托盘（`packaging/windows/tray`） | 只管理已配置的本机 HTTP 进程并打开浏览器，不链接官邸。主仓目前没有用于发布完整 Windows 业务后端的当前装配配方；独立 Windows 联调产物、旧 QML Release 清单都不是其替代。 |
| 主仓根 CMake | 只验证共享 C++ 头文件与 Qt Core 边界，不是任何设备装配入口。 |

## 本机分组布局

装配定好后按可独立构建、验证和发布的入口建立具体装配仓库。每个装配仓库只记录入口、模块清单及各依赖的固定提交、装配接线、打包和验证；不从主仓复制业务实现，不用临时联调分支当正式装配。先明确 Linux 采集板装配和 Windows 本机服务装配的边界，Windows 托盘与它管理的后端分开列；仿真如保留，先定义需要哪些模拟官邸，再定正式入口。

本机迁移已完成：9 个设备官邸仍为独立 Git 仓库；三个任务官邸已在 `GithubRepo/TaskResidences` 合为一个本地 Git 仓库，保留原提交历史和各自的模块子目录（合仓提交 `369f247`）。原任务仓库的远端、发布固定提交以及装配清单未切换。

| 目录 | 当前分类 |
| --- | --- |
| `DeviceResidences/` | `cdl5Device`、`McztDevice`、`TCM232Device`、`RayshiningDevice`、`SqafDevice`、`HfnlDevice`、`LidarQDevice`、`SimGimbalDevice`、`SimCardDevice` |
| `TaskResidences/` | `FixedTask`、`CycleTask`、`SnakeTask` |
| 布局外 | 应用装配仓库及公共 Core（如 HandleCore、DeviceCore、FamilyCore、ChartCore、UICore、Algorithm、BridgeCore）。不更改远端地址、仓库名或提交固定值。 |

## 本地构建路径

配置新的构建目录时，可按需指定两项（建议使用绝对路径）：

```text
-DLIDAR_DEVICE_RESIDENCES_ROOT=/path/to/GithubRepo/DeviceResidences
-DLIDAR_TASK_RESIDENCES_ROOT=/path/to/GithubRepo/TaskResidences
```

- Linux 板端：`board/workbench` 按组定位设备和任务；`board/gimbal` 与 `board/temperature` 只使用设备组。原有 `LIDAR_*_SOURCE` 非空路径优先；FamilyCore、ChartCore、RapidJSON 和内核 UAPI 继续分别指定。
- 调用 `cmake/ResidenceDependencies.cmake` 的装配/探针：非空 `FETCHCONTENT_SOURCE_DIR_LIDAR_*` 优先；未指定组根目录或找不到工作副本时，保持原 Git 地址及固定提交机制。组根是本地源码覆盖，不验证固定提交，不用于发布复验。
- 显式给出组根时，组内工作副本优先，随后尝试组目录旁的旧平铺目录。旧平铺布局也可继续仅使用原有逐项覆盖变量。
- 仓库根 CMake 只验证共享 Core，不会查找官邸；Windows 托盘入口也不装配官邸。独立官邸项目分别配置，共享 Core 路径和现有源码覆盖参数不变。
- 已生成的旧 CMake 缓存可能保留旧绝对路径和显式覆盖；迁移后请在新目录配置，不要直接搬用旧构建目录。历史发布清单不是当前装配配方。
