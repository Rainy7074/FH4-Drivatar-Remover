param(
    [string]$Zig = 'zig',
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$src = Join-Path $root 'src'
$dist = Join-Path $root 'dist'
$modDir = Join-Path $dist 'FH4Mods\FH4DrivatarControl'

if (Test-Path -LiteralPath $Zig) {
    $zigExe = (Resolve-Path -LiteralPath $Zig).Path
} else {
    $cmd = Get-Command $Zig -ErrorAction Stop
    $zigExe = $cmd.Source
}

New-Item -ItemType Directory -Force -Path $modDir | Out-Null
Write-Host "Using Zig: $zigExe"
Write-Host "Building FH4Mods loader (dinput8.dll)..."
$common = @('cc', '-target', 'x86_64-windows-gnu', '-O2', '-Wall', '-Wextra', '-shared', '-s', '-Wl,--subsystem,windows')
& $zigExe @common '-o' (Join-Path $dist 'dinput8.dll') (Join-Path $src 'dinput8_loader.c') '-luser32'
if ($LASTEXITCODE -ne 0) { throw 'dinput8.dll build failed' }

Write-Host "Building FH4DrivatarControl.asi..."
& $zigExe @common '-o' (Join-Path $modDir 'FH4DrivatarControl.asi') (Join-Path $src 'fh4drivatar_mod.c') '-luser32' '-lversion'
if ($LASTEXITCODE -ne 0) { throw 'FH4DrivatarControl.asi build failed' }

# zig cc writes import libraries next to shared outputs; they are not used.
Remove-Item -LiteralPath (Join-Path $dist 'dinput8_loader.lib'),
    (Join-Path $modDir 'fh4drivatar_mod.lib') -Force -ErrorAction SilentlyContinue
Copy-Item -LiteralPath (Join-Path $src 'FH4DrivatarControl.ini') -Destination (Join-Path $modDir 'FH4DrivatarControl.ini') -Force

Write-Host "Built into $dist"
Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $dist 'dinput8.dll'),
    (Join-Path $modDir 'FH4DrivatarControl.asi') | Format-Table -AutoSize
