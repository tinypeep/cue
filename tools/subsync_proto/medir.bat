@echo off
rem Cue 1.4.2 · medicao da sincronia de legendas no PC de verdade (fora do Cue, nada muda nele)
rem
rem   dois cliques                       : o Tears of Steel da pasta Downloads, com as legendas desta pasta
rem   arrastar um filme e a legenda certa dele (os dois juntos, em qualquer ordem) para cima deste
rem   arquivo: mede o seu filme
rem   arrastar so o filme: usa a legenda que vem dentro dele (MKV ou MP4 com legenda em texto)
rem
rem Rode logo depois de ligar o PC, ou com um filme que nao foi aberto hoje: a primeira leitura e a
rem que mostra o disco (HD ou SSD). Tudo vai para medicao-NOMEDOPC.txt nesta pasta.
setlocal
chcp 65001 >nul
cd /d "%~dp0"
set OUT=medicao-%COMPUTERNAME%.txt
if not exist libmpv-2.dll copy "%USERPROFILE%\OneDrive\Documentos\.tinypeep\cue 1.4.1\STORE\msix-layout\libmpv-2.dll" . >nul
if not exist libmpv-2.dll (echo Falta a libmpv-2.dll ao lado deste arquivo. & pause & exit /b 1)
echo ==== %DATE% %TIME% ^| %COMPUTERNAME% ^| %NUMBER_OF_PROCESSORS% threads >> %OUT%
powershell -NoProfile -Command "Get-PhysicalDisk | ForEach-Object { $_.FriendlyName + ' · ' + $_.MediaType }" >> %OUT% 2>nul

if "%~1"=="" goto tos
rem (a legenda e o arquivo .srt/.ass/.ssa/.vtt; o outro e o filme, venham na ordem que vierem)
set FILM=
set SUB=
for %%F in (%1 %2) do (
  if /i "%%~xF"==".srt" (set "SUB=%%~F") else if /i "%%~xF"==".ass" (set "SUB=%%~F") else if /i "%%~xF"==".ssa" (set "SUB=%%~F") else if /i "%%~xF"==".vtt" (set "SUB=%%~F") else (set "FILM=%%~F")
)
if not defined FILM (echo Arraste o filme, sozinho ou junto com a legenda. & pause & exit /b 1)
if defined SUB goto have_sub
rem (so o filme: a legenda de dentro dele, posta ao lado deste arquivo)
set "SUB=%~dp0legenda-de-dentro.srt"
if exist "%SUB%" del "%SUB%"
echo -- legenda de dentro do filme >> %OUT%
subsync_proto.exe "%FILM%" x --extract "%SUB%" >> %OUT% 2>&1
if not exist "%SUB%" (echo O filme nao tem legenda em texto dentro dele. & pause & exit /b 1)
call :run "seu filme: legenda de dentro atrasada 3 s de proposito (tem que dar -3)" "%FILM%" "%SUB%" --shift 3
call :run "seu filme: rapida, atrasada 3 s" "%FILM%" "%SUB%" --shift 3 --near 1800 --parts 2 --len 60 --tail
call :run "seu filme: 8x90, atrasada 3 s" "%FILM%" "%SUB%" --shift 3 --parts 8 --len 90
:have_sub
echo Filme: %FILM%
echo Legenda: %SUB%
echo -- arquivo: %FILM% ^| %SUB% >> %OUT%
call :run "seu filme: filme inteiro"                  "%FILM%" "%SUB%"
call :run "seu filme: rapida (2x60 a partir de 30 min + fim)" "%FILM%" "%SUB%" --near 1800 --parts 2 --len 60 --tail
call :run "seu filme: 4x90"                          "%FILM%" "%SUB%" --parts 4 --len 90
call :run "seu filme: 8x90"                          "%FILM%" "%SUB%" --parts 8 --len 90
call :run "seu filme: filme inteiro com cortes"      "%FILM%" "%SUB%" --cuts
call :run "seu filme: faixas embutidas"              "%FILM%" x --tracks
call :run "seu filme: contra a melhor faixa embutida" "%FILM%" "%SUB%" --ref auto --cuts
goto done

:tos
set FILM=%USERPROFILE%\Downloads\tears_of_steel_720p.mov
if not exist "%FILM%" (echo Nao achei %FILM% & pause & exit /b 1)
call :run "ToS: filme inteiro, legenda +2,5 s"        "%FILM%" legendas\atraso_p2_5.srt
call :run "ToS: 2x60, legenda +2,5 s"                 "%FILM%" legendas\atraso_p2_5.srt --parts 2 --len 60 --dur 734.17
call :run "ToS: rapida (2x60 + fim), +2,5 s"          "%FILM%" legendas\atraso_p2_5.srt --near 120 --parts 2 --len 60 --tail --dur 734.17
call :run "ToS: 4x90, x25/23,976 e -3,2 s"            "%FILM%" legendas\razao_25_23976_atraso_m3_2.srt --parts 4 --len 90 --dur 734.17
call :run "ToS: filme inteiro, dois cortes"           "%FILM%" legendas\corte_dois.srt --cuts
call :run "ToS: filme inteiro, legenda de outro episodio (tem que recusar)" "%FILM%" legendas\outro_episodio_1.srt

:done
echo. >> %OUT%
echo Pronto. Os numeros estao em %OUT%
pause
exit /b 0

:run
rem (o nome da medida, depois tudo o que vai para o programa, sem limite de partes)
echo -- %~1 >> %OUT%
echo %~1 ...
set "ARGS=%*"
call set "ARGS=%%ARGS:*%1=%%"
subsync_proto.exe %ARGS% >> %OUT% 2>&1
exit /b 0
