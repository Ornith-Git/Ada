$ErrorActionPreference = 'Stop'
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $dir

$searchRoots = @('C:\Program Files\WinLibs', "$env:LOCALAPPDATA\Microsoft\WinGet\Packages")
$gpp = $null; $windres = $null
foreach ($root in $searchRoots) {
  if (-not $gpp) { $gpp = Get-ChildItem $root -Recurse -Filter 'g++.exe' -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName }
  if (-not $windres) { $windres = Get-ChildItem $root -Recurse -Filter 'windres.exe' -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName }
}
if (-not $gpp -or -not $windres) { throw 'WinLibs MinGW не найден' }
$bin = Split-Path -Parent $gpp
$env:PATH = "$bin;$env:PATH"

& $windres -i 'ada.rc' -o 'ada_res.o'
if ($LASTEXITCODE -ne 0) { throw 'windres failed' }

& $gpp -std=c++17 -O2 -Os -s -municode -mwindows -static -static-libgcc -static-libstdc++ `
  'ada.cpp' 'ada_res.o' -o 'Ada Beta 1.exe' `
  -lcomctl32 -lgdiplus -lshell32 -lshlwapi -lurlmon -luuid
if ($LASTEXITCODE -ne 0) { throw 'g++ failed' }

$makensis = @('C:\Program Files\NSIS\makensis.exe', 'C:\Program Files (x86)\NSIS\makensis.exe') |
  Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $makensis) { throw 'NSIS не найден' }
& $makensis 'Ada Beta 1.nsi'
if ($LASTEXITCODE -ne 0) { throw 'makensis failed' }

Get-Item 'Ada Beta 1.exe', 'Ada Setup Beta 1.exe' | Select-Object Name, @{N='MB';E={[math]::Round($_.Length/1MB, 3)}}, Length | Format-Table -AutoSize
