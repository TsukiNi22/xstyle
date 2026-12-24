<#
Edition:
##  24/12/2026 by Tsukini

File Name:
##  smoke_windows.ps1

File Description:
##  Test of the setup on a real Windows (CI): silent install, --version, --help, the check of a file, the folder in the PATH,
##  silent uninstall, nothing left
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

$install = Start-Process -FilePath $Setup -ArgumentList "/S" -Wait -PassThru
if ($install.ExitCode -ne 0) { throw "the setup failed ($($install.ExitCode))" }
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

# The uninstaller runs from a copy of itself and returns at once: the folder is waited for
Start-Process -FilePath (Join-Path $folder "uninstall.exe") -ArgumentList "/S" -Wait
for ($i = 0; $i -lt 60 -and (Test-Path $folder); ++$i) { Start-Sleep -Seconds 1 }
$left = @($folder) + $keys | Where-Object { Test-Path $_ }
if ($left) { throw "left after the uninstall: $($left -join ', ')" }
if (InPath) { throw "left in the PATH: $folder" }
Write-Host "setup ok: install, run, uninstall"
exit 0 # else the step takes the code of the last program run (1: the check found its issue)
