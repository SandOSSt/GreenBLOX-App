@echo off
setlocal

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo Visual Studio Installer was not found. Install Visual Studio Build Tools with the C++ workload.
  exit /b 1
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
  echo The Visual Studio C++ build tools are not installed.
  exit /b 1
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1

if not exist "%~dp0build" mkdir "%~dp0build"
if not exist "%~dp0build\luau" mkdir "%~dp0build\luau"
pushd "%~dp0"
(for /R "third_party\luau" %%F in (*.cpp) do @echo "%%F") > "build\luau_sources.rsp"
if errorlevel 1 (
  popd
  exit /b 1
)
cl /nologo /std:c++20 /utf-8 /O2 /MT /EHsc /W0 /D_CRT_SECURE_NO_WARNINGS /I"third_party\luau\VM\include" /I"third_party\luau\Compiler\include" /I"third_party\luau\Ast\include" /I"third_party\luau\Bytecode\include" /I"third_party\luau\Common\include" /c @build\luau_sources.rsp /Fo:build\luau\
if errorlevel 1 (
  popd
  exit /b 1
)
(for /R "build\luau" %%F in (*.obj) do @echo "%%F") > "build\luau_objects.rsp"
if errorlevel 1 (
  popd
  exit /b 1
)
lib /nologo /OUT:build\luau.lib @build\luau_objects.rsp
if errorlevel 1 (
  popd
  exit /b 1
)
cl /nologo /TC /std:c11 /O2 /MT /W4 /D_CRT_SECURE_NO_WARNINGS /I"..\greenblox launcher\release\Physics" /c "..\greenblox launcher\release\Physics\rbxphys.c" /Fo:build\
if errorlevel 1 (
  popd
  exit /b 1
)
cl /nologo /std:c++20 /utf-8 /O2 /MT /EHsc /W4 /external:W0 /external:I"third_party\luau\VM\include" /external:I"third_party\luau\Compiler\include" /external:I"third_party\luau\Ast\include" /external:I"third_party\luau\Bytecode\include" /external:I"third_party\luau\Common\include" /I"..\greenblox launcher\release\Physics" /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS main.cpp lua_runtime.cpp native_session_client.cpp build\luau.lib build\rbxphys.obj /Fe:build\GreenBloxNativeEngine.exe /Fo:build\ /link d3d11.lib d2d1.lib dwrite.lib dxgi.lib d3dcompiler.lib user32.lib gdi32.lib
set "BUILD_RESULT=%ERRORLEVEL%"
popd
exit /b %BUILD_RESULT%
