param([switch]$SkipBuild, [string]$Jar)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    # The shared runtime, launcher and tools (j2me-port-kit) are a git submodule.
    if (!(Test-Path (Join-Path 'kit' 'j2pk.py'))) {
        & git submodule update --init kit
        if ($LASTEXITCODE -ne 0) { throw 'git submodule update failed' }
    }
    $j2pk = Join-Path 'kit' 'j2pk.py'
    & python $j2pk bootstrap
    if ($LASTEXITCODE -ne 0) { throw "j2pk bootstrap failed ($LASTEXITCODE)" }
    $reference = @($j2pk, 'reference')
    if ($Jar) { $reference += @('--jar', $Jar) }
    & python @reference
    if ($LASTEXITCODE -ne 0) { throw "j2pk reference failed ($LASTEXITCODE)" }
    & python $j2pk translate
    if ($LASTEXITCODE -ne 0) { throw "j2pk translate failed ($LASTEXITCODE)" }
    if (!$SkipBuild) {
        & .\@@ID@@\port\build.bat Release
        if ($LASTEXITCODE -ne 0) { throw 'Windows build/checks failed' }
        & python $j2pk oracle
        if ($LASTEXITCODE -ne 0) { throw 'Engine equivalence check failed' }
    }
} finally { Pop-Location }
