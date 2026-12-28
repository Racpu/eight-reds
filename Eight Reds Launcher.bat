@echo off
rem Abre a janela que compila o Eight Reds. O Windows ja traz tudo o que ela precisa.
setlocal
set "ER_PASTA=%~dp0"
set "ER_ROM=%~1"
if not exist "%~dp0lancador\launcher_windows.cs" (
    echo Falta a pasta "lancador". Extrai primeiro o ZIP inteiro para uma pasta e abre este ficheiro a partir dela.
    pause
    exit /b 1
)
start "" "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -STA -WindowStyle Hidden -Command "$ErrorActionPreference = 'Stop'; try { Add-Type -IgnoreWarnings -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition ([IO.File]::ReadAllText($env:ER_PASTA + 'lancador\launcher_windows.cs')); [EightReds.Launcher]::Run() } catch { Add-Type -AssemblyName System.Windows.Forms; [void][Windows.Forms.MessageBox]::Show(($_ | Out-String), 'Eight Reds Launcher') }"
