<#
.SYNOPSIS
    Installs what building the engine needs on Windows, with winget.
.DESCRIPTION
    Clang, CMake, Ninja, the Vulkan SDK, and Microsoft's Build Tools for the Windows SDK and the
    C runtime. What is there already is left alone, so it can be run again. Adds LLVM to the
    user's PATH, which its installer does not.
.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts/setup.ps1           # Windows blocks scripts by default
    powershell -ExecutionPolicy Bypass -File scripts/setup.ps1 -WhatIf   # says what it would do
#>
[CmdletBinding(SupportsShouldProcess)]
param()

# No $ErrorActionPreference = 'Stop': in Windows PowerShell 5.1 it can turn a
# native tool's stderr into a terminating error. Exit codes are checked instead.

$llvmBin  = "$env:ProgramFiles\LLVM\bin"
$clangMin = '17.0'
$cmakeMin = '3.25'

function Exit-WithError([string]$Message) {
    Write-Host "error: $Message"
    exit 1
}

# The first version number a tool prints; nothing when it is missing.
function Get-ToolVersion([string]$Tool) {
    if (-not (Get-Command $Tool -ErrorAction SilentlyContinue)) { return $null }
    if ((& $Tool --version | Out-String) -match '\d+(\.\d+)+') { return [version]$Matches[0] }
    return $null
}

function Test-Tool([string]$Tool, [version]$Minimum) {
    $version = Get-ToolVersion $Tool
    return ($null -ne $version) -and ($version -ge $Minimum)
}

# CMake finds the SDK through VULKAN_SDK, which its installer sets.
function Test-VulkanSdk {
    return [bool]($env:VULKAN_SDK -and (Test-Path "$env:VULKAN_SDK\Bin\glslc.exe"))
}

# Any edition of Visual Studio with the C++ tools, not only the Build Tools.
function Test-BuildTools {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { return $false }
    return [bool](& $vswhere -products * -latest -property installationPath `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64)
}

# Windows 11's Smart App Control, when it is on, blocks programs that are neither signed nor known to
# Microsoft: LLVM's linker, and whatever is built here. The value is absent on older systems.
function Test-SmartAppControl {
    $policy = Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -ErrorAction SilentlyContinue
    return $policy.VerifiedAndReputablePolicyState -eq 1
}

# What the installers have just written reaches new processes only: read it again for this one.
function Update-SessionEnvironment {
    $all = $env:Path, [Environment]::GetEnvironmentVariable('Path', 'Machine'),
           [Environment]::GetEnvironmentVariable('Path', 'User') -join ';'
    $env:Path = ($all -split ';' | Where-Object { $_ } | Select-Object -Unique) -join ';'
    if (-not $env:VULKAN_SDK) {
        $env:VULKAN_SDK = [Environment]::GetEnvironmentVariable('VULKAN_SDK', 'Machine')
    }
}

# Through the registry: [Environment]::GetEnvironmentVariable expands the variables in PATH
# (%USERPROFILE%), and writing its answer back would fix them to today's values.
function Add-UserPath([string]$Folder) {
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Environment', $true)
    $folders = @($key.GetValue('Path', '', 'DoNotExpandEnvironmentNames') -split ';' | Where-Object { $_ })
    if (@($folders | ForEach-Object { $_.TrimEnd('\') }) -notcontains $Folder) {
        $key.SetValue('Path', (($folders + $Folder) -join ';'), 'ExpandString')
        # A write to the registry alone tells nobody; this call, on a variable that does not
        # exist, makes Windows announce the change, so new terminals get it without a new login.
        [Environment]::SetEnvironmentVariable('REBORN_SETUP', $null, 'User')
    }
    $key.Close()
}

# Before anything is installed: the tools are gigabytes, and could not be used.
if (Test-SmartAppControl) {
    Exit-WithError ("Smart App Control is on: Windows would block the linker and the programs built here. " +
        "It allows no exceptions; it can be turned off in Windows Security > App & browser control")
}

# ---------------------------------------------------------------------------
# What is missing
# ---------------------------------------------------------------------------
$packages = @(
    @{ Name = 'Clang'; Id = 'LLVM.LLVM'; Options = @()
       Found = { (Test-Tool clang $clangMin) -or (Test-Tool "$llvmBin\clang.exe" $clangMin) } }
    @{ Name = 'CMake'; Id = 'Kitware.CMake'; Options = @()
       Found = { Test-Tool cmake $cmakeMin } }
    @{ Name = 'Ninja'; Id = 'Ninja-build.Ninja'; Options = @()
       Found = { [bool](Get-Command ninja -ErrorAction SilentlyContinue) } }
    @{ Name = 'Vulkan SDK'; Id = 'KhronosGroup.VulkanSDK'; Options = @()
       Found = { Test-VulkanSdk } }
    @{ Name = 'Microsoft Build Tools (Windows SDK, C runtime)'; Id = 'Microsoft.VisualStudio.2022.BuildTools'
       Options = @('--override', '--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended')
       Found = { Test-BuildTools } }
)
Update-SessionEnvironment
$missing = @($packages | Where-Object { -not (& $_.Found) })

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------
if ($missing -and -not (Get-Command winget -ErrorAction SilentlyContinue)) {
    Exit-WithError "winget not found: install 'App Installer' from the Microsoft Store, then run this again"
}
foreach ($package in $missing) {
    if ($PSCmdlet.ShouldProcess($package.Name, "winget install $($package.Id)")) {
        $options = $package.Options
        winget install --exact --id $package.Id @options
        # Not the end: the code may only ask for a restart. The check below has the last word.
        if ($LASTEXITCODE -ne 0) { Write-Host "winget ended with code $LASTEXITCODE for $($package.Name)" }
    }
}
Update-SessionEnvironment
if (-not (Test-Tool clang $clangMin) -and
    $PSCmdlet.ShouldProcess($llvmBin, "add to the user's PATH")) {
    Add-UserPath $llvmBin
    Update-SessionEnvironment
}
if ($WhatIfPreference) { exit 0 }

# ---------------------------------------------------------------------------
# Check: what the presets will find
# ---------------------------------------------------------------------------
foreach ($package in $packages) {
    if (-not (& $package.Found)) {
        Exit-WithError "$($package.Name) not found: see winget's messages, or run this again in a new terminal"
    }
}

if (-not (Test-Tool clang $clangMin)) {
    Exit-WithError "an older clang comes first on PATH: $((Get-Command clang).Source)"
}

# Clang takes the Windows SDK and the C runtime from the Build Tools on its own: a program that
# needs both says whether it found them.
$work = Join-Path ([IO.Path]::GetTempPath()) "reborn-setup-$PID"
New-Item -ItemType Directory $work | Out-Null
Set-Content "$work\check.c" "#include <stdio.h>`n#include <windows.h>`nint main(void) { return printf(`"%lu`", GetTickCount()) < 0; }"
clang "$work\check.c" -o "$work\check.exe"
$built = $LASTEXITCODE -eq 0
Remove-Item -Recurse -Force $work
if (-not $built) {
    Exit-WithError ("Clang cannot build a Windows program: its error is above. If a header or a library is " +
        "not found, the Windows SDK or the C runtime is missing")
}

Write-Host "Ready: Clang $(Get-ToolVersion clang), CMake $(Get-ToolVersion cmake), Ninja $(Get-ToolVersion ninja). In a new terminal:"
Write-Host '  cmake --preset debug; cmake --build --preset debug'
