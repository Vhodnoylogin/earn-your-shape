# Entrypoint of the optional offline toolkit ZIP. Does not install anything.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$MorphBench,
    [Parameter(Mandatory = $true)][string]$Plan,
    [string]$Output,
    [string]$Editor,
    [switch]$Flexion,
    [switch]$Detailed
)
$ErrorActionPreference = 'Stop'
$python = Join-Path $MorphBench 'launcher\python\python.exe'
$script = Join-Path $PSScriptRoot 'development\earn-your-shape\tools\regional\build.py'
$native = Join-Path $PSScriptRoot 'earn-your-shape-workbench-cli.exe'
foreach ($file in @($python, $script, $native, $Plan)) {
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "Required file missing. Extract the complete LP toolkit ZIP and check paths. $file"
    }
}
$arguments = @('-B', '-X', 'utf8', $script, '--host', $MorphBench, '--plan', $Plan,
               '--native', $native, '--scratch', $PSScriptRoot)
if ($Output) { $arguments += @('--output', $Output) }
if ($Editor) { $arguments += @('--editor', $Editor) }
if ($Flexion) { $arguments += '--flexion' }
if (-not $Detailed) { $arguments += '--summary' }
$previous = @($env:TEMP, $env:TMP, $env:TMPDIR)
try {
    $env:TEMP = $env:TMP = $env:TMPDIR = $PSScriptRoot
    & $python @arguments
    if ($LASTEXITCODE -ne 0) { throw "Local wardrobe check failed (exit $LASTEXITCODE)." }
} finally {
    $env:TEMP, $env:TMP, $env:TMPDIR = $previous
}
