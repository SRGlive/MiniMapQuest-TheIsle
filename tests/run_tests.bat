@echo off
rem Runs the automated tests for Mini Map Quest: The Isle Edition and shows the results.
cd /d "%~dp0"
if exist "..\MiniMapQuest_TheIsle.exe" (set APP=..\MiniMapQuest_TheIsle.exe) else (set APP=MiniMapQuest_TheIsle.exe)
"%APP%" --selftest "%~dp0results"
type "%~dp0results\selftest_core.txt"
type "%~dp0results\selftest_app.txt"
echo.
echo Exit code %ERRORLEVEL% (0 = all tests passed)
pause
