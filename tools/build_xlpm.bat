@echo off
setlocal
set "GO=go.exe"
if exist "%~dp0..\build\xlpm\go\bin\go.exe" set "GO=%~dp0..\build\xlpm\go\bin\go.exe"
"%GO%" version >nul 2>&1
if errorlevel 1 (
    echo No Go compiler. Keeping existing xlpm.exe if installed. Install Go 1.23+ to rebuild xl pm.
    exit /b 0
)
set "DEST=%~f1"
set "CGO_ENABLED=0"
set "GOTOOLCHAIN=local"
pushd "%~dp0..\cmd\xlpm"
"%GO%" build -buildvcs=false -trimpath -ldflags="-s -w" -o "%DEST%\xlpm.exe" .
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
