param(
    [string]$BuildDirectory = (Join-Path $env:TEMP 'lidar_sim_surface_build'),
    [string]$ResultDirectory = ''
)
$ErrorActionPreference = 'Stop'
$probeCmake = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
New-Item -ItemType Directory -Force -Path $BuildDirectory | Out-Null
$probeConfigure = Start-Process -FilePath $probeCmake -ArgumentList @('-S', ('"' + $PSScriptRoot + '"'), '-B', ('"' + $BuildDirectory + '"'), '-G', '"Visual Studio 18 2026"', '-A', 'x64') -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $BuildDirectory 'configure.log') -RedirectStandardError (Join-Path $BuildDirectory 'configure.err.log')
$null = $probeConfigure.Handle
$probeConfigure.WaitForExit()
if ($probeConfigure.ExitCode -ne 0) { throw 'Probe configure failed; inspect configure logs.' }
$probeBuild = Start-Process -FilePath $probeCmake -ArgumentList @('--build', ('"' + $BuildDirectory + '"'), '--config', 'Release', '--parallel', '4') -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $BuildDirectory 'build.log') -RedirectStandardError (Join-Path $BuildDirectory 'build.err.log')
$null = $probeBuild.Handle
$probeBuild.WaitForExit()
if ($probeBuild.ExitCode -ne 0) { throw 'Probe build failed; inspect build logs.' }
if (-not $ResultDirectory) { $ResultDirectory = Join-Path $BuildDirectory 'results' }
New-Item -ItemType Directory -Force -Path $ResultDirectory | Out-Null
$probeSavedPath = $env:PATH
$probeSavedLogging = $env:QT_FORCE_STDERR_LOGGING
try {
    $env:PATH = 'C:\CPPLibrary\Qt\6.11.2\msvc2022_64\bin;C:\CPPLibrary\VTK\bin;C:\CPPLibrary\libserialport\bin;C:\Windows\System32\Npcap;' + $probeSavedPath
    $env:QT_FORCE_STDERR_LOGGING = '1'
    # The probe creates real rendering windows; hide only the launcher console.
    $probeRun = Start-Process -FilePath (Join-Path $BuildDirectory 'Release\sim_surface_probe.exe') -ArgumentList ('"' + $ResultDirectory + '"') -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $ResultDirectory 'stdout.log') -RedirectStandardError (Join-Path $ResultDirectory 'stderr.log')
    $null = $probeRun.Handle
    $probeRun.WaitForExit()
    if ($probeRun.ExitCode -ne 0) { throw 'Probe failed; inspect results.json and stderr.log.' }
    Write-Output "Results: $ResultDirectory"
} finally {
    $env:PATH = $probeSavedPath
    $env:QT_FORCE_STDERR_LOGGING = $probeSavedLogging
}
