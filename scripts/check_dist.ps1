# check_dist.ps1 —— 从干净的 PATH 启动产物目录里的程序 8 秒：起得来、不退出、stderr 只允许既有 FreeType 提示。
# 用法：powershell -ExecutionPolicy Bypass -File scripts\check_dist.ps1 [-Dir <产物目录>]
param([string]$Dir = "")
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..").Path
if ($Dir -eq "") { $Dir = "$repo\dist\LiDAR_DataACQ" }
$exe = "$Dir\LiDAR_DataACQ.exe"
if (-not (Test-Path $exe)) { throw "没有产物：$exe" }
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem;$env:SystemRoot\System32\Npcap" # 仅系统与单独安装的 Npcap；其余库必须来自包内
$env:QT_PLUGIN_PATH = ""
$env:QML_IMPORT_PATH = ""
$env:QML2_IMPORT_PATH = ""
$env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
$env:QT_QPA_PLATFORM = "offscreen"
$env:QT_FORCE_STDERR_LOGGING = "1"
$err = "$Dir\..\check_err.txt"; $out = "$Dir\..\check_out.txt"
$p = Start-Process -FilePath $exe -WorkingDirectory $Dir -WindowStyle Hidden -RedirectStandardError $err -RedirectStandardOutput $out -PassThru
$null = $p.Handle
Start-Sleep -Seconds 8
$alive = -not $p.HasExited
if ($alive) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() }
$lines = @(Get-Content $err | Where-Object { $_ -notmatch '^FT_New_Face failed with index 0 : 2$' })
"alive_after_8s=$alive exit=$($p.ExitCode)"
"stderr_other_lines=$($lines.Count)"
$lines
if ($alive -and $lines.Count -eq 0) { "DIST OK"; exit 0 } else { "DIST FAIL"; exit 1 }
