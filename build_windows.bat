@echo off
REM Builds the VST3 + standalone on Windows. Needs Visual Studio 2022 (Desktop C++) and CMake.
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
echo VST3 installed to C:\Program Files\Common Files\VST3 (run as administrator if the copy step fails)
