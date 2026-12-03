@echo off
rem Skydreams Gara - permette al telefono di collegarsi al gioco (Windows Firewall).
rem Serve una sola volta. Chiede i permessi di amministratore.
net session >nul 2>&1
if errorlevel 1 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
echo Tolgo eventuali blocchi creati quando la finestra del firewall e' stata chiusa...
for %%f in ("%~dp0*.exe") do netsh advfirewall firewall delete rule name=all program="%%~ff" >nul 2>&1
netsh advfirewall firewall delete rule name="Skydreams Gara" >nul 2>&1
echo Apro le porte del pad (8080-8099) su tutte le reti...
netsh advfirewall firewall add rule name="Skydreams Gara" dir=in action=allow protocol=TCP localport=8080-8099 profile=any
for %%f in ("%~dp0*.exe") do netsh advfirewall firewall add rule name="Skydreams Gara" dir=in action=allow program="%%~ff" enable=yes profile=any >nul
echo.
echo Fatto. Riavvia Skydreams Gara e inquadra di nuovo il QR col telefono.
pause
