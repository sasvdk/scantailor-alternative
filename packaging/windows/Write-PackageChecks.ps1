<#
Turns CTest's JUnit report (ctest --output-junit) into PACKAGE-CHECKS.json, the list of checks that ran on the
build that goes into the package: [{"check": <name>, "exit": 0 or "failed"}]. package.ps1 packages only a build
whose checks all have exit 0.

  packaging\windows\Write-PackageChecks.ps1 -Junit build\ctest-results.xml -Out build\PACKAGE-CHECKS.json
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)] [string]$Junit,
  [Parameter(Mandatory = $true)] [string]$Out
)
$ErrorActionPreference = 'Stop'

[xml]$report = [IO.File]::ReadAllText($Junit)
$entries = @()
foreach ($case in $report.SelectNodes('//testcase')) {
  $failed = $case.SelectSingleNode('failure|error|skipped') -or $case.GetAttribute('status') -eq 'fail'
  $result = if ($failed) { '"failed"' } else { '0' }
  $name = $case.GetAttribute('name').Replace('\', '\\').Replace('"', '\"')
  $entries += '{"check":"ctest ' + $name + '","exit":' + $result + '}'
}
if ($entries.Count -eq 0) {
  throw "no tests in $Junit"
}
[IO.File]::WriteAllText($Out, '[' + ($entries -join ',') + ']', (New-Object Text.UTF8Encoding($false)))
Write-Output "$($entries.Count) checks written to $Out"
