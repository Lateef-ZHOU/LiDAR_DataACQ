# Docker 交付验证

本页面向源码维护者。在 Docker 所在的 Linux 主机运行 probe.py，使用仓库的生产镜像和 validation 专项目标。接收交付包的用户按 [Docker 使用说明](../../docs/sim/Docker使用说明.md) 解压、导入和运行，不需要构建源码。

## 源码构建

在仓库根目录执行；账户没有 Docker 权限时，在 docker 命令前加 sudo：

```sh
docker build --platform linux/amd64 --target final \
  --build-arg VCS_REF="$(git rev-parse HEAD)" \
  -t lidar-dataacq:1.1.3-sim .
```

构建需要 Buildx。默认 4 个编译任务，可通过 `--build-arg BUILD_JOBS=2` 降低编译内存。Ubuntu 24.04 基层与包管理器提供系统库，Qt 6.11.2 官方归档按 `docker/qt-6.11.2.lock` 中的 SHA256 校验；Qt 与应用为独立运行层，开发工具不进入交付镜像，不使用宿主 Qt 或复制宿主 glibc。

首次构建下载依赖，后续复用缓存。网络较慢时，可将清单 URL 对应的 Qt 归档按原文件名放入 `docker/archives/`，构建仍逐项校验。缓存不入 Git，也不进入最终镜像。

## 容器验证

```sh
docker build --platform linux/amd64 --target validation -t lidar-dataacq:validation .
python3 tests/docker/probe.py --sudo \
  --image lidar-dataacq:1.1.3-sim --history-image lidar-dataacq:validation \
  --out /absolute/path/to/new-verification-directory
```

输出目录必须尚不存在。验证镜像包含探针，交付镜像不包含探针或开发工具。实际执行结果见 `docs/maintenance/validation.md`。

测试创建带随机前缀的容器，只清理自己创建的容器；结果与真实文件留在用户指定的新目录。运行账户须可调用 Docker，或提供 --sudo 使用已有免密 sudo。配置和数据卷属于运行探针的账户，容器通过相同 UID/GID 写文件。

验证范围：

- Qt 版本、运行库解析、程序版本与命令行帮助。
- 程序直接作为 PID 1；不挂载显示服务或 GPU，运行期关闭网络。
- 单轴至少两帧，环形至少四束和一份风廓线，蛇形至少七束和两份风廓线。
- 450×200 小端 double 谱尺寸/值域，径向风和风廓线 JSON，文件 UID 与删除容器后保留。
- 只读配置不被改写；非法配置启动失败；30 秒累积中取消不等满窗口。
- docker stop 的 signal=15 事件、没有 signal=9、取消日志、退出码 0 与退出耗时。
- 同一运行层上的 57 项 QML 历史/配置专项，包括隐藏时有数据而没有绘制帧。

不把停止时未完成保存当作失败，不加入保存排空或新的取消链。
