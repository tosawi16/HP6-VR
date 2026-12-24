@echo off
rem Makes release\HP6VR-<version>.zip for players: unpacked into the game's main folder it puts the whole mod into "pc", next to hp6.exe.
rem Only the files named here go in, never a file of the game, a log or a save. Run build.cmd first: it runs the tests.
setlocal
set V=v0.16
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
if exist ..\release rmdir /s /q ..\release
mkdir ..\release\pc ..\build\release 2>nul
rc /nologo /fo..\build\release\pictures.res pictures.rc || exit /b 1
cl /nologo /W3 /O2 /MT /LD /DHP6VR_VERSION=\"%V%\" hp6vr.cpp ..\build\release\pictures.res user32.lib /Fo..\build\release\ /Fe..\release\pc\d3d9.dll /link /IMPLIB:..\build\release\d3d9.lib || exit /b 1
for %%f in (dxvk\dxvk_d3d9.dll dxvk\LICENSE-DXVK.txt openvr\openvr_api.dll openvr\LICENSE-OpenVR.txt hp6vr_actions.json hp6vr_bindings_touch.json hp6vr_controls.png hp6vr_skip.png hp6vr_skip_potion.png HP6VR-README.txt) do copy /y ..\%%f ..\release\pc\ >nul || (echo missing: %%f& exit /b 1)
rem No test build and no path of this computer may get out.
findstr /m /i /c:"test-data" /c:"HP6VR-test" /c:"\Users\\" /c:"%USERNAME%" ..\release\pc\* && (echo not fit for release: the files above& exit /b 1)
tar -a -c -f ..\release\HP6VR-%V%.zip -C ..\release pc || exit /b 1
echo release\HP6VR-%V%.zip is ready
