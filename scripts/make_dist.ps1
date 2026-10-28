# make_dist.ps1 —— 把 Release 的 exe 与全部运行时 dll 收进一个目录，别的机器解压即用。
#
# 用法（仓库根，先整编 Release）：powershell -ExecutionPolicy Bypass -File scripts\make_dist.ps1 [-Out <目录>]
# 产物默认在 dist\LiDAR_DataACQ\（dist 不进仓库）。
#
# 收什么、从哪儿收：
#   · Qt：windeployqt 收 dll、平台插件、QML 模块（从应用 include\ 扫 import，并解析独立公共 QML 模块）；本程序自己的 QML 已编进 exe，不用收。
#   · VC 运行库：msvcp140 / vcruntime140 那几个，从 BuildTools 的 Redist 目录拷（windeployqt --compiler-runtime 给的是安装包，不如直接带 dll）。
#   · 其余 dll（libserialport、Npcap 的 wpcap / Packet 及其间接依赖）：按 dumpbin 的依赖表从 exe 起递归，只从下面三个目录取；系统 dll 不拷。
#     Npcap 的两个 dll 随目录给出去，对方机器只需装 Npcap 的驱动（用户定，2026-10-14）；没装驱动时真网卡设备连接失败进日志，其他设备照常。
# 验证：把 PATH 清到只剩系统目录，从产物目录启动（见 scripts\check_dist.ps1）。压 zip 与建 Release 在 scripts\release.ps1。
param([string]$Out = "")
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..").Path
if ($Out -eq "") { $Out = "$repo\dist\LiDAR_DataACQ" }
$exe = "$repo\build\Release\LiDAR_DataACQ.exe"
$qt = "C:\CPPLibrary\Qt\6.11.2\msvc2022_64"
# Qt 的直接依赖由 windeployqt 收；递归检查补齐第三方库的间接依赖。
$dirs = @("C:\CPPLibrary\libserialport\bin", "C:\Windows\System32\Npcap", "$qt\bin")
$dumpbin = (Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -First 1).FullName
$crt = (Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT" -Directory | Select-Object -First 1).FullName
if (-not (Test-Path $exe)) { throw "先整编 Release：$exe 不存在" }
if (-not $dumpbin) { throw "找不到 dumpbin.exe" }
$ver = (Get-Item $exe).VersionInfo.ProductVersion.Trim() # 版本号从 exe 的版本资源取（源头是 CMakeLists 的 project(VERSION) + 变体后缀）

if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force }
New-Item -ItemType Directory -Force $Out | Out-Null
Copy-Item $exe $Out

# 1 Qt
$log = "$Out\..\windeployqt.log"
# 经 cmd 跑：它往 stderr 写的提示（如 dxcompiler.dll 找不到）在 PowerShell 5.1 里会被当成错误记录
$qmlImportRoots = @("$repo\build\modules\UICore", "$repo\build\modules\ChartCore",
                    "$repo\build\modules\TaskCore\optional\qml")
foreach ($residence in @('SqafDevice', 'McztDevice', 'SimGimbalDevice', 'HfnlDevice',
                          'LidarQDevice', 'SimCardDevice', 'FixedTask', 'CycleTask', 'SnakeTask', 'RayshiningDevice')) {
    $qmlImportRoots += "$repo\build\residences\$residence"
}
$qmlImportArgs = ($qmlImportRoots | ForEach-Object { '--qmlimport "' + $_ + '"' }) -join ' '
$cmdline = """$qt\bin\windeployqt.exe"" --release --no-translations --qmldir ""$repo\include"" $qmlImportArgs ""$Out\LiDAR_DataACQ.exe"" > ""$log"" 2>&1"
cmd /c $cmdline
if ($LASTEXITCODE -ne 0) { throw "windeployqt 失败，见 $log" }

# 1b 离屏平台插件：windeployqt 只收 qwindows；带上 qoffscreen 是为了 check_dist 能无窗口起程序验证，对使用者无影响（100 KB）
Copy-Item "$qt\plugins\platforms\qoffscreen.dll" "$Out\platforms"

# 2 VC 运行库
if ($crt) { Get-ChildItem "$crt\*.dll" | Copy-Item -Destination $Out } else { Write-Warning "没找到 VC 运行库目录，目标机器需自带 VC++ 2015-2022 运行库" }

# 3 其余 dll：按依赖表递归
function Get-Dependents([string]$file) {
    (& $dumpbin /nologo /dependents $file) | Where-Object { $_ -match '^\s+\S+\.dll\s*$' } | ForEach-Object { $_.Trim() }
}
$queue = New-Object System.Collections.Queue
$queue.Enqueue("$Out\LiDAR_DataACQ.exe")
$seen = @{}
$copied = @()
while ($queue.Count -gt 0) {
    $f = $queue.Dequeue()
    foreach ($d in (Get-Dependents $f)) {
        $k = $d.ToLower()
        if ($seen.ContainsKey($k)) { continue }
        $seen[$k] = $true
        if (Test-Path "$Out\$d") { $queue.Enqueue("$Out\$d"); continue } # Qt 已在，递归它的依赖即可
        foreach ($dir in $dirs) {
            if (Test-Path "$dir\$d") { Copy-Item "$dir\$d" $Out; $copied += $d; $queue.Enqueue("$Out\$d"); break }
        }
    }
}

# 4 文档与评估脚本：操作说明、数据格式说明、框架文档与指标评估脚本随包给使用方（docs\sim 下有什么拷什么；《快速上手》只在精简分支上有）
New-Item -ItemType Directory -Force "$Out\docs" | Out-Null
Copy-Item "$repo\docs\sim\*.md" "$Out\docs"
Copy-Item "$repo\scripts\eval_windprofile.py" "$Out\docs"

# 5 说明
@"
LiDAR 数据采集系统 $ver（全量版：真设备 + 数字样机）

直接运行 LiDAR_DataACQ.exe，所有运行库已随目录给出。
真网卡采集卡 / 铭辰云台需要本机安装 Npcap（只用它的驱动，https://npcap.com，安装时勾选 WinPcap API 兼容模式与否均可）；
未安装时这些设备连接失败并记在设备日志里，虚拟设备与串口云台不受影响。
数字样机的操作步骤与指标怎么得到见 docs\操作说明.md，数据文件格式见 docs\数据格式说明.md。
"@ | Set-Content -Encoding UTF8 "$Out\说明.txt"

$files = Get-ChildItem -Recurse -File $Out
$mb = [math]::Round(($files | Measure-Object Length -Sum).Sum / 1MB, 1)
"版本 $ver；产物：$Out"
"文件 $($files.Count) 个，共 $mb MB；按依赖表拷入的 dll $($copied.Count) 个：" + ($copied -join ', ')
