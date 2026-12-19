<#
Makes the Windows package of ScanTailor Alternative from a finished Release build: a folder and a zip that hold
exactly the files in dist-manifest.txt. Every file is copied from a known place (the build, the Qt install, the
vcpkg libraries, the Visual Studio runtime, this folder); nothing comes from an earlier package. Then the package
is checked: the file set, the DLLs every program and library needs, and a start with only its own DLLs.

  packaging\windows\package.ps1 -BuildDir <build folder> -QtDir <Qt>\6.8.3\msvc2022_64 `
    -LibraryDirs <vcpkg installed>\sta-x64-windows -RedistDir <VS>\VC\Redist\MSVC\<version>\x64\Microsoft.VC143.CRT `
    -PackageChecks <PACKAGE-CHECKS.json> -OutDir <folder>

The build folder is the one CMake built (scantailor.exe, scantailor-advanced_*.qm, and translations\qt_*.qm,
which windeployqt merges after the build). -LibraryDirs takes several folders, separated by ";", when the libraries
are installed in more than one vcpkg tree; the first one that has a file wins. -PackageChecks is the list of checks that ran on this
build ({"check": ..., "exit": ...}); every exit must be 0. Runs in Windows PowerShell 5.1 and PowerShell 7.

Writes only <OutDir>\<Name> and <OutDir>\<Name>.zip, which must not exist yet.
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)] [string]$BuildDir,
  [Parameter(Mandatory = $true)] [string]$QtDir,
  [Parameter(Mandatory = $true)] [string[]]$LibraryDirs,
  [Parameter(Mandatory = $true)] [string]$RedistDir,
  [Parameter(Mandatory = $true)] [string]$PackageChecks,
  [Parameter(Mandatory = $true)] [string]$OutDir,
  [string]$ReleaseNotes = '',
  [string]$Name = ''
)
$ErrorActionPreference = 'Stop'
# Windows PowerShell 5.1 has no $PSScriptRoot yet in parameter defaults.
if (-not $ReleaseNotes) {
  $ReleaseNotes = Join-Path $PSScriptRoot 'RELEASE-NOTES.md'
}
# "powershell -File" hands a list over as one text, so folders may also be separated by semicolons.
$LibraryDirs = @($LibraryDirs | ForEach-Object { $_ -split ';' } | Where-Object { $_ })
Set-StrictMode -Version 2.0
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$sourceDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Write-Step([string]$text) {
  Write-Output ''
  Write-Output "== $text"
}

# The version in version.h.in, the one place it is set.
function Get-SourceVersion {
  $text = [IO.File]::ReadAllText((Join-Path $sourceDir 'version.h.in'))
  $match = [regex]::Match($text, '#define\s+VERSION\s+"([^"]+)"')
  if (-not $match.Success) {
    throw 'no VERSION in version.h.in'
  }
  return $match.Groups[1].Value
}

function Read-Manifest {
  $lines = [IO.File]::ReadAllLines((Join-Path $PSScriptRoot 'dist-manifest.txt'))
  return @($lines | ForEach-Object { $_.Trim([char]0xFEFF).Trim() } | Where-Object { $_ })
}

# The first of the library folders that has <relative>, or nothing.
function Find-InLibraries([string]$relative) {
  $found = @($LibraryDirs | ForEach-Object { Join-Path $_ $relative } | Where-Object { Test-Path -LiteralPath $_ })
  if ($found.Count -gt 1) {
    $first = (Get-FileHash -LiteralPath $found[0]).Hash
    foreach ($other in $found[1..($found.Count - 1)]) {
      if ((Get-FileHash -LiteralPath $other).Hash -ne $first) {
        Write-Host "  note: $relative differs between library folders; taken from $($found[0])"
      }
    }
  }
  if ($found.Count -gt 0) {
    return $found[0]
  }
  return $null
}

