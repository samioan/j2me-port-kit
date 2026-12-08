# The package must hold exactly the launcher, the game, its checker and the readmes: no game data.
# Names come from the repo's port.json (exe, launcher, wide_width). Usage: check_dist.ps1 -Port <id>\port
param([Parameter(Mandatory = $true)][string]$Port)
$ErrorActionPreference = 'Stop'
$cfg = Get-Content -Raw -LiteralPath (Join-Path $Port '..\..\port.json') | ConvertFrom-Json
$exe = if ($cfg.exe) { $cfg.exe } else { $cfg.id }
$launcher = "$($cfg.launcher).exe"
$dist = Join-Path $Port 'dist'
# Relative paths: the launcher at the top, the game and its checker in bin\ (launcher/updater.cpp's
# package check refuses an update zip without this shape).
$expected = @($launcher, 'README.txt', 'NOTICE.md', "bin\$exe.exe", "bin\${exe}_check.exe")
if (!(Test-Path -LiteralPath $dist)) { throw 'Build the package first with build_dist.bat' }
$dist = (Resolve-Path -LiteralPath $dist).Path
$files = @(Get-ChildItem -LiteralPath $dist -Recurse -File)
foreach ($file in $files) {
    $relative = $file.FullName.Substring($dist.Length + 1)
    if ($relative -notin $expected) { throw "Unexpected package file: $relative" }
}
foreach ($name in $expected) {
    if (!(Test-Path -LiteralPath (Join-Path $dist $name))) { throw "Missing package file: $name" }
}
# Two names for one program: the launcher and the game overwrote each other in the build folder.
if ((Get-FileHash -LiteralPath (Join-Path $dist $launcher)).Hash -eq (Get-FileHash -LiteralPath (Join-Path $dist "bin\$exe.exe")).Hash) {
    throw "$launcher and bin\$exe.exe are the same file"
}
# The launcher embeds its artwork (banner ~90 KB, icon ~50 KB); a launcher without them is a broken build.
if ((Get-Item (Join-Path $dist $launcher)).Length -lt 120KB) { throw "$launcher is missing its embedded artwork" }
# The game engine must start and keep ticking without any game data present.
$width = if ($cfg.wide_width) { $cfg.wide_width } else { $cfg.base_width }
$checkArgs = @('--data', 'no-such-directory', '--ticks', '40', '--quiet')
if ($width) { $checkArgs += @('--width', "$width") }
& (Join-Path $dist "bin\${exe}_check.exe") @checkArgs
if ($LASTEXITCODE -ne 0) { throw 'Packaged engine failed its data-free run' }
Write-Host 'PASS: package contains only the launcher, the game, its checker and the readmes; no game data'
