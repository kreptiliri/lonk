@echo off
setlocal
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" (
    echo .NET Framework 4 compiler not found.
    exit /b 1
)
"%CSC%" /warnaserror /target:winexe /optimize+ /nologo /langversion:5 /codepage:65001 /reference:System.Windows.Forms.dll /reference:System.Drawing.dll /out:"%~dp0LonkPanel.exe" "%~dp0lonk_panel_win.cs"
exit /b %errorlevel%
