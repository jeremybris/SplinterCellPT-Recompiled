@echo off
rem Configures the build. Library sources already in out\deps (the versions sdk\cmake\XbeRecomp.cmake names) are used from there
rem instead of being downloaded again.
setlocal enabledelayedexpansion
call "%~dp0env.bat" || exit /b 1
cd /d "%~dp0.."
set "ARGS="
rem answers to SDL's compiler checks from an earlier build with the same compiler and SDL version: saves minutes
if exist out\deps\checks.cmake set "ARGS=-C out\deps\checks.cmake"
for %%d in (zydis tomlplusplus imgui sdl3 vulkan_headers dxc) do if exist "%~dp0..\out\deps\%%d" set "ARGS=!ARGS! -DFETCHCONTENT_SOURCE_DIR_%%d=%~dp0..\out\deps\%%d"
rem CMake wants the names in capitals
for %%u in (ZYDIS TOMLPLUSPLUS IMGUI SDL3 VULKAN_HEADERS DXC) do set "ARGS=!ARGS:SOURCE_DIR_%%u=SOURCE_DIR_%%u!"
cmake --preset release !ARGS!
