@echo off
rem Compila o Eight Reds no Windows. Arrasta a tua ROM para cima deste ficheiro.
setlocal
chcp 65001 >nul
if not defined MSYS2 set "MSYS2=C:\msys64"
if not exist "%MSYS2%\usr\bin\bash.exe" (
    echo Falta o MSYS2, o programa que traz as ferramentas para compilar.
    echo Instala-o a partir de https://www.msys2.org e tenta outra vez.
    echo Se o tens noutra pasta: set MSYS2=D:\msys64
    pause
    exit /b 1
)
set "ER_ROM=%~1"
if not defined ER_ROM set /p "ER_ROM=Arrasta a tua ROM para esta janela e carrega em Enter: "
if not defined ER_ROM exit /b 1
set "ER_ROM=%ER_ROM:"=%"
set MSYSTEM=UCRT64
"%MSYS2%\usr\bin\bash.exe" -l "%~dp0lancador\construir_windows.sh" "%ER_ROM%"
echo.
pause
