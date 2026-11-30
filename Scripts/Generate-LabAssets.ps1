[CmdletBinding()]
param(
    [string]$EngineRoot,
    [switch]$SkipBuild,
    [switch]$BuildOnly,
    [switch]$UseRendering,
    [switch]$RepairTimelines,
    [ValidateRange(0,128)][int]$MaxParallelActions = 0
)
$ErrorActionPreference = 'Stop'
if ($SkipBuild -and $BuildOnly) { throw 'SkipBuild and BuildOnly cannot be combined.' }
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$Project = Join-Path $ProjectRoot 'ProjectB.uproject'
$Association = (Get-Content -LiteralPath $Project -Raw | ConvertFrom-Json).EngineAssociation
$RequiredVersion = '5.8'

function Test-EngineRoot([string]$Root) {
    if ([string]::IsNullOrWhiteSpace($Root)) { return $false }
    return (Test-Path -LiteralPath (Join-Path $Root 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') -PathType Leaf)
}

if (!$EngineRoot) {
    $Candidates = @()
    if ($env:UE_ENGINE_ROOT) { $Candidates += $env:UE_ENGINE_ROOT }

    # Custom engine builds registered by UnrealVersionSelector.
    $Custom = Get-ItemProperty -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($Custom -and $Association) {
        $Match = $Custom.PSObject.Properties[$Association]
        if ($Match) { $Candidates += [string]$Match.Value }
    }

    # Launcher installations registered in either registry view.
    foreach ($Key in @(
        "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$RequiredVersion",
        "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\$RequiredVersion"
    )) {
        $Reg = Get-ItemProperty -LiteralPath $Key -ErrorAction SilentlyContinue
        if ($Reg.InstalledDirectory) { $Candidates += [string]$Reg.InstalledDirectory }
    }

    # Launcher manifest contains actual install paths, including non-system drives.
    $Manifest = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $Manifest) {
        try {
            $Installs = (Get-Content -LiteralPath $Manifest -Raw | ConvertFrom-Json).InstallationList
            foreach ($Entry in $Installs) {
                if ($Entry.AppName -eq "UE_$RequiredVersion") {
                    $Candidates += [string]$Entry.InstallLocation
                }
            }
        } catch { Write-Warning "Unable to read Launcher manifest: $_" }
    }
    foreach ($ProgramDir in @($env:ProgramFiles, $env:ProgramW6432)) {
        if ($ProgramDir) { $Candidates += (Join-Path $ProgramDir "Epic Games\UE_$RequiredVersion") }
    }

    $Found = @($Candidates | Where-Object { Test-EngineRoot $_ } |
        ForEach-Object { (Resolve-Path -LiteralPath $_).Path } | Select-Object -Unique)
    if ($Found.Count -eq 0) {
        throw "Cannot detect UE $RequiredVersion. Specify -EngineRoot with the directory containing Engine\Binaries\Win64."
    }
    if ($Found.Count -gt 1) {
        throw ("Multiple Unreal installations found. Select one with -EngineRoot: " + ($Found -join '; '))
    }
    $EngineRoot = $Found[0]
}
if (!(Test-EngineRoot $EngineRoot)) { throw "Invalid EngineRoot: $EngineRoot" }
$EngineRoot = (Resolve-Path -LiteralPath $EngineRoot).Path
$VersionFile = Join-Path $EngineRoot 'Engine\Build\Build.version'
if (!(Test-Path -LiteralPath $VersionFile)) { throw "Missing engine version metadata: $VersionFile" }
$Version = Get-Content -LiteralPath $VersionFile -Raw | ConvertFrom-Json
$ActualVersion = "$($Version.MajorVersion).$($Version.MinorVersion)"
if ($ActualVersion -ne $RequiredVersion) {
    throw "ProjectB expects UE $RequiredVersion, but selected engine is $ActualVersion. Use a matching installation."
}

$Build = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$Editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$InstalledBuild = Test-Path -LiteralPath (Join-Path $EngineRoot 'Engine\Build\InstalledBuild.txt')
Write-Host "Engine: $EngineRoot"
Write-Host "Version: $ActualVersion.$($Version.PatchVersion); installed build: $InstalledBuild"
Write-Host "Project: $Project"

if (!$SkipBuild) {
    if (!(Test-Path -LiteralPath $Build)) { throw "Unreal build script not found: $Build" }
    $BuildArgs = @('ProjectBEditor','Win64','Development',"-Project=$Project",'-WaitMutex')
    if ($MaxParallelActions -gt 0) { $BuildArgs += "-MaxParallelActions=$MaxParallelActions" }
    & $Build @BuildArgs
    if ($LASTEXITCODE -ne 0) { throw "ProjectBEditor build failed: $LASTEXITCODE. Check the MSVC/Windows SDK toolchain and compiler output." }
}
if ($BuildOnly) { Write-Host 'ProjectBEditor build completed.'; return }

$EditorArgs = @($Project,'-run=PBGenerateLabs','-unattended','-nop4','-nosplash','-stdout','-FullStdOutLogOutput')
if (!$UseRendering) { $EditorArgs += '-NullRHI' }
if ($RepairTimelines) { $EditorArgs += '-RepairTimelines' }
& $Editor @EditorArgs
if ($LASTEXITCODE -ne 0) { throw "Lab asset generation failed: $LASTEXITCODE; inspect Saved\Logs" }
if ($RepairTimelines) { Write-Host 'Timeline repair completed. Only the two timeline Blueprint packages may have changed.' }
else { Write-Host 'Generated assets: Content\ProjectB\Labs\Generated. Existing assets were not overwritten.' }
