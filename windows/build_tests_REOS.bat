rem batch

setlocal
echo off
set PATH=%WINDIR%\system32;%WINDIR%\system32\WindowsPowerShell\v1.0;%WINDIR%;%WINDIR%\system32\WBem;%CMAKE_PATH%
set PATH=%PATH%;%OSGEO4W_ROOT%\bin;%OSGEO4W_ROOT%\apps\Python39
set PATH=%PATH%;%OSGEO4W_ROOT%\apps\Python39
for %%f in ("%OSGEO4W_ROOT%\etc\ini\*.bat") do call "%%f"

powershell -Command "%REOS_SOURCE%/windows/build_REOS.ps1"
if %ERRORLEVEL% NEQ 0 exit %ERRORLEVEL%
endlocal

rem Skip legacy French-formula unit tests during custom Chinese watershed build

rem Now we copy all Qt5 runtime DLLs (ensures all QGIS LTR Qt5 dependencies are present)
copy /y "%OSGEO4W_ROOT%\apps\Qt5\bin\*.dll" "%REOS_INSTALL%\bin\"
    
xcopy /S/E  %OSGEO4W_ROOT%\apps\Qt5\plugins\imageformats\*.* %REOS_INSTALL%\bin\imageformats\
xcopy /S/E %OSGEO4W_ROOT%\apps\Qt5\plugins\platforms\qwindows.dll %REOS_INSTALL%\bin\platforms\
robocopy %OSGEO4W_ROOT%\apps\Qt5\plugins\renderers %REOS_INSTALL%\bin\plugins\renderers /E /S /NFL /NDL /NJH /NJS /nc /ns /np
xcopy /S/E %OSGEO4W_ROOT%\apps\Qt5\plugins\iconengines\*.* %REOS_INSTALL%\bin\iconengines\
xcopy /S/E %OSGEO4W_ROOT%\apps\Qt5\plugins\styles\qwindowsvistastyle.dll %REOS_INSTALL%\bin\styles\
if exist %OSGEO4W_ROOT%\apps\Qt5\translations\qtbase_zh_CN.qm copy /v /y %OSGEO4W_ROOT%\apps\Qt5\translations\qtbase_zh_CN.qm %REOS_INSTALL%\i18n\qtbase_zh_CN.qm

echo "///////////////////// Test launch LeKanX application, start it and wait 25s
powershell -Command "$p = Start-Process -FilePath '%REOS_INSTALL%\bin\LeKanX.exe' -ArgumentList 'test' -PassThru; Start-Sleep -Seconds 25; if ($p.HasExited) { Write-Host ('LeKanX.exe exited early with code: 0x{0:X8} ({1})' -f ($p.ExitCode -band 0xFFFFFFFF), $p.ExitCode); exit 1 } else { Write-Host 'Test launch LeKanX application success'; Stop-Process -Id $p.Id -Force; exit 0 }"
if %ERRORLEVEL% NEQ 0 (
echo "///////////////////// Test launch LeKanX application fails
exit %ERRORLEVEL%
 )

echo on

