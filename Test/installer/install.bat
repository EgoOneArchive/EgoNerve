@echo off
setlocal
set "EGO_PACKAGE=%~dp0"
set "EGO_INSTALL_BATCH=%~f0"
if defined EGO_INSTALL_TEST_ROOT goto install
powershell -NoProfile -Command "exit (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))"
if not errorlevel 1 goto install
powershell -NoProfile -Command "$p=Start-Process -FilePath $env:EGO_INSTALL_BATCH -Verb RunAs -WindowStyle Hidden -PassThru -Wait; exit $p.ExitCode"
exit /b %errorlevel%
:install
powershell -NoProfile -Command "& ([scriptblock]::Create([IO.File]::ReadAllText((Join-Path $env:EGO_PACKAGE 'install.ps1'))))"
exit /b %errorlevel%
