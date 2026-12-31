# from https://gist.github.com/Guts/6303dc5eb941eb24be3e27609cd46985

$starter_path = Get-Location

md $env:OSGEO4W_ROOT

# Download installer if not exists
if (-Not (Test-Path "$env:OSGEO4W_ROOT\osgeo4w-setup.exe" -PathType leaf )) {
   Write-Host "= Start downloading the OSGeo4W installer"
   Invoke-WebRequest -Uri "https://download.osgeo.org/osgeo4w/v2/osgeo4w-setup.exe" -OutFile "$env:OSGEO4W_ROOT\osgeo4w-setup.exe"
   if (Test-Path "$env:OSGEO4W_ROOT\osgeo4w-setup.exe" -PathType leaf)
   {
       Write-Host "== Installer downloaded"
   }
   else
   {
       Write-Host "== Installer not downloaded"
   }
}
else
{ Write-Host "= OSGeo4W installer already exists. Let's use it!" -ForegroundColor Blue }

Set-Location $env:OSGEO4W_ROOT

$osgeo_root_install = Get-Location
# Install OSGEodep
Write-Host "=== Start installing OSGEO dependencies..."
Write-Host "=== Destination:"
$osgeo_root_install
Write-Host "================================================="

.\osgeo4w-setup.exe `
    --advanced `
    --arch x86_64 `
    --autoaccept `
    --delete-orphans `
    --local-package-dir "$env:APPDATA/OSGeo4W-Packages" `
    --menu-name "QGIS LTR" `
    --no-desktop `
    --packages "qgis-ltr,qgis-ltr-devel,qgis-ltr-deps,qt5-devel,qt5-tools,netcdf-devel,geos-devel,gdal-devel,proj-devel,sqlite3-devel,spatialite-devel,libspatialindex-devel,qwt-devel-qt5,qca-qt5-devel,qtkeychain-qt5-devel,qscintilla-qt5-devel,fcgi-devel,expat-devel,libzip-devel,gsl-devel,libiconv-devel" `
    --root $osgeo_root_install `
    --quiet-mode `
    --site "http://download.osgeo.org/osgeo4w/v2" `
    --upgrade-also `
| out-null

Write-Host "=== Finished installing OSGEO dependencies..."
ls $osgeo_root_install\apps
Test-Path "$osgeo_root_install\include\geos_c.h"
Test-Path "$osgeo_root_install\include\netcdf.h"
Test-Path "$osgeo_root_install\apps\Qt5\lib\cmake\Qt5\Qt5Config.cmake"

Set-Location $starter_path

