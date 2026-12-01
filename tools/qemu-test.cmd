@echo off
rem Runs the real ESP32 firmware in Espressif QEMU and checks it over the UART.
set "PATH=D:\tools\mingw64\bin;D:\tools\bin;D:\tools\node;%PATH%"
cd /d "%~dp0.."
node tools\qemu-test.mjs
pause
