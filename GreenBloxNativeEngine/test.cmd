@echo off
setlocal

set "ENGINE_DIR=%~dp0"
set "TEST_RESULT=1"
set "TEST_OUTPUT="
set "TEST_OUTPUT_CREATED="
set "IN_TEST_DIR="
set "IN_ENGINE_DIR="

call "%ENGINE_DIR%build.cmd"
if errorlevel 1 goto cleanup

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo Visual Studio Installer was not found. Install Visual Studio Build Tools with the C++ workload.
  goto cleanup
)

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
  echo The Visual Studio C++ build tools are not installed.
  goto cleanup
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 goto cleanup

set "TEST_OUTPUT=%TEMP%\GreenBloxNativeEngineTests-%RANDOM%-%RANDOM%"
if exist "%TEST_OUTPUT%" (
  echo The isolated test output path already exists: "%TEST_OUTPUT%"
  goto cleanup
)
mkdir "%TEST_OUTPUT%"
if errorlevel 1 goto cleanup
set "TEST_OUTPUT_CREATED=1"

pushd "%TEST_OUTPUT%"
if errorlevel 1 goto cleanup
set "IN_TEST_DIR=1"

cl /nologo /TC /std:c11 /O2 /W4 /I"%ENGINE_DIR%..\greenblox launcher\release\Physics" /c "%ENGINE_DIR%..\greenblox launcher\release\Physics\rbxphys.c" /Fo:rbxphys_core.obj
if errorlevel 1 goto capture_failure
cl /nologo /TC /std:c11 /O2 /W4 /I"%ENGINE_DIR%..\greenblox launcher\release\Physics" /c "%ENGINE_DIR%..\greenblox launcher\release\Physics\test_physics.c" /Fo:rbxphys_tests.obj
if errorlevel 1 goto capture_failure
cl /nologo rbxphys_tests.obj rbxphys_core.obj /Fe:rbxphys_test.exe
if errorlevel 1 goto capture_failure
rbxphys_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\json_test.cpp" /Fe:json_test.exe
if errorlevel 1 goto capture_failure
json_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\native_session_client_test.cpp" /Fe:native_session_client_test.exe
if errorlevel 1 goto capture_failure
native_session_client_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\native_settings_test.cpp" /Fe:native_settings_test.exe
if errorlevel 1 goto capture_failure
native_settings_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\render_culling_test.cpp" /Fe:render_culling_test.exe
if errorlevel 1 goto capture_failure
render_culling_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\camera_collision_test.cpp" /Fe:camera_collision_test.exe
if errorlevel 1 goto capture_failure
camera_collision_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS /I"%ENGINE_DIR%..\greenblox launcher\release\Physics" "%ENGINE_DIR%tests\game_physics_test.cpp" rbxphys_core.obj /Fe:game_physics_test.exe
if errorlevel 1 goto capture_failure
game_physics_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\avatar_system_test.cpp" /Fe:avatar_system_test.exe
if errorlevel 1 goto capture_failure
avatar_system_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\gltf_parser_test.cpp" /Fe:gltf_parser_test.exe
if errorlevel 1 goto capture_failure
gltf_parser_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\stl_parser_test.cpp" /Fe:stl_parser_test.exe
if errorlevel 1 goto capture_failure
stl_parser_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\ply_parser_test.cpp" /Fe:ply_parser_test.exe
if errorlevel 1 goto capture_failure
ply_parser_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /EHsc /W4 /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%tests\model_collision_test.cpp" /Fe:model_collision_test.exe
if errorlevel 1 goto capture_failure
if defined GREENBLOX_NATIVE_MODEL_TEST_GLB (
  model_collision_test.exe "%GREENBLOX_NATIVE_MODEL_TEST_GLB%"
) else (
  model_collision_test.exe
)
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

cl /nologo /std:c++20 /utf-8 /O2 /MT /EHsc /W4 /external:W0 /external:I"%ENGINE_DIR%third_party\luau\VM\include" /external:I"%ENGINE_DIR%third_party\luau\Compiler\include" /external:I"%ENGINE_DIR%third_party\luau\Ast\include" /external:I"%ENGINE_DIR%third_party\luau\Bytecode\include" /external:I"%ENGINE_DIR%third_party\luau\Common\include" /D_CRT_SECURE_NO_WARNINGS "%ENGINE_DIR%lua_runtime.cpp" "%ENGINE_DIR%tests\lua_runtime_test.cpp" "%ENGINE_DIR%build\luau.lib" /Fe:lua_runtime_test.exe
if errorlevel 1 goto capture_failure
lua_runtime_test.exe
set "TEST_RESULT=%ERRORLEVEL%"
if not "%TEST_RESULT%"=="0" goto cleanup

popd
set "IN_TEST_DIR="
pushd "%ENGINE_DIR%"
if errorlevel 1 goto cleanup
set "IN_ENGINE_DIR=1"
powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1
set "TEST_RESULT=%ERRORLEVEL%"
goto cleanup

:capture_failure
set "TEST_RESULT=%ERRORLEVEL%"

:cleanup
if defined IN_TEST_DIR popd
if defined IN_ENGINE_DIR popd
if defined TEST_OUTPUT_CREATED if exist "%TEST_OUTPUT%" rmdir /s /q "%TEST_OUTPUT%"
if defined TEST_OUTPUT_CREATED if exist "%TEST_OUTPUT%" (
  echo Could not remove isolated test output: "%TEST_OUTPUT%"
  set "TEST_RESULT=1"
)
exit /b %TEST_RESULT%
