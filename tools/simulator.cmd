@echo off
rem Clawd OS simulator window: the real UI, mouse = touch.
rem Arguments: --first-run (start with the first-run conversation), --zoom 2
set "SDL2_DIR=D:/tools/SDL2-2.30.9/x86_64-w64-mingw32"
set "PATH=D:\tools\SDL2-2.30.9\x86_64-w64-mingw32\bin;D:\tools\mingw64\bin;D:\tools\bin;D:\tools\node;%PATH%"
cd /d "%~dp0..\firmware"
pio run -e sim_window || (pause & exit /b 1)
.pio\build\sim_window\program.exe %*
