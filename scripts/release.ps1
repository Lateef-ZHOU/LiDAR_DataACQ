# release.ps1 —— 发版：核对 tag 与 exe 版本号一致、干净 PATH 启动验证、压 zip、推分支与 tag、按 CHANGELOG 那一节建 GitHub Release。
#
# 用法（仓库根；先整编 Release、跑过 make_dist，CHANGELOG.md 里有本版那一节，工作树干净，HEAD 已打 annotated tag）：
#   powershell -ExecutionPolicy Bypass -File scripts\release.ps1 [-NoPublish] [-Dir <版本产物目录>]
# 版本号从产物 exe 的版本资源读（来自 CMakeLists 的 project(VERSION) + 变体后缀），tag 必须恰好是 "v<版本>"，
# 否则不发。zip 用 .NET 压：中文文件名带 UTF-8 标志（bsdtar 不带，别的机器上会乱码）。-NoPublish 只做到压 zip 为止。
param([switch]$NoPublish, [string]$Dir = "")
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..").Path
if ($Dir -eq "") { $Dir = "$repo\dist\LiDAR_DataACQ" }
$dir = (Resolve-Path -LiteralPath $Dir).Path
$exe = "$dir\LiDAR_DataACQ.exe"
if (-not (Test-Path $exe)) { throw "先跑 make_dist：$exe 不存在" }
$ver = (Get-Item $exe).VersionInfo.ProductVersion.Trim()
$tag = "v$ver"
Push-Location $repo
try {
    $dirty = git status --porcelain
    if ($dirty) { throw "工作树不干净：`n$($dirty -join "`n")" }
    $at = (cmd /c "git describe --tags --exact-match 2>nul" | Out-String).Trim()
    if ($LASTEXITCODE -ne 0 -or $at -ne $tag) { throw "HEAD 没有打 $tag（现在是 '$at'）：先 git tag -a $tag -m <说明>" }
    $branch = (git rev-parse --abbrev-ref HEAD | Out-String).Trim()
    $sha = (git rev-parse --short HEAD | Out-String).Trim()

    # 1 Release 说明 = CHANGELOG.md 里 "## [<版本>]" 到下一个 "## [" 之前
    $lines = Get-Content "$repo\CHANGELOG.md" -Encoding UTF8
    $start = -1
    for ($i = 0; $i -lt $lines.Count; $i++) { if ($lines[$i] -like "## [[]$ver]*") { $start = $i; break } }
    if ($start -lt 0) { throw "CHANGELOG.md 里没有 ## [$ver] 那一节" }
    $end = $lines.Count
    for ($i = $start + 1; $i -lt $lines.Count; $i++) { if ($lines[$i] -like "## [[]*") { $end = $i; break } }
    $text = (($lines[($start + 1)..($end - 1)] -join "`n").Trim()) + "`n`n对应提交 $sha（分支 $branch）。`n"
    $notes = "$env:TEMP\relnotes-$ver.md"
    [IO.File]::WriteAllText($notes, $text, (New-Object Text.UTF8Encoding $false))

    # 2 干净 PATH 启动验证
    $chk = cmd /c "powershell -ExecutionPolicy Bypass -File ""$PSScriptRoot\check_dist.ps1"" -Dir ""$dir"" 2>&1" | Out-String
    if ($chk -notmatch 'DIST OK') { throw "check_dist 没过：`n$chk" }

    # 3 zip（保留版本产物顶层目录）
    $zip = "$repo\dist\LiDAR_DataACQ-$ver-win64.zip"
    if (Test-Path -LiteralPath $zip) { throw "同版本压缩包已存在，请核对后另行处理：$zip" }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($dir, $zip, [IO.Compression.CompressionLevel]::Optimal, $true)
    "版本 $ver（分支 $branch，$sha）；zip：$zip（$([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB）"
    if ($NoPublish) { "（-NoPublish：到此为止，没有推送与发布）"; return }

    # 4 推分支与 tag，建 Release（native 的 stderr 经 cmd 合并，PowerShell 5.1 才不会把它当错误）
    cmd /c "git push origin $branch 2>&1"; if ($LASTEXITCODE -ne 0) { throw "git push $branch 失败" }
    cmd /c "git push origin $tag 2>&1";    if ($LASTEXITCODE -ne 0) { throw "git push $tag 失败" }
    cmd /c "gh release create $tag ""$zip"" --target $branch --title ""LiDAR_DataACQ $ver"" --notes-file ""$notes"" 2>&1"
    if ($LASTEXITCODE -ne 0) { throw "gh release create 失败" }
    cmd /c "gh release view $tag --json tagName,targetCommitish,assets -q "".tagName, .targetCommitish, (.assets[] | \""\(.name) \(.size)\"")"" 2>&1"
} finally { Pop-Location }
