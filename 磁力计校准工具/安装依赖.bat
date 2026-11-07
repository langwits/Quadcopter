@echo off
setlocal
set "REQ=%~dp0requirements.txt"

where py.exe >nul 2>nul
if errorlevel 1 goto use_python
py.exe -3 -m pip install -r "%REQ%"
goto done

:use_python
python.exe -m pip install -r "%REQ%"

:done
echo.
echo Dependency installation finished.
pause
endlocal
