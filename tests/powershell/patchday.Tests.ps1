# Executes selected production control flow with mocks. Never starts the game,
# calls Git, publishes anything, or touches the installed game folder.
param([Parameter(Mandatory = $true)][string]$OutDir)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
New-Item -ItemType Directory -Force $OutDir | Out-Null

function Read-Ast([string]$path) {
    $tokens = $null; $errors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($path, [ref]$tokens, [ref]$errors)
    if ($errors) { throw ($errors | Out-String) }
    return $ast
}
function Assert-Equal($actual, $expected) {
    if ($actual -cne $expected) { throw "Expected '$expected', got '$actual'" }
}

$patch = Read-Ast (Join-Path $repo 'tools\patch-day.ps1')
# patch-day.ps1 is a thin wrapper over `python -m cdal_tools patch-day` (python/cdal_tools/patch_day.py, tested
# in python/tests/test_patch_day.py): every one of its parameters must reach the Python command line.
$text = $patch.Extent.Text
foreach ($prm in $patch.ParamBlock.Parameters) {
    $name = $prm.Name.VariablePath.UserPath
    $flag = '--' + (($name -creplace '([a-z0-9])([A-Z])', '$1-$2') -replace 'AI$', '-ai').ToLower() -replace '--+', '-'
    $flag = $flag -replace '^-', '--'
    if (-not $text.Contains("`"$flag`"")) { throw "patch-day.ps1 doesn't pass -$name on as $flag" }
}
if (-not $text.Contains('-m cdal_tools patch-day @a')) { throw 'patch-day.ps1 does not run cdal_tools patch-day' }
if (-not $text.Contains('exit $code')) { throw 'patch-day.ps1 does not pass the exit code on' }
Write-Host 'PASS: patch-day.ps1 passes every parameter and the exit code through to cdal patch-day'

# tools\patch-watch.ps1 is left out of the clean repository (python/cdal_tools/publish.py, EXCLUDE).
if (Test-Path (Join-Path $repo 'tools\patch-watch.ps1')) {
# Keep the actual exit statements by running only the post-dialog tail in a child
# shell. Its Start-Process and Save-State are mocks, not the real patch-day script.
$watch = Read-Ast (Join-Path $repo 'tools\patch-watch.ps1')
$prompt = $watch.EndBlock.Statements | Where-Object { $_.Extent.Text.StartsWith('if ($NoAsk) {') }
if (@($prompt).Count -ne 1) { throw 'Watcher prompt block was not found' }
$tail = $watch.Extent.Text.Substring($prompt.Extent.EndOffset)
$wrapper = @'
param([string]$StateFile, [int]$Code, [string]$Decision)
$ErrorActionPreference = 'Stop'
$go = $Decision -eq 'Yes'
$patchDay = 'unused patch-day.ps1'
$NoAutoMerge = $false
$GameDir = 'unused game path'
$failed = 0
$version = '1.0.0.1'
$env:LOCALAPPDATA = Split-Path -Parent $StateFile
function Log([string]$msg) { }
function Publish-Status([string]$st, [string]$detail = "") {
    Add-Content -LiteralPath "$StateFile.status" -Value $st
    if ($st -eq 'finished') { Set-Content -LiteralPath "$StateFile.detail" -Value $detail }
}
function Save-State { Set-Content -LiteralPath $StateFile -Value 'saved' }
function Save-Failure([int]$count) { Set-Content -LiteralPath $StateFile -Value "failed $count" }
function Start-Process {
    param($FilePath, $ArgumentList, $WorkingDirectory, [switch]$Wait, [switch]$PassThru)
    if (-not $Wait -or -not $PassThru -or $ArgumentList -match '-NoExit') { throw 'Must wait for child exit' }
    if ((Get-Content -LiteralPath $StateFile -Raw).Trim() -ne 'old stamp') { throw 'Saved state before success' }
    if ($Code -eq -1) { throw 'mock launch failure' }
    # what patch day writes when it ends (python/cdal_tools/patch_day.py write_result)
    New-Item -ItemType Directory -Force (Join-Path $env:LOCALAPPDATA 'CDAL') | Out-Null
    Set-Content -LiteralPath (Join-Path $env:LOCALAPPDATA 'CDAL\patch-day-result.json') -Encoding UTF8 -Value (
        '{"state": "pr-open", "detail": "Pull request https://x/1 is open.", "pr_url": "https://x/1"}')
    return [pscustomobject]@{ ExitCode = $Code }
}
'@
$wrapperPath = Join-Path $OutDir 'watch-tail.ps1'
Set-Content -LiteralPath $wrapperPath -Value ($wrapper + "`n" + $tail) -Encoding UTF8
$statePath = Join-Path $OutDir 'watch-state.txt'
foreach ($case in @(
    @{ code = 7; decision = 'Yes'; expected = 'failed 1'; exit = 7; status = 'running,failed' },
    @{ code = 4; decision = 'Yes'; expected = 'old stamp'; exit = 0; status = 'running,running' },
    @{ code = -1; decision = 'Yes'; expected = 'old stamp'; exit = 1; status = 'running' },
    @{ code = 0; decision = 'Yes'; expected = 'saved'; exit = 0; status = 'running,finished' },
    @{ code = 0; decision = 'No'; expected = 'saved'; exit = 0; status = '' }
)) {
    Set-Content -LiteralPath $statePath -Value 'old stamp'
    $ErrorActionPreference = 'Continue'  # an expected child error must not abort this test host
    $childOutput = & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $wrapperPath `
        -StateFile $statePath -Code $case.code -Decision $case.decision 2>&1
    $childExit = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    Assert-Equal $childExit $case.exit
    Assert-Equal ((Get-Content -LiteralPath $statePath -Raw).Trim()) $case.expected
    $published = if (Test-Path "$statePath.status") { (Get-Content -LiteralPath "$statePath.status") -join ',' } else { '' }
    Remove-Item "$statePath.status" -ErrorAction SilentlyContinue
    Assert-Equal $published $case.status
    if ($case.status -eq 'running,finished') {
        Assert-Equal ((Get-Content -LiteralPath "$statePath.detail" -Raw).Trim()) 'pr-open: Pull request https://x/1 is open.'
    }
    Remove-Item "$statePath.detail" -ErrorAction SilentlyContinue
    Remove-Item (Join-Path $OutDir 'CDAL\patch-day-result.json') -ErrorAction SilentlyContinue
}
Write-Host 'PASS: failed run remains retryable, another run holding the lock is no failure, launch failure, successful run, and explicit skip, each with its published status, and the result read from patch-day-result.json'
} else {
    Write-Host 'SKIP: the patch watch checks (tools\patch-watch.ps1 is only in the work repository)'
}

