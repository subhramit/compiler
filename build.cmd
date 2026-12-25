@echo off
setlocal
rem Build the C implementation and assemble the runtime without Python or make.
set "ROOT=%~dp0"
set "ROOT=%ROOT:\=/%"
set "TOOL=%~1"
if not defined TOOL if defined CC set "TOOL=%CC%"
if not defined TOOL if exist "%ROOT%build/toolchain/ziglang/zig.exe" set "TOOL=%ROOT%build/toolchain/ziglang/zig.exe"
if not defined TOOL set "TOOL=gcc"
set "SUBCOMMAND="
for %%I in ("%TOOL%") do if /i "%%~nI"=="zig" set "SUBCOMMAND=cc"
set "TOOL_C=%TOOL:\=/%"
if not defined CFLAGS set "CFLAGS=-std=c11 -O2 -Wall -Wextra"
if not exist "%ROOT%build" mkdir "%ROOT%build"
if errorlevel 1 exit /b 1
set "SOURCE_LIST=%ROOT%build/compiler-sources.rsp"
> "%SOURCE_LIST%" echo "%ROOT%driver.c"
for /r "%ROOT%src" %%F in (*.c) do if exist "%%~fF" (
    set "SOURCE=%%~fF"
    call :append_source
)
"%TOOL%" %SUBCOMMAND% -c -x assembler-with-cpp "%ROOT%src/runtime/runtime.S" -o "%ROOT%build/runtime.o"
if errorlevel 1 exit /b 1
"%TOOL%" %SUBCOMMAND% %CFLAGS% "-DCOMPILER_ROOT=\"%ROOT%\"" "-DDEFAULT_CC=\"%TOOL_C%\"" "-DDEFAULT_RUNTIME=\"%ROOT%build/runtime.o\"" "@%SOURCE_LIST%" -lm -o "%ROOT%build/compiler.exe"
if errorlevel 1 exit /b 1
echo Built "%ROOT%build/compiler.exe"
echo Runtime: "%ROOT%build/runtime.o"
exit /b 0

:append_source
rem Keep filenames out of CALL's second expansion pass (literal percent signs).
>> "%SOURCE_LIST%" echo "%SOURCE:\=/%"
exit /b 0
