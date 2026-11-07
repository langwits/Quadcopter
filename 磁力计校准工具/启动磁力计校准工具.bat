@echo off
setlocal
set "APP=%~dp0app.py"

where pyw.exe >nul 2>nul
if errorlevel 1 goto try_pythonw
start "" pyw.exe -3 "%APP%"
goto done

:try_pythonw
where pythonw.exe >nul 2>nul
if errorlevel 1 goto try_py
start "" pythonw.exe "%APP%"
goto done

:try_py
where py.exe >nul 2>nul
if errorlevel 1 goto try_python
start "" py.exe -3 "%APP%"
goto done

:try_python
where python.exe >nul 2>nul
if errorlevel 1 goto no_python
start "" python.exe "%APP%"
goto done

:no_python
echo Python 3 was not found. Install Python 3.10 or newer.
pause

:done
endlocal
