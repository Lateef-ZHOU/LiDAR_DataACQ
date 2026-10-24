# LiDAR 数字样机：Linux Docker 使用说明

本交付包用于无窗口仿真采集，支持单轴、环形四轴和蛇形四轴。设备与风场参数从 JSON 读取，任务通过命令行启动，采集结果保存到本机目录。

应用版本为 **1.1.3-sim**，镜像内已包含 Qt **6.11.2** 和运行依赖。使用交付包无需下载源码、编译程序或安装 Qt，也不需要显示器、GPU 或实物采集设备。

## 1. 检查运行环境

需要 **x86_64 Linux** 和已启动的 **Docker Engine**。本包的镜像架构为 `linux/amd64`，不提供 ARM 原生镜像。

在终端中执行：

```sh
uname -m
sudo docker version
```

第一条应显示 `x86_64`；第二条应能显示 Docker 的 Client 和 Server 信息。若尚未安装 Docker，请先按所用发行版的 [Docker Engine 安装说明](https://docs.docker.com/engine/install/) 完成安装并启动服务。若提示无法连接 Docker 服务，先解决服务状态问题再继续。

以下命令统一使用 `sudo docker`；账户已有 Docker 权限时可以省略 sudo。解压、修改文件和创建输出目录使用普通账户执行即可。

## 2. 解压交付包并校验

把交付包放到自己有读写权限的目录，在该目录打开终端，执行：

```sh
tar -xzf LiDAR_DataACQ-1.1.3-sim-linux-amd64-delivery.tar.gz
cd docker-1.1.3-sim-linux-amd64
sha256sum --check SHA256SUMS
```

校验结果应全部显示 `OK`。之后的命令都在这个解压目录执行；如果重新打开终端，请先回到该目录。

包内文件：

| 文件 | 用途 |
|---|---|
| `LiDAR_DataACQ-1.1.3-sim-linux-amd64.docker.tar.gz` | 待导入的 Docker 镜像，无需手动解压 |
| `simulation.example.json` | 可直接运行，也可修改的仿真配置 |
| `README.md` | 本说明 |
| `image-info.json` | 镜像版本与校验信息 |
| `SHA256SUMS` | 包内文件的校验值 |

请在修改 JSON 之前完成校验；修改后 JSON 的校验值发生变化属于正常情况。

## 3. 导入镜像

```sh
sudo docker load -i LiDAR_DataACQ-1.1.3-sim-linux-amd64.docker.tar.gz
sudo docker run --rm lidar-dataacq:1.1.3-sim --version
```

导入应显示 `Loaded image: lidar-dataacq:1.1.3-sim`，版本命令应输出 `1.1.3-sim`。导入和采集均可离线进行。同一台机器导入一次即可，切换任务不必重新导入。

## 4. 修改 JSON，准备输出目录

首次测试可以直接使用默认配置。需要调整时，先备份，再用文本编辑器打开文件；以下以 `vi` 为例，也可以使用其他编辑器：

```sh
cp simulation.example.json simulation.example.json.bak
vi simulation.example.json
```

使用 vi 时，按 `i` 进入编辑，修改后按 `Esc`，输入 `:wq` 并回车保存退出。例如，将 `field` 内的 `"speedMS": 10` 改为 `"speedMS": 12`，即可把基础风速改为 12 m/s。

常用配置：

| 配置位置 | 含义 |
|---|---|
| `gimbal.mounting` | 安装朝向，角度单位为度 |
| `gimbal.panSpeedDegS`、`tiltSpeedDegS` | 水平、垂直转动限速，单位度/秒 |
| `field.kind` | `uniform` 为匀强风场，`linearShear` 为线性剪切风场 |
| `field.speedMS`、`directionDeg`、`verticalMS` | 风速、风向角、垂直速度 |
| `field.temporal` | `steady` 定常、`swing` 周期摆动、`ramp` 线性过渡、`gust` 随机起伏 |
| `detector` | CNR、消光、噪声、谱峰宽、随机种子和温度折减等探测器参数 |
| `environment.temperatureC` | 环境温度，单位摄氏度 |

保留完整文件及原有字段，只修改所需值。JSON 不支持注释；字段名和文本值使用英文双引号，数值不要加引号，最后一个字段后不要加逗号。未选用的风场模式参数也应保留。

创建输出目录：

```sh
mkdir -p output
```

三种任务的挂载方式相同：当前目录的 `simulation.example.json` 只读挂载到容器内 `/config.json`，`output/` 可写挂载到 `/data`。程序启动时读取配置；运行中修改 JSON 不会改变当前任务，需要停止后重新启动。

## 5. 启动一种采集任务

以下示例共用同一个 `output/`，请每次运行一种，停止后再切换。`-d` 表示后台运行，启动成功会打印容器编号。`--user` 使用当前账户的 UID/GID，输出文件归当前账户所有；`--network none` 表示采集期间无需网络。

角度参数始终是**高度角在前，方位角在后**。累积时间由 `--accumulate` 指定，停稳等待由 `--settle` 指定，单位均为秒。

### 单轴采集

高度角 60°、方位角 0°，累积 2 秒、停稳 2 秒：

```sh
sudo docker run -d --rm --name lidar-fixed \
  --user "$(id -u):$(id -g)" \
  --network none \
  --mount "type=bind,src=$(pwd)/simulation.example.json,dst=/config.json,readonly" \
  --mount "type=bind,src=$(pwd)/output,dst=/data" \
  lidar-dataacq:1.1.3-sim \
  --config /config.json \
  --fixedAxis 60 0 --accumulate 2 --settle 2
```

### 环形四轴

高度角 60°，按方位角 0°、90°、180°、270° 循环，累积与停稳各 2 秒：

```sh
sudo docker run -d --rm --name lidar-cycle \
  --user "$(id -u):$(id -g)" \
  --network none \
  --mount "type=bind,src=$(pwd)/simulation.example.json,dst=/config.json,readonly" \
  --mount "type=bind,src=$(pwd)/output,dst=/data" \
  lidar-dataacq:1.1.3-sim \
  --config /config.json \
  --cycleAxis 60 0 90 180 270 --accumulate 2 --settle 2
```

### 蛇形四轴

高度角 60°，四束方位角为 0°、90°、180°、270°。先采第 0 束，再循环第 1→2→3→2→1→0 束；累积与停稳各 2 秒：

```sh
sudo docker run -d --rm --name lidar-snake \
  --user "$(id -u):$(id -g)" \
  --network none \
  --mount "type=bind,src=$(pwd)/simulation.example.json,dst=/config.json,readonly" \
  --mount "type=bind,src=$(pwd)/output,dst=/data" \
  lidar-dataacq:1.1.3-sim \
  --config /config.json \
  --snakeAxis 60 0 90 180 270 --accumulate 2 --settle 2
```

## 6. 查看日志和输出

根据当前启动的任务，执行对应一条日志命令：

| 任务 | 查看最近 20 条日志 |
|---|---|
| 单轴 | `sudo docker logs --tail 20 lidar-fixed` |
| 环形四轴 | `sudo docker logs --tail 20 lidar-cycle` |
| 蛇形四轴 | `sudo docker logs --tail 20 lidar-snake` |

需要持续查看时，在 `logs` 后增加 `-f`，例如 `sudo docker logs -f --tail 20 lidar-fixed`。此时按 Ctrl+C 只结束日志查看，后台采集仍继续。

任务需要先完成转动、停稳和累积，输出不会在启动瞬间出现。查看已生成的文件：

```sh
find output -type f | head -20
```

| 输出目录 | 内容 |
|---|---|
| `output/Rawspec/` | 450×200 小端 double 功率谱，完整帧为 720000 字节 |
| `output/Radialwind/` | 每束径向风和 CNR |
| `output/Windprofile/` | 四束风廓线，单轴任务不生成；四轴任务完成相应波束后生成 |

容器默认采用 UTC。需要使用宿主时区时，可在启动命令的镜像名称之前增加 `--mount type=bind,src=/etc/localtime,dst=/etc/localtime,readonly`。

## 7. 停止和再次运行

任务会持续采集，直到主动停止。根据当前任务执行对应命令：

| 任务 | 停止命令 |
|---|---|
| 单轴 | `sudo docker stop lidar-fixed` |
| 环形四轴 | `sudo docker stop lidar-cycle` |
| 蛇形四轴 | `sudo docker stop lidar-snake` |

停止会取消当前任务并退出程序。启动时使用了 `--rm`，退出后容器自动删除；JSON 和 `output/` 在宿主目录中保留。需要日志时请在停止前查看或导出，例如 `sudo docker logs lidar-fixed > fixed.log 2>&1`。

再次运行时，执行第 5 步的启动命令即可，不需要重新解压或导入镜像。修改 JSON 后也按此方式重启。已经写完的文件保留；停止瞬间尚未处理或写完的最后一帧可能不完整。

## 常见问题

- **提示挂载源不存在**：确认终端位于解压后的 `docker-1.1.3-sim-linux-amd64` 目录，JSON 文件存在，且已经执行 `mkdir -p output`。
- **输出目录无法写入**：确认当前账户有该目录的写权限；用当前账户创建目录，并保留启动命令中的 `--user` 参数。
- **提示容器名称已占用**：先停止同名的旧任务，再启动新任务；不要重复启动同一种任务。
- **启动后立即退出，找不到日志**：自动删除容器会一并移除其日志。临时从对应启动命令中删去 `--rm` 后重试，用该任务的 logs 命令查看原因；修正后先 `sudo docker rm lidar-fixed`（替换为实际任务名称）清理已退出的容器，再按正常命令启动。
