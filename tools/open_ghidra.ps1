param(
    [string]$GhidraRoot = 'E:\persona5-tools\ghidra\ghidra_12.2_PUBLIC',
    [string]$JavaHome = 'E:\persona5-tools\java25\jdk-25.0.5.1+2'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$headless = Join-Path $GhidraRoot 'support\analyzeHeadless.bat'
if (!(Test-Path -LiteralPath $headless)) { throw "Ghidra headless not found" }
if (!(Test-Path -LiteralPath (Join-Path $JavaHome 'bin\java.exe'))) { throw "JDK not found" }
$env:JAVA_HOME = $JavaHome
$env:PATH = (Join-Path $JavaHome 'bin') + ';' + $env:PATH
python (Join-Path $PSScriptRoot 'prepare_ghidra.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$project = Join-Path $root 'analysis\ghidra_verified'
New-Item -ItemType Directory -Force $project | Out-Null
if (Test-Path (Join-Path $project 're-degeneration.gpr')) {
    throw 'Ghidra project already exists. Use it directly; do not overwrite it.'
}
python (Join-Path $PSScriptRoot 'inspect_imports.py')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $headless $project re-degeneration -import (Join-Path $root 'analysis\segment0.bin') -loader BinaryLoader -loader-baseAddr 0x81000000 -processor 'ARM:LE:32:v7' -cspec default -noanalysis -scriptPath (Join-Path $PSScriptRoot 'ghidra') -postScript MapVitaSegments.java (Join-Path $root 'analysis\segment1.bin') 0x810d0000 6012 2418988 (Join-Path $root 'analysis\import_seeds.tsv') -postScript SeedArchiveMatches.java (Join-Path $root 'analysis\ghidra_seeds_softfp.tsv')
exit $LASTEXITCODE
