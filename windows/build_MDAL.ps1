$starter_path = Get-Location

$OSGEO_DIR=$env:OSGEO4W_ROOT
$MDAL_DIR=$env:MDAL_ROOT

Write-Host "============================= dependencies directory:"
Write-Host "=== OSGEO:"
$OSGEO_DIR
ls $OSGEO_DIR

$mdal_source=Join-Path $starter_path MDAL

md MDAL_building
cd MDAL_building

Write-Host "============================= MDAL will be installed in the following folder:"
$MDAL_DIR
md $MDAL_DIR

Write-Host "===================================== Current PATH:"
$env:Path

cmake   -S $mdal_source `
		-B . `
        -D CMAKE_PREFIX_PATH="$OSGEO_DIR" `
        -D GDAL_INCLUDE_DIR="$OSGEO_DIR/include" `
        -D GDAL_LIBRARY="$OSGEO_DIR/lib/gdal_i.lib" `
        -D BUILD_EXTERNAL_DRIVERS=FALSE `
        -D BUILD_PLY=TRUE `
        -D BUILD_SHARED=TRUE `
        -D BUILD_STATIC=FALSE `
        -D BUILD_TESTING=FALSE `
        -D BUILD_TOOLS=FALSE `
        -D CMAKE_BUILD_TYPE:STRING=Release `
        -D CMAKE_INSTALL_PREFIX=$MDAL_DIR `
        -D ENABLE_COVERAGE:BOOL=FALSE `
        -D ENABLE_TESTS=FALSE `
        -D INSTALL_GTEST=FALSE `
        -D WITH_GDAL=TRUE `
        -D WITH_HDF5=TRUE `
        -D WITH_NETCDF=TRUE `
        -D WITH_SQLITE3=TRUE `
        -D WITH_XML=TRUE

if ($LastExitCode -ne 0) { exit $LastExitCode }

cmake --build .  --config Release --parallel
if ($LastExitCode -ne 0) { exit $LastExitCode }

cmake --install . --config Release
if ($LastExitCode -ne 0) { exit $LastExitCode }

New-Item -ItemType Directory -Force -Path "$MDAL_DIR\lib" | Out-Null
if (Test-Path '.\mdal\Release\mdal.lib') { Copy-Item '.\mdal\Release\mdal.lib' "$MDAL_DIR\lib\mdal.lib" -Force }
if (Test-Path '.\mdal\Release\mdal.dll') { Copy-Item '.\mdal\Release\mdal.dll' "$MDAL_DIR\lib\mdal.dll" -Force }
if (Test-Path "$MDAL_DIR\bin\mdal.dll") { Copy-Item "$MDAL_DIR\bin\mdal.dll" "$MDAL_DIR\lib\mdal.dll" -Force }

cd ..

Remove-Item MDAL_building -Recurse -Force

