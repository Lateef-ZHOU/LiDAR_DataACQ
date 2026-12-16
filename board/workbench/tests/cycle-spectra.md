# 环形四束的 CDSP 留存和回放

脚本运行于本机，使用 Node.js 24 和已装配四路 CDL5 页面的安装目录。脚本只订阅谱流，可从任意帧序开始留存同一会话的连续四束。新版环形每束都带 sync。回放仍支持旧版仅第四帧带 sync 的 0–3 帧目录。谱帧保存在本机临时目录的四个 .cdsp 文件里，manifest.json 记录姿态、时刻和 SHA256。

    node board/workbench/tests/cycle-spectra.mjs capture INSTALLED_PREFIX

capture 的可选最后一个参数可以指定 /spectra 地址。默认使用 ws://192.168.1.11:8769/spectra。

    node board/workbench/tests/cycle-spectra.mjs replay INSTALLED_PREFIX RETAINED_DIRECTORY

打开命令打印的本机回放地址。页面订阅时，脚本按原帧间隔发送留存的四条消息。按 Ctrl+C 关闭回放服务。

合成四帧的回归验证也在本机运行，Web 页面和 WASM 由安装目录提供。使用本地 Playwright 和 Edge 时，可传入相应入口和浏览器路径。

    node board/workbench/tests/cycle-replay-check.mjs INSTALLED_PREFIX PLAYWRIGHT_ENTRY EDGE_EXE
