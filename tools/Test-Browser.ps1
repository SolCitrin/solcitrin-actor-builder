# Runs the menu's browser tests (tests\prisma-browser.html) in a headless Microsoft Edge and prints the result.
#   powershell -ExecutionPolicy Bypass -File tools\Test-Browser.ps1
$ErrorActionPreference = 'Stop'
$project = Split-Path $PSScriptRoot -Parent
$edge = 'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
$profileDir = "$project\build\browser-test-$(Get-Date -Format yyyyMMdd-HHmmss)"
$url = ([Uri](Join-Path $project 'tests\prisma-browser.html')).AbsoluteUri
$start = New-Object Diagnostics.ProcessStartInfo
$start.FileName = $edge
$start.Arguments = '--headless --disable-gpu --no-first-run --no-default-browser-check --allow-file-access-from-files --virtual-time-budget=5000 --dump-dom --user-data-dir="' + $profileDir + '" "' + $url + '"'
$start.UseShellExecute = $false; $start.CreateNoWindow = $true; $start.RedirectStandardOutput = $true; $start.RedirectStandardError = $true
$proc = New-Object Diagnostics.Process; $proc.StartInfo = $start; [void]$proc.Start()
$out = $proc.StandardOutput.ReadToEndAsync(); $null = $proc.StandardError.ReadToEndAsync()
if (!$proc.WaitForExit(60000)) { throw 'Browser tests timed out.' }
$match = [regex]::Match($out.Result, '<pre id="result">(PASS [^<]+)</pre>')
if (!$match.Success) {
    New-Item -ItemType Directory -Force -Path "$project\build" | Out-Null
    [IO.File]::WriteAllText("$project\build\browser-test-dom.html", $out.Result)
    throw 'Browser tests did not pass; see build\browser-test-dom.html.'
}
Write-Host $match.Groups[1].Value
