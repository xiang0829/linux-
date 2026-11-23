@echo off
rem ---------------------------------------------------------------
rem interleave.bat : print two text files line by line, alternately
rem usage: interleave.bat file1.txt file2.txt
rem method: open file2 on handle 4, stream file1 with for /f, and
rem         pull one line from file2 with set /p on every iteration.
rem         No temporary file is created.
rem note: set /p treats CR as the line terminator, so file2 must use
rem       CRLF (the normal Windows text format).
rem ---------------------------------------------------------------
setlocal EnableDelayedExpansion
4<"%~2" call :zip "%~1"
exit /b 0

:zip
for /f "usebackq delims=" %%a in ("%~1") do (
    echo(%%a
    set "b="
    set /p "b=" <&4
    if defined b echo(!b!
)

:tail2
rem file1 is exhausted: append the rest of file2 unchanged
set "b="
set /p "b=" <&4
if not defined b exit /b 0
echo(!b!
goto :tail2
