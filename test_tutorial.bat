@echo off
setlocal
cd /d %~dp0

call tools\xl6_toolchain_env.bat
if errorlevel 1 exit /b 1

python -X utf8 tools\check_learning_examples.py --track language --track stdlib --cc "%XL6_BOOTSTRAP_CC%"
if errorlevel 1 exit /b 1

if not exist build\test\tutorial mkdir build\test\tutorial

echo Checking tutorial examples...
for %%f in (release\win_x64\examples\tutorial\*.xl) do (
    echo CHECK %%~nxf
    release\win_x64\xl.exe check "%%f"
    if errorlevel 1 exit /b 1
)

echo Running pure tutorial examples...
for %%f in (
    01_entry_and_layout.xl
    02_variables_and_literals.xl
    03_operators.xl
    04_control_flow.xl
    05_functions.xl
    06_function_values_and_closures.xl
    07_containers.xl
    08_generics.xl
    12_errors_and_docs.xl
    13_modern_type_semantics.xl
) do (
    echo RUN %%f
    release\win_x64\xl.exe run "release\win_x64\examples\tutorial\%%f"
    if errorlevel 1 exit /b 1
)

echo Running tutorial examples with C host...
for %%f in (
    09_class_lifecycle.xl
    10_c_interop_and_native_class.xl
) do (
    echo RUN %%f
    release\win_x64\xl.exe run "release\win_x64\examples\tutorial\%%f" --link release\win_x64\examples\tutorial\host.c
    if errorlevel 1 exit /b 1
)

echo Verifying tutorial C export ABI...
release\win_x64\xl.exe cgen release\win_x64\examples\tutorial\11_export_to_c.xl --emit build\test\tutorial\11_export_to_c.c --emit-header build\test\tutorial\11_export_to_c.h
if errorlevel 1 exit /b 1

rem Use the generated C with the SDK and runtime that supplied its declarations.
"%XL6_BOOTSTRAP_CC%" -std=c11 -Wall -Wextra -Werror -Wno-unused-function -Ibuild\test\tutorial -Irelease\win_x64\include build\test\tutorial\11_export_to_c.c test\fixtures\example_projects\tutorial_generated_c_host.c release\win_x64\xl.dll -o build\test\tutorial\host_export.exe
if errorlevel 1 exit /b 1

set "PATH=%CD%\release\win_x64;%PATH%"
build\test\tutorial\host_export.exe
if errorlevel 1 exit /b 1

build\test\tutorial\host_export.exe
if errorlevel 1 exit /b 1

echo Tutorial examples ok.
exit /b 0
