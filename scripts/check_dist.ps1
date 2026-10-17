# check_dist.ps1 —— 从干净的 PATH 启动产物目录里的程序 8 秒：起得来、不退出、stderr 只有 Qt 字体目录那两行即通过。
# 用法：powershell -ExecutionPolicy Bypass -File scripts\check_dist.ps1 [-Dir <产物目录>]
param([string]$Dir = "")
$repo = (Resolve-Path "$PSScriptRoot\..").Path
if ($Dir -eq "") { $Dir = "$repo\dist\LiDAR_DataACQ" }
$exe = "$Dir\LiDAR_DataACQ.exe"
if (-not (Test-Path $exe)) { throw "没有产物：$exe" }
$env:PATH = "C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem" # 只剩系统目录：所有第三方 dll 必须来自产物目录
$env:QT_QPA_PLATFORM = "offscreen"
$env:QT_FORCE_STDERR_LOGGING = "1"
$err = "$Dir\..\check_err.txt"; $out = "$Dir\..\check_out.txt"
$p = Start-Process -FilePath $exe -WorkingDirectory $Dir -WindowStyle Hidden -RedirectStandardError $err -RedirectStandardOutput $out -PassThru
$null = $p.Handle
Start-Sleep -Seconds 8
$alive = -not $p.HasExited
if ($alive) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() }
$lines = @(Get-Content $err | Where-Object { $_ -notmatch 'QFontDatabase|no longer ships fonts' })
"alive_after_8s=$alive exit=$($p.ExitCode)"
"stderr_other_lines=$($lines.Count)"
$lines
if ($alive -and $lines.Count -eq 0) { "DIST OK"; exit 0 } else { "DIST FAIL"; exit 1 }
