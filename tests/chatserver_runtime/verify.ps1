param(
    [string]$VerificationRoot = (Join-Path $env:TEMP 'tianchat-unify-20261203'),
    [string]$Python = 'C:/Users/Tian/.cache/codex-runtimes/codex-primary-runtime/dependencies/python/python.exe'
)
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$msbuild = & $vswhere -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild/**/Bin/MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild was not found.' }
New-Item -ItemType Directory -Force -Path $VerificationRoot | Out-Null
$VerificationRoot = (Resolve-Path $VerificationRoot).Path
foreach ($node in @(@('ChatServer', 'node1'), @('ChatServer2', 'node2'))) {
    $buildFolder = Join-Path $VerificationRoot $node[1]
    New-Item -ItemType Directory -Force -Path "$buildFolder/out", "$buildFolder/obj" | Out-Null
    & $msbuild (Join-Path $projectRoot ($node[0] + '/ChatServer.sln')) /t:Rebuild /p:Configuration=Debug /p:Platform=x64 "/p:OutDir=$buildFolder\out\" "/p:IntDir=$buildFolder\obj\" /m:4 /v:quiet /nologo "/flp:logfile=$buildFolder/build.log;verbosity=normal"
    if ($LASTEXITCODE -ne 0) { throw ($node[0] + ' build failed.') }
}
foreach ($test in @(@('logic_system_queue', 'queue-tests'), @('config_output', 'config-tests'))) {
    $buildFolder = Join-Path $VerificationRoot $test[1]
    & cmake -S (Join-Path $projectRoot ('tests/' + $test[0])) -B $buildFolder -G 'Visual Studio 17 2022' -A x64 "-DPython3_EXECUTABLE=$Python"
    if ($LASTEXITCODE -ne 0) { throw 'Test configure failed.' }
    & cmake --build $buildFolder --config Debug
    if ($LASTEXITCODE -ne 0) { throw 'Test build failed.' }
}
& ctest --test-dir (Join-Path $VerificationRoot 'queue-tests') -C Debug --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Queue checks failed.' }
& $Python (Join-Path $projectRoot 'tests/config_output/check.py') (Join-Path $VerificationRoot 'config-tests')
if ($LASTEXITCODE -ne 0) { throw 'Config output checks failed.' }
$rpcProject = Join-Path $VerificationRoot 'rpc-probe.vcxproj'
& $Python (Join-Path $PSScriptRoot 'make_rpc_project.py') $rpcProject
if ($LASTEXITCODE -ne 0) { throw 'RPC probe project generation failed.' }
& $msbuild $rpcProject /t:Build /p:Configuration=Debug /p:Platform=x64 "/p:OutDir=$VerificationRoot\rpc-out\" "/p:IntDir=$VerificationRoot\rpc-obj\" /p:PostBuildEventUseInBuild=false /v:quiet /nologo "/flp:logfile=$VerificationRoot/rpc-build.log;verbosity=normal"
if ($LASTEXITCODE -ne 0) { throw 'RPC probe build failed.' }
& $Python (Join-Path $PSScriptRoot 'smoke.py') $VerificationRoot --project $projectRoot --rpc-probe (Join-Path $VerificationRoot 'rpc-out/rpc-probe.exe')
if ($LASTEXITCODE -ne 0) { throw 'Runtime verification failed.' }
