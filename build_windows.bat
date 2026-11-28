@echo off
rem Needs: Visual Studio 2022 or newer ("Desktop development with C++"), CMake, Git
cd /d "%~dp0"
cmake -B build || goto fail
cmake --build build --config Release --parallel || goto fail
echo.
echo DONE. Your plugin is in:
echo   build\DKCAutoKey_artefacts\Release\VST3\
echo Copy "DKC Lab Auto Key.vst3" to C:\Program Files\Common Files\VST3
pause
exit /b 0
:fail
echo.
echo Build failed. Copy the error text above and send it back.
pause
exit /b 1
