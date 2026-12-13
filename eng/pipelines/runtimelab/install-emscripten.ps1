param(
    $InstallDir,
    [switch]$CI
)

$ErrorActionPreference="Stop"
. $PSScriptRoot/ci-variables.ps1

# Use the same Emscripten version as the rest of the repository (and the .NET SDK's workload).
$EmscriptenVersion = Get-RepoToolVersion "src/mono/browser/emscripten-version.txt"

New-Item -ItemType Directory -Force -Path $InstallDir
$InstallDir = (Resolve-Path $InstallDir).Path

Set-Location -Path $InstallDir

$EmsdkConfig = (Get-ToolsConfig).emsdk
if ($EmsdkConfig.emscriptenVersion -ne $EmscriptenVersion)
{
    Write-Error "tools.json pins emsdk for Emscripten $($EmsdkConfig.emscriptenVersion), but the repository uses $EmscriptenVersion. Update eng/pipelines/runtimelab/tools.json."
}

if (!(Test-Path emsdk))
{
    git init emsdk
    if ($LastExitCode -ne 0) { Write-Error "Initializing the emsdk repository failed" }
    git -C emsdk remote add origin https://github.com/emscripten-core/emsdk.git
    if ($LastExitCode -ne 0) { Write-Error "Adding the emsdk remote failed" }
}

Set-Location -Path emsdk

if ((git rev-parse HEAD 2>$null) -ne $EmsdkConfig.commit)
{
    git fetch --depth 1 origin $EmsdkConfig.commit
    if ($LastExitCode -ne 0) { Write-Error "Fetching emsdk $($EmsdkConfig.commit) failed" }
    git checkout FETCH_HEAD
    if ($LastExitCode -ne 0) { Write-Error "Checking out emsdk $($EmsdkConfig.commit) failed" }
}

./emsdk install $EmscriptenVersion
if ($LastExitCode -ne 0) { Write-Error "emsdk install $EmscriptenVersion failed" }
./emsdk activate $EmscriptenVersion
if ($LastExitCode -ne 0) { Write-Error "emsdk activate $EmscriptenVersion failed" }

if ($CI)
{
    Set-CIVariable "EMSDK" "$InstallDir/emsdk"

    if ($env:EMSDK_PYTHON)
    {
        # Workaround for https://github.com/dotnet/runtime/issues/116746
        Set-CIVariable "EMSDK_PYTHON" $env:EMSDK_PYTHON
    }
}

