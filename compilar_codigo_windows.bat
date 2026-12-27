@echo off
rem Compila o codigo que esta em C:\eight-reds-codigo. O jogo fica na pasta "jogo".
setlocal
chcp 65001 >nul
if not defined MSYS2 set "MSYS2=C:\msys64"
if not exist "%MSYS2%\usr\bin\bash.exe" (
    echo Falta o MSYS2. Instala-o a partir de https://www.msys2.org e tenta outra vez.
    pause
    exit /b 1
)
set MSYSTEM=UCRT64
"%MSYS2%\usr\bin\bash.exe" -l "%~dp0lancador\codigo.sh" compilar
echo.
pause
