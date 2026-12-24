<#
Edition:
##  24/12/2026 by Tsukini

File Name:
##  smoke_windows.ps1

File Description:
##  Test of the setup on a real Windows (CI): silent install, --version, --help, the check of a file, the folder in the PATH,
##  silent uninstall, nothing left. Files of the user in the
##  install folder are never deleted (setup), and a folder in use is refused
#>
[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$Setup)
$ErrorActionPreference = "Stop"

$folder = Join-Path $env:ProgramFiles "xstyle"
$exe = Join-Path $folder "xstyle.exe"
$keys = "HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\xstyle", "HKLM:\Software\xstyle"

function Run([string[]]$Arguments) {
    & $exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "xstyle $Arguments failed ($LASTEXITCODE)" }
}

function InPath() {
    return ([Environment]::GetEnvironmentVariable("Path", "Machine") -split ";") -contains $folder
}

function Install([string]$File = $Setup) {
    $install = Start-Process -FilePath $File -ArgumentList "/S" -Wait -PassThru
    if ($install.ExitCode -ne 0) { throw "the setup failed ($($install.ExitCode))" }
}

# The uninstaller runs from a copy of itself and returns at once: its last registry key is waited for
function Uninstall() {
    Start-Process -FilePath (Join-Path $folder "uninstall.exe") -ArgumentList "/S" -Wait
    for ($i = 0; $i -lt 60 -and (Test-Path "HKLM:\Software\xstyle"); ++$i) { Start-Sleep -Seconds 1 }
}

# A file of someone else in a folder, and a check that it is still there
function Foreign([string]$Path) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $Path) | Out-Null
    Set-Content -LiteralPath $Path -Value "not of xstyle"
}

function Kept([string]$Root, [string[]]$Files) {
    foreach ($file in $Files) { if (-not (Test-Path -LiteralPath (Join-Path $Root $file))) { throw "deleted: $file in $Root" } }
    $found = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Force)
    if ($found.Count -ne $Files.Count) { throw "in $Root after the removal: $(Get-ChildItem -LiteralPath $Root -Recurse -Name)" }
}

# A folder in use is refused
$other = Join-Path $env:TEMP "xstyle-other"
Foreign (Join-Path $other "keep.txt")
$refused = Start-Process -FilePath $Setup -ArgumentList "/S", "/D=$other" -Wait -PassThru
if ($refused.ExitCode -ne 2) { throw "setup over a folder in use: exit $($refused.ExitCode)" }
Kept $other "keep.txt"
if (Test-Path "HKLM:\Software\xstyle") { throw "the refused setup wrote in the registry" }
Remove-Item -Recurse -Force $other

# An update of the 1.7.3 (its uninstaller removed the whole folder): replaced by the new one, never run
$old = Join-Path $env:TEMP "xstyle-1.7.3-setup.exe"
Invoke-WebRequest "https://github.com/TsukiNi22/xstyle/releases/download/v1.7.3/xstyle-windows-x64-setup.exe" -OutFile $old
Install $old
Foreign (Join-Path $folder "keep.txt")
Install
Uninstall
if (-not (Test-Path -LiteralPath (Join-Path $folder "keep.txt"))) { throw "deleted by the update of an old copy" }
Remove-Item -Recurse -Force $folder

Install
if (-not (Test-Path $exe)) { throw "not installed: $exe" }
if (-not (InPath)) { throw "not in the PATH: $folder" }
Run "--version"
Run "--help"

# The check of a file with one issue (trailing spaces), in a folder with a space and an accent
$work = Join-Path $env:TEMP "xstyle smoke é"
New-Item -ItemType Directory -Force -Path $work | Out-Null
Set-Content -Path (Join-Path $work "sample.py") -Value "x = 1  "
$report = (& $exe "--rtk" $work) -join "`n"
if ($LASTEXITCODE -ne 1 -or $report -notmatch "G-TRAILING") { throw "the check failed ($LASTEXITCODE): $report" }
Remove-Item -Recurse -Force $work

Uninstall
$left = @($folder) + $keys | Where-Object { Test-Path $_ }
if ($left) { throw "left after the uninstall: $($left -join ', ')" }
if (InPath) { throw "left in the PATH: $folder" }

# An update over the installed copy is accepted; files added there stay after the uninstall
Install
Install
$added = "keep.txt", "licenses\keep.txt"
foreach ($file in $added) { Foreign (Join-Path $folder $file) }
Uninstall
Kept $folder $added
if (InPath) { throw "left in the PATH: $folder" }
Remove-Item -Recurse -Force $folder

Write-Host "setup ok: install, run, uninstall"
exit 0 # else the step takes the code of the last program run (1: the check found its issue)
