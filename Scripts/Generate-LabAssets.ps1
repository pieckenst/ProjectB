[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $ProjectRoot 'ProjectB.uproject'
$Build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$Editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path $Editor)) { throw "UnrealEditor-Cmd.exe not found: $Editor" }
if (!$SkipBuild) {
    & $Build ProjectBEditor Win64 Development "-Project=$Project" -WaitMutex
    if ($LASTEXITCODE -ne 0) { throw "ProjectBEditor build failed: $LASTEXITCODE" }
}
& $Editor $Project -run=PBGenerateLabs -unattended -nop4 -nosplash -NullRHI -stdout -FullStdOutLogOutput
if ($LASTEXITCODE -ne 0) { throw "Lab asset generation failed: $LASTEXITCODE; inspect Saved\Logs" }
Write-Host 'Generated assets: Content\ProjectB\Labs\Generated. Existing assets were not overwritten.'
