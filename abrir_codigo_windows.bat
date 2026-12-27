@echo off
rem Junta o codigo completo do jogo em C:\eight-reds-codigo, para o alterares. Da primeira vez, arrasta a tua ROM para cima deste ficheiro.
setlocal
chcp 65001 >nul
if not defined MSYS2 set "MSYS2=C:\msys64"
if not exist "%MSYS2%\usr\bin\bash.exe" (
    echo Falta o MSYS2. Instala-o a partir de https://www.msys2.org e tenta outra vez.
    pause
    exit /b 1
)
set MSYSTEM=UCRT64
"%MSYS2%\usr\bin\bash.exe" -l "%~dp0lancador\codigo.sh" abrir "%~1"
echo.
pause
