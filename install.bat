@echo off
setlocal

set "INSTALL_DIR=%LOCALAPPDATA%\iGxC"
set "SAMPLES_DIR=%INSTALL_DIR%\samples"
set "EXE_URL=https://github.com/dev-aemni/iGxC/releases/latest/download/igxc-windows-x86_64.exe"
set "ZIP_URL=https://github.com/dev-aemni/iGxC/archive/refs/heads/master.zip"

echo Installing iGxC to "%INSTALL_DIR%"...

if not exist "%INSTALL_DIR%" mkdir "%INSTALL_DIR%"
if not exist "%SAMPLES_DIR%" mkdir "%SAMPLES_DIR%"

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; " ^
  "$ErrorActionPreference = 'Stop'; " ^
  "Write-Host 'Downloading igxc-windows-x86_64.exe...'; " ^
  "Invoke-WebRequest -Uri '%EXE_URL%' -OutFile '%INSTALL_DIR%\igxc.exe'; " ^
  "$zip = Join-Path $env:TEMP 'igxc_repo.zip'; " ^
  "$ext = Join-Path $env:TEMP 'igxc_repo_ext'; " ^
  "if (Test-Path $ext) { Remove-Item $ext -Recurse -Force }; " ^
  "Write-Host 'Downloading samples folder...'; " ^
  "Invoke-WebRequest -Uri '%ZIP_URL%' -OutFile $zip; " ^
  "Expand-Archive -Path $zip -DestinationPath $ext -Force; " ^
  "$srcSamples = Get-ChildItem -Path $ext -Directory | ForEach-Object { Join-Path $_.FullName 'samples' } | Where-Object { Test-Path $_ } | Select-Object -First 1; " ^
  "if ($srcSamples) { Copy-Item -Path (Join-Path $srcSamples '*') -Destination '%SAMPLES_DIR%' -Recurse -Force }; " ^
  "Remove-Item $zip -Force -ErrorAction SilentlyContinue; " ^
  "Remove-Item $ext -Recurse -Force -ErrorAction SilentlyContinue; " ^
  "$userPath = [Environment]::GetEnvironmentVariable('Path', 'User'); " ^
  "if (-not $userPath) { $userPath = '' }; " ^
  "$parts = $userPath -split ';' | Where-Object { $_ -ne '' }; " ^
  "if ($parts -notcontains '%INSTALL_DIR%') { " ^
  "  $newPath = (($parts + '%INSTALL_DIR%') -join ';'); " ^
  "  [Environment]::SetEnvironmentVariable('Path', $newPath, 'User'); " ^
  "  Write-Host 'Added iGxC to User PATH.' " ^
  "} else { Write-Host 'iGxC is already in User PATH.' }; " ^
  "[Environment]::SetEnvironmentVariable('IGXC_SAMPLES', '%SAMPLES_DIR%', 'User')"

if errorlevel 1 (
    echo.
    echo Installation failed!
    pause
    exit /b 1
)

echo.
echo Done!
echo   Executable : %INSTALL_DIR%\igxc.exe
echo   Samples    : %SAMPLES_DIR%
echo.
echo Open a new Command Prompt or PowerShell and run:
echo   igxc --help
pause
