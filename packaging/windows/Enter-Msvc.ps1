<#
Sets up the Microsoft C++ compiler of one exact toolset version for the steps that follow in a GitHub Actions job
(through GITHUB_ENV), or for this PowerShell session when run elsewhere. Stops when that version is not
installed, so a runner image with another compiler can never build a release unnoticed.

  packaging\windows\Enter-Msvc.ps1 -Toolset 14.44

Also sets STA_REDIST_DIR, the folder of the Microsoft runtime DLLs that Visual Studio ships for redistribution.
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)] [string]$Toolset
)
$ErrorActionPreference = 'Stop'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$studio = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $studio) {
  throw 'no Visual Studio with the C++ tools'
}
$devCmd = Join-Path $studio 'Common7\Tools\VsDevCmd.bat'
# VsDevCmd itself looks for vswhere on PATH.
$env:PATH = (Split-Path $vswhere) + ';' + $env:PATH
$command = '"' + $devCmd + '" -no_logo -arch=amd64 -host_arch=amd64 -vcvars_ver=' + $Toolset + ' >nul && set'
$lines = & $env:ComSpec /d /s /c $command
if ($LASTEXITCODE -ne 0) {
  throw "Visual Studio could not set up toolset $Toolset (is it installed?)"
}

$variables = [ordered]@{}
foreach ($line in $lines) {
  if ($line -match '^([^=]+)=(.*)$') {
    $variables[$Matches[1]] = $Matches[2]
  }
}
$version = $variables['VCToolsVersion']
if (-not $version -or -not $version.StartsWith("$Toolset.")) {
  throw "expected MSVC $Toolset, Visual Studio set up '$version'"
}
# The runtime of the newest compiler in this Visual Studio (Microsoft.VC143.CRT in Visual Studio 2022,
# Microsoft.VC145.CRT in 2026). A newer runtime runs programs from an older compiler, never the other way round.
$runtime = @(Get-ChildItem -LiteralPath (Join-Path $variables['VCToolsRedistDir'] 'x64') -Directory -Filter 'Microsoft.VC14*.CRT' |
    Sort-Object Name)
if ($runtime.Count -eq 0) {
  throw "no runtime DLLs in $($variables['VCToolsRedistDir'])"
}
$variables['STA_REDIST_DIR'] = $runtime[-1].FullName

foreach ($name in $variables.Keys) {
  $value = $variables[$name]
  if ([Environment]::GetEnvironmentVariable($name, 'Process') -eq $value) {
    continue
  }
  [Environment]::SetEnvironmentVariable($name, $value, 'Process')
  if ($env:GITHUB_ENV) {
    Add-Content -LiteralPath $env:GITHUB_ENV -Value "$name=$value" -Encoding utf8
  }
}
Write-Output "Visual Studio: $studio"
Write-Output "MSVC:          $version"
Write-Output "Windows SDK:   $($variables['WindowsSDKVersion'])"
Write-Output "Runtime DLLs:  $($variables['STA_REDIST_DIR'])"
