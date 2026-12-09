@echo off
REM Official Authenticode Code-Signing helper for AudacityLauncher.exe
REM Usage: sign.bat path\to\your_official_cert.pfx YOUR_CERT_PASSWORD
if "%~1"=="" (
    echo Usage: sign.bat ^<cert.pfx^> [password]
    echo Obtain an official Code Signing certificate from Microsoft Trusted Signing, DigiCert, Sectigo, or SSL.com.
    exit /b 1
)
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 /f "%~1" /p "%~2" "..\..\AudacityLauncher.exe"
if errorlevel 1 (
    echo [ERROR] signtool failed. Make sure Windows SDK signtool.exe is in PATH.
    exit /b 1
)
echo [OK] AudacityLauncher.exe signed with SHA-256 + RFC3161 timestamp!
