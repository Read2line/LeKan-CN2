setlocal
set QGIS_INSTALL=%QGIS_BUILT%
rem QGIS_INSTALL=%OSGEO4W_ROOT%\apps\qgis-dev

copy /v /y %QGIS_INSTALL%\bin\*.dll "%REOS_INSTALL%\bin\"
xcopy /s /Y /D /I %QGIS_INSTALL%\plugins  "%REOS_INSTALL%\bin\qgisProvider"

rem Copy all OSGeo4W runtime DLLs (handles updated versioned DLLs like proj_9_*, libssl-3-x64, icu*, etc.)
copy /y "%OSGEO4W_ROOT%\bin\*.dll" "%REOS_INSTALL%\bin\"

rem Remove unused PDAL / point cloud plugins that cause DLL entry-point popups on startup
del /q "%REOS_INSTALL%\bin\libpdal_plugin_*.dll" 2>NUL
del /q "%REOS_INSTALL%\bin\qgisProvider\*pdal*.dll" "%REOS_INSTALL%\bin\qgisProvider\*ept*.dll" "%REOS_INSTALL%\bin\qgisProvider\*copc*.dll" "%REOS_INSTALL%\bin\qgisProvider\*vpc*.dll" 2>NUL

copy /v /y  %GMSH_BUILT%\lib\gmsh.dll "%REOS_INSTALL%\bin\gmsh.dll"
if exist %MDAL_ROOT%\lib\mdal.dll copy /v /y %MDAL_ROOT%\lib\mdal.dll "%REOS_INSTALL%\bin\mdal.dll"
if exist %MDAL_ROOT%\bin\mdal.dll copy /v /y %MDAL_ROOT%\bin\mdal.dll "%REOS_INSTALL%\bin\mdal.dll"
if not exist "%REOS_INSTALL%\bin\engines" mkdir "%REOS_INSTALL%\bin\engines"
if exist %MDAL_ROOT%\lib\mdal.dll copy /v /y %MDAL_ROOT%\lib\mdal.dll "%REOS_INSTALL%\bin\engines\mdal.dll"
if exist %MDAL_ROOT%\bin\mdal.dll copy /v /y %MDAL_ROOT%\bin\mdal.dll "%REOS_INSTALL%\bin\engines\mdal.dll"
if exist "%FORTRAN_COMPILER_PATH%\windows\redist\intel64_win\compiler\*.dll" copy /y "%FORTRAN_COMPILER_PATH%\windows\redist\intel64_win\compiler\*.dll" "%REOS_INSTALL%\bin\"
    
rem QGIS resources
robocopy %QGIS_INSTALL%\resources %REOS_INSTALL%\resources /E /S /NFL /NDL /NJH /NJS /nc /ns /np /Xd "%QGIS_INSTALL%\resources\opencl_programs" "%QGIS_INSTALL%\resources\server" "%QGIS_INSTALL%\resources\themes" "%QGIS_INSTALL%\resources\metadata-ISO" "%QGIS_INSTALL%\resources\data"

rem QGIS translation files
if exist %QGIS_INSTALL%\i18n\qgis_zh-Hans.qm copy /v /y %QGIS_INSTALL%\i18n\qgis_zh-Hans.qm %REOS_INSTALL%\i18n\qgis_zh_CN.qm

robocopy %REOS_SOURCE%\windows\apps %REOS_INSTALL%\apps /E /S /NFL /NDL /NJH /NJS /nc /ns /np
copy /v /y %REOS_SOURCE%\package\dem.qml %REOS_INSTALL%\resources\dem.qml

robocopy %OSGEO4W_ROOT%\apps\gdal\share\gdal %REOS_INSTALL%\share\gdal /E /S /NFL /NDL /NJH /NJS /nc /ns /np
robocopy %OSGEO4W_ROOT%\share\proj %REOS_INSTALL%\share\proj /E /S /Xf *.tif *.tiff /NFL /NDL /NJH /NJS /nc /ns /np

copy /v /y %REOS_SOURCE%\LICENSE_LEKAN.txt %REOS_INSTALL%\LICENSE_LEKAN.txt
endlocal