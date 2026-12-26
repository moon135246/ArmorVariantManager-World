[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputRoot,
    [string[]]$Only,
    [switch]$IncludeDesktop
)
$ErrorActionPreference = 'Stop'
if ($OutputRoot -notmatch '^(?:[a-zA-Z]:[\\/]|\\\\[^\\]+\\[^\\]+\\)') {
    throw 'Pass a new absolute output directory.'
}
$base = [IO.Path]::GetFullPath($OutputRoot)
if (Test-Path -LiteralPath $base) { throw "Output directory already exists: $base" }
$source = Split-Path -Parent $PSScriptRoot
$tests = @('fonts','storage','shapes','hotkey-ui','multiplayer','parts','profile-mismatch','render-compat',
           'state','transforms','advanced','scene','hotkeys','variant-profiles','mesh-display',
           'updates','physics','visibility-compat','layout','reorder','dissolve-dx11','dissolve-probe')
if ($IncludeDesktop) { $tests += 'appearance','hub' }
if ($Only) {
    foreach ($name in $Only) { if ($name -notin $tests) { throw "Unknown or disabled suite: $name" } }
    $tests = $tests | Where-Object { $_ -in $Only }
}
$logRoot = Join-Path $base 'log'
$temp = Join-Path $base 'tmp'
New-Item -ItemType Directory -Path $base,$logRoot,$temp | Out-Null
foreach ($folder in 'src','tools','third_party') {
    Copy-Item -LiteralPath (Join-Path $source $folder) -Destination $base -Recurse
}
$notes = Join-Path $source '发布\nativePC\plugins\WorldDiff\更新日志.md'
Copy-Item -LiteralPath $notes -Destination (Join-Path $base 'notes.md')
$before = $env:TEMP,$env:TMP,$env:CL
$failed = @()
Push-Location -LiteralPath $base
try {
    $env:TEMP = $temp
    $env:TMP = $temp
    $env:CL = '/MP6'
    foreach ($name in $tests) {
        $log = Join-Path $logRoot "$name.log"
        $script = Join-Path $base "tools\test-$name.cmd"
        $rc = 1
        try {
            & $script *> $log
            $rc = $LASTEXITCODE
            if ($rc -eq 0 -and $name -notin 'visibility-compat','render-compat','dissolve-probe') {
                $exe = Join-Path $base ('build\test_' + $name.Replace('-','_') + '.exe')
                if ($name -eq 'updates') {
                    & $exe (Join-Path $base 'notes.md') *>> $log
                } else {
                    & $exe *>> $log
                }
                $rc = $LASTEXITCODE
            }
        } catch {
            $_ | Out-String | Add-Content -LiteralPath $log
            $rc = 1
        }
        if ($rc -ne 0) { $failed += $name }
        $result = "$name $rc $(Get-Content -LiteralPath $log -Tail 1)"
        $result | Tee-Object -FilePath (Join-Path $logRoot 'summary.txt') -Append
    }
} finally {
    $env:TEMP,$env:TMP,$env:CL = $before
    Pop-Location
}
if ($failed.Count) { throw "Failed suites: $($failed -join ', '). Logs: $logRoot" }
Write-Output "Passed $(@($tests).Count) suites. Logs: $logRoot"
