@echo off
REM tools/embed_assets.bat
REM Requires xxd — install via Git for Windows or WSL

setlocal

set ASSETS=..\assets
set OUT=..\src\assets

if not exist "%OUT%" mkdir "%OUT%"

echo === eFStore Asset Embedder ===

call :embed "%ASSETS%\logo.png"        g_asset_logo        "%OUT%\logo.h"
call :embed "%ASSETS%\cross.png"       g_asset_cross       "%OUT%\cross.h"
call :embed "%ASSETS%\circle.png"      g_asset_circle      "%OUT%\circle.h"
call :embed "%ASSETS%\triangle.png"    g_asset_tri         "%OUT%\triangle.h"
call :embed "%ASSETS%\l1r1.png"        g_asset_l1r1        "%OUT%\l1r1.h"
call :embed "%ASSETS%\placeholder.png" g_asset_placeholder "%OUT%\placeholder.h"

echo.
echo === Done ===
goto :eof

:embed
echo   Embedding %~1 as %~2
xxd -i %~1 > %~3
echo Done.
goto :eof