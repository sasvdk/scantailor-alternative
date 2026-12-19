# Reads which DLLs a Windows program or library loads, from its import tables (normal and delay-loaded). Plain
# PowerShell, so the package check needs no Visual Studio tools (dumpbin) on the machine.

function Get-PeFileOffset([byte[]]$bytes, [int]$sectionTable, [int]$sectionCount, [long]$rva) {
  for ($index = 0; $index -lt $sectionCount; $index++) {
    $header = $sectionTable + 40 * $index
    $virtualSize = [BitConverter]::ToUInt32($bytes, $header + 8)
    $virtualAddress = [BitConverter]::ToUInt32($bytes, $header + 12)
    $rawSize = [BitConverter]::ToUInt32($bytes, $header + 16)
    $rawPointer = [BitConverter]::ToUInt32($bytes, $header + 20)
    $size = [Math]::Max($virtualSize, $rawSize)
    if ($rva -ge $virtualAddress -and $rva -lt $virtualAddress + $size) {
      return [long]($rva - $virtualAddress + $rawPointer)
    }
  }
  throw "address $rva is in no section"
}

function Read-PeString([byte[]]$bytes, [long]$offset) {
  $end = $offset
  while ($bytes[$end] -ne 0) {
    $end++
  }
  return [Text.Encoding]::ASCII.GetString($bytes, $offset, $end - $offset)
}

# The DLL names of one import table: entries of <entrySize> bytes, the name's address at <nameField>.
function Read-PeImportTable([byte[]]$bytes, [hashtable]$layout, [long]$tableRva, [int]$entrySize, [int]$nameField) {
  $names = @()
  if ($tableRva -eq 0) {
    return $names
  }
  $entry = Get-PeFileOffset $bytes $layout.SectionTable $layout.SectionCount $tableRva
  while ($true) {
    $nameRva = [BitConverter]::ToUInt32($bytes, $entry + $nameField)
    if ($nameRva -eq 0) {
      break
    }
    $names += Read-PeString $bytes (Get-PeFileOffset $bytes $layout.SectionTable $layout.SectionCount $nameRva)
    $entry += $entrySize
  }
  return $names
}

function Get-PeImports([string]$path) {
  $bytes = [IO.File]::ReadAllBytes($path)
  $peHeader = [BitConverter]::ToInt32($bytes, 0x3C)
  if ([BitConverter]::ToUInt32($bytes, $peHeader) -ne 0x4550) {
    throw "$path is not a Windows program or library"
  }
  $coffHeader = $peHeader + 4
  $optionalHeader = $coffHeader + 20
  $optionalSize = [BitConverter]::ToUInt16($bytes, $coffHeader + 16)
  $layout = @{
    SectionCount = [BitConverter]::ToUInt16($bytes, $coffHeader + 2)
    SectionTable = $optionalHeader + $optionalSize
  }
  # 64-bit files (magic 0x20B) have their data directories 16 bytes further on than 32-bit ones.
  $isPe32Plus = [BitConverter]::ToUInt16($bytes, $optionalHeader) -eq 0x20B
  $directories = $optionalHeader + $(if ($isPe32Plus) { 112 } else { 96 })
  $importRva = [BitConverter]::ToUInt32($bytes, $directories + 8 * 1)
  $delayRva = [BitConverter]::ToUInt32($bytes, $directories + 8 * 13)
  $names = @(Read-PeImportTable $bytes $layout $importRva 20 12)
  $names += @(Read-PeImportTable $bytes $layout $delayRva 32 4)
  return @($names | Sort-Object -Unique)
}
