param(
    [string]$LogName = "airplay-debug-device.log",
    [int]$WaitSeconds = 30,
    [int]$RunSeconds = 25,
    [switch]$Reference,
    [switch]$ExtractTest,
    [switch]$PerfTest,
    [switch]$NoDebugger
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$logDir = Join-Path $root 'build\loader_probe'
$stage = if ($Reference) { Join-Path $root 'build\reference_stage' } elseif ($ExtractTest) { Join-Path $root 'build\extract_stage' } elseif ($PerfTest) { Join-Path $root 'build\perf_stage' } else { $logDir }
$title = if ($Reference) { 'REDG00001' } else { 'RDGPRB001' }
$eboot = Join-Path $stage 'eboot.bin'
$sfo = Join-Path $stage 'sce_sys\param.sfo'
if (!(Test-Path -LiteralPath $eboot) -or !(Test-Path -LiteralPath $sfo)) {
    throw 'Build or param.sfo missing'
}
$bytes = [IO.File]::ReadAllBytes($sfo)
if ($bytes.Length -lt 20 -or [BitConverter]::ToUInt32($bytes,0) -ne 0x46535000) { throw 'Invalid SFO' }
$keyStart = [BitConverter]::ToUInt32($bytes,8)
$dataStart = [BitConverter]::ToUInt32($bytes,12)
$entryCount = [BitConverter]::ToUInt32($bytes,16)
$attr = $null
$actualTitle = $null
for ($i=0; $i -lt $entryCount; ++$i) {
    $entry = 20 + 16*$i
    $k = $keyStart + [BitConverter]::ToUInt16($bytes,$entry)
    $end = [Array]::IndexOf($bytes,[byte]0,$k)
    $name = [Text.Encoding]::ASCII.GetString($bytes,$k,$end-$k)
    $value = $dataStart + [BitConverter]::ToUInt32($bytes,$entry+12)
    if ($name -eq 'ATTRIBUTE2') { $attr = [BitConverter]::ToUInt32($bytes,$value) }
    if ($name -eq 'TITLE_ID') { $actualTitle = [Text.Encoding]::ASCII.GetString($bytes,$value,[Array]::IndexOf($bytes,[byte]0,$value)-$value) }
}
if ($attr -ne 12 -or $actualTitle -ne $title) { throw 'Unexpected SFO title or ATTRIBUTE2' }
# PowerShell -notmatch on an array returns the nonmatching elements, NOT
# a scalar inverse of -match. Parse process rows explicitly, fail closed.
function Get-DeviceProcesses {
    $lines = @(psp2ctrl plist 2>&1)
    if ($LASTEXITCODE -ne 0) { throw 'psp2ctrl plist failed' }
    $processes = @()
    foreach ($line in $lines) {
        if ("$line" -match '^\s*(0x[0-9a-fA-F]+)\s+0x[0-9a-fA-F]+\s+(\S+)\s+(.+?)\s*$') {
            $processes += [pscustomobject]@{Pid=$Matches[1];Name=$Matches[2];Path=$Matches[3]}
        }
    }
    if ($processes.Count -eq 0) { throw 'No readable process listing' }
    return $processes
}
function Test-DeviceIdle {
    $processes = @(Get-DeviceProcesses)
    return ($processes.Count -eq 1 -and $processes[0].Name -eq 'SceShell' -and
            $processes[0].Path -eq 'vs0:vsh/shell/shell.self')
}
$until = (Get-Date).AddSeconds($WaitSeconds)
while (!(Test-DeviceIdle)) {
    if ((Get-Date) -ge $until) {
        Write-Output 'DEVKIT_BUSY: no launch'
        return
    }
    Start-Sleep -Milliseconds 1000
}
# Recheck immediately before start. Other projects may race this check;
# never force-connect or reboot, and never kill another title.
if (!(Test-DeviceIdle)) { Write-Output 'DEVKIT_BUSY: no launch'; return }
try {
    $runArgs = @('/console:all', "/timeout:$RunSeconds", '/elf', $eboot)
    if (!$NoDebugger) { $runArgs = @('/debug', '/kill') + $runArgs }
    psp2run @runArgs 2>&1 |
        Tee-Object -FilePath (Join-Path $logDir $LogName)
} finally {
    $expected = ('host0:' + $eboot.Replace('\','/'))
    $ours = @(Get-DeviceProcesses | Where-Object { $_.Name -eq $title -and $_.Path -eq $expected })
    foreach ($p in $ours) { psp2ctrl pkill $p.Pid }
    psp2ctrl plist
}
