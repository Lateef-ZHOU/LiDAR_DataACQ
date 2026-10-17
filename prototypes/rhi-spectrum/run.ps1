param(
    [switch]$Verify,
    [string]$Grid = '450x200',
    [string]$QtRoot = 'C:\CPPLibrary\Qt\6.11.2\msvc2022_64',
    [string]$BuildDirectory = (Join-Path $env:TEMP 'lidar_rhi_prototype_build'),
    [string]$ResultDirectory = ''
)
$ErrorActionPreference = 'Stop'
$rhiCmake = 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path -LiteralPath $rhiCmake)) { throw 'CMake not found; update the local Visual Studio path in run.ps1.' }
New-Item -ItemType Directory -Force -Path $BuildDirectory | Out-Null
$rhiConfigureLog = Join-Path $BuildDirectory 'configure.log'
# Read exit codes directly; native stderr is not a PowerShell exception.
$rhiConfigureError = Join-Path $BuildDirectory 'configure.err.log'
$rhiConfigureArgs = @('-S', ('"' + $PSScriptRoot + '"'), '-B', ('"' + $BuildDirectory + '"'), '-G', '"Visual Studio 18 2026"', '-A', 'x64', ('"-DCMAKE_PREFIX_PATH=' + $QtRoot + '"'))
$rhiConfigure = Start-Process -FilePath $rhiCmake -ArgumentList $rhiConfigureArgs -WindowStyle Hidden -PassThru -RedirectStandardOutput $rhiConfigureLog -RedirectStandardError $rhiConfigureError
$null = $rhiConfigure.Handle
$rhiConfigure.WaitForExit()
if ($rhiConfigure.ExitCode -ne 0) { Get-Content -LiteralPath $rhiConfigureLog, $rhiConfigureError; throw 'Configure failed.' }
$rhiBuildLog = Join-Path $BuildDirectory 'build.log'
$rhiBuildError = Join-Path $BuildDirectory 'build.err.log'
$rhiBuild = Start-Process -FilePath $rhiCmake -ArgumentList @('--build', ('"' + $BuildDirectory + '"'), '--config', 'Release', '--parallel', '4') -WindowStyle Hidden -PassThru -RedirectStandardOutput $rhiBuildLog -RedirectStandardError $rhiBuildError
$null = $rhiBuild.Handle
$rhiBuild.WaitForExit()
if ($rhiBuild.ExitCode -ne 0) { Get-Content -LiteralPath $rhiBuildLog, $rhiBuildError; throw 'Build failed.' }
$rhiSavedPath = $env:PATH
$rhiSavedPlatform = $env:QT_QPA_PLATFORM
$rhiSavedStderr = $env:QT_FORCE_STDERR_LOGGING
try {
    $env:PATH = (Join-Path $QtRoot 'bin') + ';' + $rhiSavedPath
    $env:QT_QPA_PLATFORM = 'windows'
    $env:QT_FORCE_STDERR_LOGGING = '1'
    $rhiExe = Join-Path $BuildDirectory 'Release\rhi_spectrum.exe'
    if ($Verify) {
        if (-not $ResultDirectory) { $ResultDirectory = Join-Path $BuildDirectory 'results' }
        New-Item -ItemType Directory -Force -Path $ResultDirectory | Out-Null
        $rhiTest = Start-Process -FilePath $rhiExe -ArgumentList @('--grid', $Grid, '--self-test', ('"' + $ResultDirectory + '"')) -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $ResultDirectory 'stdout.log') -RedirectStandardError (Join-Path $ResultDirectory 'stderr.log')
        $null = $rhiTest.Handle
        $rhiTest.WaitForExit()
        if ($rhiTest.ExitCode -ne 0) { throw 'Prototype verification failed; inspect results.json and stderr.log.' }
        Write-Output "Results: $ResultDirectory"
    } else {
        # This is the requested interactive prototype, so show its window.
        Start-Process -FilePath $rhiExe -ArgumentList @('--grid', $Grid) -WorkingDirectory $BuildDirectory -WindowStyle Normal | Out-Null
    }
} finally {
    $env:PATH = $rhiSavedPath
    $env:QT_QPA_PLATFORM = $rhiSavedPlatform
    $env:QT_FORCE_STDERR_LOGGING = $rhiSavedStderr
}
