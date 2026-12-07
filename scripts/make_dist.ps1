# make_dist.ps1 —— 把 Release 的 exe 与全部运行时 dll 收进一个目录，别的机器解压即用。
#
# 用法：scripts\make_dist.ps1 [-Out <目录>] [-BuildDir <构建目录>] [-Exe <程序路径>] [-LicenseDir <许可目录>]
# 产物默认在 dist\LiDAR_DataACQ\（dist 不进仓库）。
#
# 收什么、从哪儿收：
#   · Qt：windeployqt 收 dll、平台插件、QML 模块（从应用 include\ 扫 import，并解析独立公共 QML 模块）；本程序自己的 QML 已编进 exe，不用收。
#   · VC 运行库：msvcp140 / vcruntime140 那几个，从 BuildTools 的 Redist 目录拷（windeployqt --compiler-runtime 给的是安装包，不如直接带 dll）。
#   · 其余 dll：按 dumpbin 的依赖表从 exe 起递归，只从下列依赖与 VC OpenMP 目录取；系统 dll 不拷。
#     Npcap 运行库/驱动由目标电脑自行安装，不再随包分发；启动脚本加入已安装的系统 Npcap 路径。
# 验证：把 PATH 清到只剩系统目录，从产物目录启动（见 scripts\check_dist.ps1）。压 zip 与建 Release 在 scripts\release.ps1。
param(
    [string]$Out = "",
    [string]$BuildDir = "",
    [string]$Exe = "",
    [string]$LicenseDir = ""
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..").Path
if ($Out -eq "") { $Out = "$repo\dist\LiDAR_DataACQ" }
if ($Exe -eq "") {
    if ($BuildDir -eq "") { $BuildDir = "$repo\build" }
    $Exe = Join-Path $BuildDir 'Release/LiDAR_DataACQ.exe'
}
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "先整编 Release：$Exe 不存在" }
$exeFile = Get-Item -LiteralPath $Exe
if ($BuildDir -eq "") {
    $BuildDir = if ($exeFile.Directory.Name -eq 'Release') { $exeFile.Directory.Parent.FullName } else { $exeFile.DirectoryName }
}
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$ver = $exeFile.VersionInfo.ProductVersion.Trim() # 版本来自 exe 的版本资源。
$useDefaultLicenseDir = $LicenseDir -eq ""
if ($useDefaultLicenseDir) { $LicenseDir = "$repo\build\release-sources-$ver\licenses" }
if (-not (Test-Path -LiteralPath $LicenseDir -PathType Container)) { throw "缺少第三方许可目录：$LicenseDir" }
$LicenseDir = (Resolve-Path -LiteralPath $LicenseDir).Path
$qt = "C:\CPPLibrary\Qt\6.11.2\msvc2022_64"
# Qt 的直接依赖由 windeployqt 收；递归检查补齐第三方库的间接依赖。
$dirs = @("$qt\bin")
$dumpbin = (Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -First 1).FullName
$crt = (Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT" -Directory | Select-Object -First 1).FullName
if (-not $dumpbin) { throw "找不到 dumpbin.exe" }
$openmp = (Get-ChildItem "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Redist\MSVC\*\x64\Microsoft.VC14*.OpenMP" -Directory | Select-Object -First 1).FullName
if ($openmp) { $dirs += $openmp }

if ((Test-Path -LiteralPath $Out) -and (Get-ChildItem -LiteralPath $Out -Force | Select-Object -First 1)) { throw "输出目录非空，请使用新的版本目录：$Out" }
New-Item -ItemType Directory -Force $Out | Out-Null
Copy-Item -LiteralPath $exeFile.FullName -Destination "$Out\LiDAR_DataACQ.exe"

# 1 Qt
$log = "$Out\..\windeployqt.log"
# 经 cmd 跑：它往 stderr 写的提示（如 dxcompiler.dll 找不到）在 PowerShell 5.1 里会被当成错误记录
$qmlImportRoots = @("$BuildDir\modules\UICore", "$BuildDir\modules\ChartCore",
                    "$BuildDir\modules\FamilyCore\optional\qml")
foreach ($residence in @('McztDevice', 'cdl5Device', 'TCM232Device', 'RayshiningDevice',
                          'FixedTask', 'CycleTask', 'SnakeTask')) {
    $qmlImportRoots += "$BuildDir\residences\$residence"
}
$qmlImportArgs = ($qmlImportRoots | ForEach-Object { '--qmlimport "' + $_ + '"' }) -join ' '
$cmdline = """$qt\bin\windeployqt.exe"" --release --no-translations --no-compiler-runtime --no-opengl-sw --qmldir ""$repo\include"" $qmlImportArgs ""$Out\LiDAR_DataACQ.exe"" > ""$log"" 2>&1"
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
        if ($k -in @("wpcap.dll", "packet.dll")) { continue } # 由目标机安装 Npcap
        if ($seen.ContainsKey($k)) { continue }
        $seen[$k] = $true
        if (Test-Path "$Out\$d") { $queue.Enqueue("$Out\$d"); continue } # Qt 已在，递归它的依赖即可
        foreach ($dir in $dirs) {
            if (Test-Path "$dir\$d") { Copy-Item "$dir\$d" $Out; $copied += $d; $queue.Enqueue("$Out\$d"); break }
        }
    }
}

# 4 当前四设备的通信说明与数据格式。
New-Item -ItemType Directory -Force "$Out\docs" | Out-Null
Copy-Item "$repo\docs\windows-release.md" "$Out\README.md"
Copy-Item "$repo\docs\sim\数据格式说明.md" "$Out\docs"
Copy-Item "$repo\scripts\start_windows.cmd" "$Out\启动.cmd"
New-Item -ItemType Directory -Force "$Out\licenses" | Out-Null
Get-ChildItem -LiteralPath $LicenseDir -Force | Copy-Item -Destination "$Out\licenses" -Recurse
if ($useDefaultLicenseDir) {
    $rapidJsonLicense = Join-Path $BuildDir 'licenses/RapidJSON.txt'
    if (Test-Path -LiteralPath $rapidJsonLicense -PathType Leaf) {
        Copy-Item -LiteralPath $rapidJsonLicense -Destination "$Out\licenses\RapidJSON.txt"
    }
}

"LiDAR 数据采集系统 $ver；首次运行请阅读 README.md，再运行 启动.cmd。" | Set-Content -Encoding UTF8 "$Out\说明.txt"

$files = Get-ChildItem -Recurse -File $Out
$mb = [math]::Round(($files | Measure-Object Length -Sum).Sum / 1MB, 1)
"版本 $ver；产物：$Out"
"文件 $($files.Count) 个，共 $mb MB；按依赖表拷入的 dll $($copied.Count) 个：" + ($copied -join ', ')
