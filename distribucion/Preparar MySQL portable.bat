@echo off
chcp 65001 >nul
title CARL-HES - Preparar MySQL portable
setlocal
set "ORIGEN=C:\Program Files\MySQL\MySQL Server 8.0"
set "DESTINO=%~dp0mysql"
if not exist "%ORIGEN%\bin\mysqld.exe" (
  echo No se encontro MySQL Server 8.0 en "%ORIGEN%".
  echo Ejecute este archivo en una computadora que tenga MySQL Server 8.0 instalado.
  pause
  exit /b 1
)
echo Copiando MySQL portable en "%DESTINO%" ...
mkdir "%DESTINO%\bin" 2>nul
mkdir "%DESTINO%\lib\plugin" 2>nul
copy /Y "%ORIGEN%\bin\mysqld.exe" "%DESTINO%\bin\" >nul
copy /Y "%ORIGEN%\bin\mysql.exe" "%DESTINO%\bin\" >nul
for %%F in ("%ORIGEN%\bin\*.dll") do (
  echo %%~nxF| findstr /I "debug mysqlrouter mysqlharness harness-library" >nul || copy /Y "%%F" "%DESTINO%\bin\" >nul
)
copy /Y "%~dp0php\msvcp140.dll" "%DESTINO%\bin\" >nul
copy /Y "%~dp0php\vcruntime140.dll" "%DESTINO%\bin\" >nul
copy /Y "%~dp0php\vcruntime140_1.dll" "%DESTINO%\bin\" >nul
xcopy /E /I /Y /Q "%ORIGEN%\share" "%DESTINO%\share" >nul
for %%F in ("%ORIGEN%\lib\plugin\*.dll") do copy /Y "%%F" "%DESTINO%\lib\plugin\" >nul
copy /Y "%~dp0..\base de datos\CARL-HES_base_de_datos.sql" "%DESTINO%\" >nul
echo.
echo Listo. Ahora abra CARL-HES con su acceso directo.
pause
