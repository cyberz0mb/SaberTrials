@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "ST_GAME=%~f1"
if defined ST_GAME if exist "%ST_GAME%\base\assets0.pk3" goto checkmod
for %%G in ("%~dp0..\.." "%ProgramFiles(x86)%\Steam\steamapps\common\Jedi Academy\GameData") do (
    if exist "%%~fG\base\assets0.pk3" (
        set "ST_GAME=%%~fG"
        goto checkmod
    )
)
echo Drag your Jedi Academy GameData folder onto Launch Weather Preview.cmd.
pause
exit /b 1

:checkmod
set "ST_CLIENT=%ST_GAME%\SaberTrials\client"
if not exist "%ST_CLIENT%\SDL2.dll" goto missingmod
if not exist "%ST_CLIENT%\stock\uix86_64.dll" goto missingmod
set "ST_PREVIEW_HOME=%LOCALAPPDATA%\SaberTrials-Weather-Preview"
if not defined ST_PRIVATE_WEATHER_CA if exist "%LOCALAPPDATA%\SaberTrialsPrivateWeatherAccounts\weather-ca.pem" set "ST_PRIVATE_WEATHER_CA=%LOCALAPPDATA%\SaberTrialsPrivateWeatherAccounts\weather-ca.pem"
if not exist "%ST_PREVIEW_HOME%\SaberTrials\." mkdir "%ST_PREVIEW_HOME%\SaberTrials" || goto copyfailed
call :stage "%~dp0modules\cgamex86_64.dll" "%ST_PREVIEW_HOME%\SaberTrials\cgamex86_64.dll" || goto copyfailed
call :stage "%~dp0SaberTrialsUI.x86_64.dll" "%ST_PREVIEW_HOME%\SaberTrials\uix86_64.dll" || goto copyfailed
call :stage "%ST_CLIENT%\stock\uix86_64.dll" "%~dp0stock\uix86_64.dll" || goto copyfailed
for %%D in (SDL2.dll OpenAL32.dll SaberTrialsDiscord.dll discord_partner_sdk.dll) do (
    if exist "%ST_CLIENT%\%%D" call :stage "%ST_CLIENT%\%%D" "%~dp0%%D" || goto copyfailed
)
if exist "%LOCALAPPDATA%\SaberTrialsPrivateWeatherAccounts\weather-forward-host.txt" goto privatepair
start "" /d "%ST_GAME%" "%~dp0SaberTrials.x86_64.exe" +set fs_basepath "%ST_GAME%" +set fs_homepath "%ST_PREVIEW_HOME%" +set fs_game SaberTrials +set com_unpackLibraries 0
exit /b %errorlevel%

:privatepair
start "" /d "%~dp0." "%~dp0Import-PrivateWeatherPlayer.exe" --play-forwarded "%ST_GAME%" "%ST_PREVIEW_HOME%"
exit /b %errorlevel%

:stage
if exist "%~2" (
    fc /b "%~1" "%~2" >nul 2>&1
    if not errorlevel 1 exit /b 0
)
copy /b /y "%~1" "%~2" >nul
exit /b %errorlevel%

:missingmod
echo This preview needs an installed Windows Full or Lite copy of Saber Trials.
pause
exit /b 1

:copyfailed
echo Close any running weather preview and extract the ZIP into a writable folder.
pause
exit /b 1