# Where a file of the manifest comes from. Files the script writes itself have no source.
function Get-PackageSource([string]$relative) {
  $leaf = Split-Path $relative -Leaf
  switch -regex ($relative) {
    '^(RELEASE-NOTES\.md|PACKAGE-CHECKS\.json|SHA256\.json)$' { return $null }
    '^scantailor\.exe$' { return Join-Path $BuildDir $leaf }
    '^translations/scantailor-advanced_[^/]+\.qm$' { return Join-Path $BuildDir $leaf }
    '^translations/qt_[^/]+\.qm$' { return Join-Path $BuildDir "translations\$leaf" }
    '^Qt6[^/]+\.dll$' { return Join-Path $QtDir "bin\$leaf" }
    '^(platforms|styles|imageformats|iconengines)/' { return Join-Path $QtDir ('plugins\' + $relative.Replace('/', '\')) }
    '^(VCRUNTIME|MSVCP|CONCRT)140[^/]*\.dll$' { return Join-Path $RedistDir $leaf }
    '^licenses/STA-GPL-3\.txt$' { return Join-Path $sourceDir 'LICENSE' }
    '^licenses/qt-installer/' { return Join-Path $PSScriptRoot "licenses\qt-installer\$leaf" }
    '^licenses/(dependencies|restoration-dependencies)/' {
      return Find-InLibraries ('share\' + [IO.Path]::GetFileNameWithoutExtension($leaf) + '\copyright')
    }
    '^[^/]+\.dll$' { return Find-InLibraries "bin\$leaf" }
  }
  throw "dist-manifest.txt names $relative, and the script does not know where it comes from"
}

function Copy-ManifestFiles([string[]]$manifest, [string]$stage) {
  $missing = @()
  foreach ($relative in $manifest) {
    $source = Get-PackageSource $relative
    if ($null -eq $source -and $relative -match '\.(md|json)$') {
      continue
    }
    if ($null -eq $source -or -not (Test-Path -LiteralPath $source)) {
      $missing += "$relative ($source)"
      continue
    }
    $target = Join-Path $stage $relative.Replace('/', '\')
    New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
    if ($relative -eq 'licenses/STA-GPL-3.txt') {
      Write-WindowsText ([IO.File]::ReadAllText($source, $utf8)) $target
    } else {
      Copy-Item -LiteralPath $source -Destination $target
    }
  }
  if ($missing.Count) {
    throw ("not found:`n  " + ($missing -join "`n  "))
  }
}

# STA's own texts (release notes, license) with Windows line ends, as in every package so far, whatever line ends
# the checkout has. Qt's license files are shipped exactly as Qt ships them.
function Write-WindowsText([string]$text, [string]$target) {
  $lines = $text.TrimStart([char]0xFEFF).Replace("`r`n", "`n")
  [IO.File]::WriteAllText($target, $lines.Replace("`n", "`r`n"), $utf8)
}

function Copy-ReleaseNotes([string]$stage, [string]$version) {
  $text = [IO.File]::ReadAllText($ReleaseNotes, $utf8)
  if (-not $text.TrimStart([char]0xFEFF).StartsWith("# ScanTailor Alternative $version")) {
    throw "the release notes do not start with ""# ScanTailor Alternative $version"": $ReleaseNotes"
  }
  Write-WindowsText $text (Join-Path $stage 'RELEASE-NOTES.md')
}

# Only a build whose checks all passed is packaged.
function Copy-PackageChecks([string]$stage) {
  # Assigned first: in a pipeline, Windows PowerShell 5.1 hands a JSON list on as one object.
  $parsed = ConvertFrom-Json ([IO.File]::ReadAllText($PackageChecks))
  $checks = @($parsed | ForEach-Object { $_ })
  if ($checks.Count -eq 0) {
    throw "no checks in $PackageChecks"
  }
  $failed = @($checks | Where-Object { "$($_.exit)" -ne '0' } | ForEach-Object { "$($_.check): $($_.exit)" })
  if ($failed.Count) {
    throw ("checks that did not pass:`n  " + ($failed -join "`n  "))
  }
  Copy-Item -LiteralPath $PackageChecks -Destination (Join-Path $stage 'PACKAGE-CHECKS.json')
  Write-Output "  $($checks.Count) checks, all passed"
}

function Get-RelativeFiles([string]$root) {
  $files = @(Get-ChildItem -LiteralPath $root -Recurse -File |
      ForEach-Object { $_.FullName.Substring($root.Length + 1).Replace('\', '/') })
  [Array]::Sort($files, [StringComparer]::Ordinal)
  return $files
}

function Test-FileSet([string]$stage, [string[]]$manifest) {
  $present = Get-RelativeFiles $stage
  $extra = @($present | Where-Object { $manifest -notcontains $_ })
  $absent = @($manifest | Where-Object { $present -notcontains $_ })
  if ($extra.Count -or $absent.Count) {
    throw ("the package is not the manifest`n  extra: " + ($extra -join ', ') + "`n  missing: " + ($absent -join ', '))
  }
  Write-Output "  exactly the $($manifest.Count) files of the manifest"
}

. (Join-Path $PSScriptRoot 'PeImports.ps1')

# Every DLL that a program, library or plugin of the package loads is in the package or part of Windows, so
# the package never stops with Windows' "DLL not found" box.
function Test-DllImports([string]$stage) {
  $shipped = @{}
  Get-ChildItem -LiteralPath $stage -Filter '*.dll' | ForEach-Object { $shipped[$_.Name.ToLowerInvariant()] = $true }
  $system = Join-Path $env:SystemRoot 'System32'
  $problems = @()
  $binaries = @(Get-ChildItem -LiteralPath $stage -Recurse -File | Where-Object { $_.Extension -in '.exe', '.dll' })
  foreach ($binary in $binaries) {
    foreach ($import in (Get-PeImports $binary.FullName)) {
      $key = $import.ToLowerInvariant()
      $isApiSet = $key.StartsWith('api-ms-') -or $key.StartsWith('ext-ms-')
      if (-not ($shipped.ContainsKey($key) -or $isApiSet -or (Test-Path -LiteralPath (Join-Path $system $import)))) {
        $problems += $binary.FullName.Substring($stage.Length + 1) + " needs $import"
      }
    }
  }
  if ($problems.Count) {
    throw ("DLLs that are neither in the package nor part of Windows:`n  " + ($problems -join "`n  "))
  }
  Write-Output "  $($binaries.Count) programs and libraries find every DLL they load"
}

# The program starts with only its own DLLs: PATH holds Windows only. The off-screen platform is not shipped,
# so it comes from the Qt install; every other library comes from the package.
function Test-Start([string]$stage) {
  $names = 'PATH', 'QT_QPA_PLATFORM', 'QT_QPA_PLATFORM_PLUGIN_PATH'
  $saved = @{}
  foreach ($key in $names) {
    $saved[$key] = [Environment]::GetEnvironmentVariable($key, 'Process')
  }
  $running = $false
  try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $QtDir 'plugins\platforms'
    $process = Start-Process -FilePath (Join-Path $stage 'scantailor.exe') -PassThru
    Start-Sleep -Seconds 5
    $process.Refresh()
    $running = -not $process.HasExited
    if ($running) {
      Stop-Process -Id $process.Id
      $process.WaitForExit()
    }
  } finally {
    foreach ($key in $names) {
      [Environment]::SetEnvironmentVariable($key, $saved[$key], 'Process')
    }
  }
  if (-not $running) {
    throw "scantailor.exe stopped at once (exit code $($process.ExitCode))"
  }
  # The start writes settings and a log in the portable config folder; neither belongs in the package.
  $config = Join-Path $stage 'config'
  if (-not (Test-Path -LiteralPath (Join-Path $config 'scantailor-advanced\ScanTailor-Alternative.log'))) {
    throw 'the start test wrote no log file'
  }
  Remove-Item -LiteralPath $config -Recurse -Force
  Write-Output '  starts with only its own DLLs'
}

function Write-Sha256List([string]$stage) {
  $lines = @()
  foreach ($relative in (Get-RelativeFiles $stage)) {
    if ($relative -eq 'SHA256.json') {
      continue
    }
    $hash = (Get-FileHash -LiteralPath (Join-Path $stage $relative) -Algorithm SHA256).Hash.ToLowerInvariant()
    $lines += "  ""$relative"": ""$hash"""
  }
  [IO.File]::WriteAllText((Join-Path $stage 'SHA256.json'), "{`n" + ($lines -join ",`n") + "`n}`n", $utf8)
}

# Entry names with forward slashes, as the zip format wants; Windows PowerShell's Compress-Archive writes
# backslashes, which macOS and Linux unpack as file names.
function Write-Zip([string]$stage, [string]$zip) {
  $archive = [IO.Compression.ZipFile]::Open($zip, [IO.Compression.ZipArchiveMode]::Create)
  try {
    foreach ($relative in (Get-RelativeFiles $stage)) {
      $path = Join-Path $stage $relative
      [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $path, $relative,
        [IO.Compression.CompressionLevel]::Optimal)
    }
  } finally {
    $archive.Dispose()
  }
}

function Test-Zip([string]$stage, [string]$zip) {
  $archive = [IO.Compression.ZipFile]::OpenRead($zip)
  try {
    $entries = @($archive.Entries | ForEach-Object { $_.FullName })
  } finally {
    $archive.Dispose()
  }
  $expected = Get-RelativeFiles $stage
  if (Compare-Object $entries $expected -SyncWindow 0) {
    throw 'the zip does not hold the files of the package folder'
  }
  if (@($entries | Where-Object { $_ -match '\\|\.ini$|\.log$' }).Count) {
    throw 'the zip holds a backslash path, settings or a log file'
  }
  Write-Output "  $($entries.Count) entries, the same as the folder"
}

$version = Get-SourceVersion
if (-not $Name) {
  $Name = "ScanTailor-Alternative-$version-win64"
}
$stage = Join-Path ([IO.Path]::GetFullPath($OutDir)) $Name
$zip = "$stage.zip"
if ((Test-Path -LiteralPath $stage) -or (Test-Path -LiteralPath $zip)) {
  throw "$stage or its zip exists already"
}
$exeVersion = (Get-Item -LiteralPath (Join-Path $BuildDir 'scantailor.exe')).VersionInfo.FileVersion
if ($exeVersion -ne $version) {
  throw "scantailor.exe is version $exeVersion, version.h.in says $version"
}

Write-Step "Copying the files of version $version into $stage"
$manifest = Read-Manifest
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-ManifestFiles $manifest $stage
Copy-ReleaseNotes $stage $version
Copy-PackageChecks $stage
Write-Step 'Checking the package'
Test-DllImports $stage
Test-Start $stage
Write-Sha256List $stage
Test-FileSet $stage $manifest
Write-Step 'Packing the zip'
Write-Zip $stage $zip
Test-Zip $stage $zip
Write-Step 'Done'
Write-Output "package:  $zip"
Write-Output ('size:     {0:N1} MB' -f ((Get-Item -LiteralPath $zip).Length / 1MB))
Write-Output ('sha256:   ' + (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant())
