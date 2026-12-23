@echo off
rem Builds d3d9.dll (x86), runs hooktest without and with DXVK, and only then copies both DLLs into the game copy's pc folder.
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
del /q ..\build\HP6VR.log ..\build\HP6VR-crash.txt ..\build\dxvk_d3d9.dll 2>nul
rc /nologo /fo..\build\pictures.res pictures.rc || exit /b 1
rem HP6VR_TEST lets a test program play the game; leave it out of a release.
cl /nologo /W3 /O2 /MT /LD /DHP6VR_TEST hp6vr.cpp ..\build\pictures.res user32.lib /Fo..\build\ /Fe..\build\d3d9.dll || exit /b 1
cl /nologo /W3 /O2 /MT hooktest.cpp ..\build\pictures.res user32.lib advapi32.lib dinput8.lib /Fo..\build\ /Fe..\build\hooktest.exe || exit /b 1
..\build\hooktest.exe || exit /b 1
del /q ..\build\HP6VR.log ..\build\HP6VR-crash.txt
copy /y ..\dxvk\dxvk_d3d9.dll ..\build\ >nul || exit /b 1
..\build\hooktest.exe dxvk || exit /b 1
if not exist ..\..\pc echo tests ok, no game copy to install into& exit /b 0
copy /y ..\dxvk\dxvk_d3d9.dll ..\..\pc\ || exit /b 1
for %%f in (json png) do copy /y ..\hp6vr_*.%%f ..\..\pc\ >nul || exit /b 1
copy /y ..\build\d3d9.dll ..\..\pc\d3d9.dll
