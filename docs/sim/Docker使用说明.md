# Docker 数字样机

本镜像提供无窗口采集：JSON 决定设备和风场设置，命令行选择单轴、环形四轴或蛇形四轴，产物写入挂载目录。QML 官邸和角度/风场历史仍存在，不显示页面或提交绘制帧；三个协程和既有取消链不变，不增加保存排空。

## 运行环境与依赖层

当前镜像为 **linux/amd64**，应用 1.1.3-sim，Qt **6.11.2**。宿主需要可用的 Docker Engine，运行时不需要安装 Qt、编译器、显卡驱动或显示服务器，也不需要连接实物设备。ARM 原生镜像尚未提供。

镜像内部采用 Ubuntu 24.04 用户空间；这不是宿主发行版限制。同一镜像可部署到具备兼容内核与 Docker 的 x86_64 Linux 主机，本轮使用 Arch Linux 宿主验证。容器共享宿主内核，不能承诺任意旧内核或任意 CPU 架构直接可用。[Docker 容器说明](https://docs.docker.com/get-started/docker-concepts/the-basics/what-is-a-container/)

依赖按层提供：基镜像和 apt 管理 glibc、OpenMP、字体及系统库；独立 Qt 层固定官方 Qt 6.11.2 归档及 SHA256；应用层放可执行文件。编译器、开发头和构建工具仅用于构建阶段，不进入交付镜像。不拷贝宿主系统库，不使用宿主上的 Qt 版本。

## 构建或导入

在仓库根目录构建；普通账户无 Docker 权限时在命令前加 sudo。ArchHFNL 当前采用 sudo docker。

```sh
docker build --platform linux/amd64 --target final \
  --build-arg VCS_REF="$(git rev-parse HEAD)" \
  -t lidar-dataacq:1.1.3-sim .
```

需要 Buildx。默认 4 个编译任务，可通过 `--build-arg BUILD_JOBS=2` 减少编译内存。首次构建会下载系统包和 Qt，后续复用缓存。`docker/qt-6.11.2.lock` 给出官方归档 URL 与 SHA256；网络慢时可将这些 URL 对应的文件按原文件名放进 `docker/archives/`，构建仍逐项校验。该缓存不入 Git，也不进入最终镜像。

已取得离线包时无需重新编译：

```sh
docker load -i LiDAR_DataACQ-1.1.3-sim-linux-amd64.docker.tar.gz
docker run --rm lidar-dataacq:1.1.3-sim --version
```

只运行镜像而不附任务参数会显示帮助，不会自动开启无限采集。

## 配置和输出卷

下列命令在包含 `simulation.example.json` 的离线交付目录执行。ArchHFNL 上的镜像已导入，目录如下；其他主机进入自己的交付目录即可：

```sh
cd ~/LiDAR_DataACQ-docker/dist/docker-1.1.3-sim-linux-amd64
mkdir -p output
```

三种任务的挂载方式完全相同：当前目录的 `simulation.example.json` 只读挂载到 `/config.json`，`output/` 可写挂载到 `/data`。配置支持全部已有风场类型；可以在启动前编辑 JSON，修改后需重新启动任务容器才生效。从源码准备运行目录时，使用仓库的 `config/simulation.example.json`。

下面统一使用 `sudo docker`；已有 Docker 权限的账户可省略 sudo。`--user` 使用当前账户的 UID/GID，让输出归该账户所有；镜像默认 UID/GID 为 1000:1000。运行不需要网络，示例用 `--network none`。同一个 `output/` 用于顺序试跑，每次运行一种任务，停止后再启动下一种。

## 单轴采集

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

查看最近 20 条日志：

```sh
sudo docker logs --tail 20 lidar-fixed
```

测试完成后停止：

```sh
sudo docker stop lidar-fixed
```

## 环形四轴

高度角 60°，方位角按 0°、90°、180°、270° 循环，累积与停稳各 2 秒：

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

查看最近 20 条日志：

```sh
sudo docker logs --tail 20 lidar-cycle
```

测试完成后停止：

```sh
sudo docker stop lidar-cycle
```

## 蛇形四轴

高度角 60°，四个方位角为 0°、90°、180°、270°。先采第 0 束，再循环第 1→2→3→2→1→0 束；累积与停稳各 2 秒：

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

查看最近 20 条日志：

```sh
sudo docker logs --tail 20 lidar-snake
```

测试完成后停止：

```sh
sudo docker stop lidar-snake
```

## 输出与停止行为

命令行角度顺序为高度角、方位角；两种四轴任务在高度角后给出四个方位角。累积和停稳分别使用 `accumulate` 与 `settle`，单位秒。

容器工作目录固定为 `/data`，对应宿主的 output：

- `Rawspec/`：450×200 小端 double 功率谱，完整帧 720000 字节。
- `Radialwind/`：每束径向风和 CNR。
- `Windprofile/`：完整四束的风廓线；单轴任务不生成四束风廓线。

容器默认采用 UTC；若需沿用 Linux 宿主时区，可在启动参数加入 `--mount type=bind,src=/etc/localtime,dst=/etc/localtime,readonly`。

未传 `--config` 时沿用程序行为，在 `/data/simulation.json` 创建或读取默认配置。显式传入的配置文件必须存在；命令行采集只读取，不自动覆盖它。修改配置后需重新启动任务容器才生效。

以上启动命令带 `--rm`，停止后自动删除容器，可以再次使用同名命令启动。JSON 和输出文件位于宿主挂载目录，保留不删；需要查看日志时在停止前执行对应的 logs 命令。

程序直接作为 PID 1，不经过 shell 包装；镜像声明 `STOPSIGNAL SIGTERM`。停止信号由已有主线程接收机制取消协程，然后退出事件循环；正常结果为退出码 0。`docker stop` 超过等待时间才会强制杀死，因此验证同时检查退出码、取消日志和信号事件。[Docker stop 语义](https://docs.docker.com/reference/cli/docker/container/stop/)

不等待尚未结束的累积窗口，也不排空独立保存线程。关闭瞬间尚未处理或写完的最后一帧允许丢失或中断；已经写完的数据保留在宿主卷中，删除容器不删除这些文件。

## 复测入口

```sh
docker build --platform linux/amd64 --target validation -t lidar-dataacq:validation .
python3 tests/docker/probe.py --sudo \
  --image lidar-dataacq:1.1.3-sim --history-image lidar-dataacq:validation \
  --out /absolute/path/to/new-verification-directory
```

输出目录必须尚不存在。探针检查 PID 1、无显示/GPU、只读配置、输出归属、三任务实际谱/风产品、删除容器后的文件保留、长累积中 `docker stop` 取消，以及完整 QML 历史/配置专项。验证镜像含探针，交付镜像不含探针和开发工具。实际执行结果见 `docs/maintenance/validation.md`。
