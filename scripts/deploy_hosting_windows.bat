@echo off
setlocal
cd /d "%~dp0..\firebase_web"
if not exist "public\firebase-config.js" (
  echo [ERROR] Missing public\firebase-config.js
  echo Copy the existing WORKING file from your Firebase V1 project.
  echo Do NOT paste passwords or admin keys into browser files.
  pause
  exit /b 1
)
firebase deploy --project iot-light-a2223 --only hosting
if errorlevel 1 (
 echo Deploy failed. Your last published website is unaffected if the command did not succeed.
) else (
 echo Visit https://iot-light-a2223.web.app and press Ctrl+F5
)
pause
