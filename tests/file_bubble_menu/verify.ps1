param([string]$BuildDir = (Join-Path $env:TEMP 'tianchat-saveas-tests-20261207'))
$ErrorActionPreference = 'Stop'
$qtDir = 'D:\Qt\6.8.3\msvc2022_64\bin'
$sourceProject = Join-Path $PSScriptRoot 'file_bubble_menu.pro'
New-Item -ItemType Directory -Path $BuildDir -Force | Out-Null
$buildScript = Join-Path $BuildDir 'build.cmd'
@"
@echo off
call "D:\APP\Viaual Studio\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
cd /d "$BuildDir"
"$qtDir\qmake.exe" "$sourceProject" -spec win32-msvc "CONFIG+=debug" "CONFIG-=release"
if errorlevel 1 exit /b 1
"D:\Qt\Tools\QtCreator\bin\jom\jom.exe" /J4
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $buildScript -Encoding ascii
& $buildScript *> (Join-Path $BuildDir 'build.log')
if ($LASTEXITCODE -ne 0) {
    Get-Content -LiteralPath (Join-Path $BuildDir 'build.log') -Tail 45
    throw 'Widget-test build failed.'
}
# Deploy the matching Qt runtime and explicitly include the headless test plugin.
& (Join-Path $qtDir 'windeployqt.exe') --debug --no-translations (Join-Path $BuildDir 'debug\file_bubble_menu_tests.exe') *> (Join-Path $BuildDir 'deploy.log')
if ($LASTEXITCODE -ne 0) { throw 'Qt test runtime deployment failed.' }
$platformDir = Join-Path $BuildDir 'debug\platforms'
Copy-Item -LiteralPath (Join-Path $qtDir '..\plugins\platforms\qoffscreend.dll') -Destination $platformDir -Force
$savedPath = $env:PATH
try {
    $env:PATH = "$qtDir;$savedPath"
    $resultPath = Join-Path $BuildDir 'results.txt'
    & (Join-Path $BuildDir 'debug\file_bubble_menu_tests.exe') -platform offscreen -o "${resultPath},txt"
    $testExit = $LASTEXITCODE
    Get-Content -LiteralPath (Join-Path $BuildDir 'results.txt')
} finally {
    $env:PATH = $savedPath
}
exit $testExit
