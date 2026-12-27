# Build the WebGame battle core (wasm32-wasi) with Zig's bundled Clang + wasi-libc/libc++.
# Usage:
#   powershell -ExecutionPolicy Bypass -File Game\WebGame\native\build.ps1
# Set the ZIG environment variable to zig.exe, or make sure `zig` is on PATH.
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Join-Path $scriptDir '..\wasm'
$outFile = Join-Path $outDir 'rebuildbeta.wasm'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$zig = $null
if ($env:ZIG) {
  if (Test-Path $env:ZIG) { $zig = $env:ZIG }
  else {
    $cmd = Get-Command $env:ZIG -ErrorAction SilentlyContinue
    if ($cmd) { $zig = $cmd.Source }
  }
}
if (-not $zig) {
  $cmd = Get-Command zig -ErrorAction SilentlyContinue
  if ($cmd) { $zig = $cmd.Source }
}
if (-not $zig) {
  foreach ($candidate in @(
      'C:\zig\zig.exe',
      (Join-Path $env:USERPROFILE 'zig\zig.exe'),
      (Join-Path $env:LOCALAPPDATA 'Programs\zig\zig.exe')
    )) {
    if (Test-Path $candidate) { $zig = $candidate; break }
  }
}
if (-not $zig) {
  Write-Error 'zig not found: install Zig 0.14+ and add it to PATH, or set the ZIG environment variable to zig.exe.'
  exit 1
}

$exports = @(
  'bb_load_data', 'bb_blueprints',
  'bb_add_ship', 'bb_remove_ship', 'bb_remove_last', 'bb_clear_side', 'bb_clear_lineup',
  'bb_set_formation', 'bb_set_initial_distance', 'bb_set_spacing',
  'bb_step_initial_distance', 'bb_step_spacing', 'bb_move_ship',
  'bb_equip_fighter', 'bb_unequip_last_fighter', 'bb_action_message',
  'bb_state', 'bb_start', 'bb_restart', 'bb_return_to_setup',
  'bb_toggle_pause', 'bb_set_speed', 'bb_update', 'bb_snapshot', 'bb_report',
  'malloc', 'free'
)

$zigArgs = @(
  'c++', '-target', 'wasm32-wasi', '-std=c++17', '-Os', '-fno-exceptions',
  '-mexec-model=reactor',
  '-Wl,--export-memory', '-Wl,--gc-sections', '-Wl,--strip-all'
)
foreach ($fn in $exports) {
  $zigArgs += "-Wl,--export=$fn"
}
$zigArgs += @('-o', $outFile, (Join-Path $scriptDir 'bridge.cpp'))

$prevErrorAction = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$output = & $zig @zigArgs 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch 'mred-zone' }
$code = $LASTEXITCODE
$ErrorActionPreference = $prevErrorAction
if ($code -ne 0) {
  $output | ForEach-Object { Write-Host $_ }
  Write-Error "zig build failed (exit=$code)"
  exit $code
}
$output | ForEach-Object { Write-Host $_ }

$size = (Get-Item $outFile).Length
Write-Host "Built: $outFile ($size bytes)"
