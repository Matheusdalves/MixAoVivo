@echo off
rem Gera C:\MixAoVivo\build\Instalador\MixAoVivo-Setup-<versao>.exe (app + instalador)
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
set CM="C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
%CM% -S "%~dp0.." -B "%~dp0..\build" -G Ninja -DCMAKE_BUILD_TYPE=Release || goto erro
%CM% --build "%~dp0..\build" || goto erro
echo.
echo PRONTO: %~dp0..\build\Instalador
explorer "%~dp0..\build\Instalador"
pause
exit /b 0
:erro
echo Deu erro na compilacao. Veja as mensagens acima.
pause
exit /b 1
