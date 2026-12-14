param(
    [string]$GhidraRoot = 'E:\persona5-tools\ghidra\ghidra_12.2_PUBLIC',
    [string]$JavaHome = 'E:\persona5-tools\java25\jdk-25.0.5.1+2'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$headless = Join-Path $GhidraRoot 'support\analyzeHeadless.bat'
$env:JAVA_HOME = $JavaHome
$env:PATH = (Join-Path $JavaHome 'bin') + ';' + $env:PATH
$project = Join-Path $root 'analysis\ghidra_verified'
if (!(Test-Path (Join-Path $project 're-degeneration.gpr'))) { throw 'Run open_ghidra.ps1 first' }
& $headless $project re-degeneration -process segment0.bin -noanalysis -scriptPath (Join-Path $PSScriptRoot 'ghidra') -postScript AnalyzeReference.java (Join-Path $root 'analysis\ghidra_seeds_softfp.tsv') (Join-Path $root 'analysis\functions.tsv')
exit $LASTEXITCODE
