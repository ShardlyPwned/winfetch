@echo off
title winfetch
set "BASE=https://raw.githubusercontent.com/ShardlyPwned/winfetch/main"

if exist "%~dp0install.ps1" (
    powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1"
) else (
    powershell -NoProfile -ExecutionPolicy Bypass -Command "irm %BASE%/install.ps1 | iex"
)
