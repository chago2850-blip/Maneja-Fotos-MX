@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Compila FFmpeg con el compilador de Visual Studio desde MSYS2: ffmpeg.cmd <carpeta de instalacion>
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set MSYS2_PATH_TYPE=inherit
set CHERE_INVOKING=1
rem El Meson de MSYS2 confunde las opciones de cl, que empiezan con /, con rutas; se usa el de Windows.
python -m pip install --quiet meson ninja || exit /b 1
rem El link.exe de MSYS2 taparia al enlazador de Visual Studio.
C:\msys64\usr\bin\bash.exe -lc "pacman -S --noconfirm --needed make nasm diffutils pkgconf git && rm -f /usr/bin/link.exe && bash paquetes/ffmpeg/construir.sh windows $(cygpath -u '%~1')" || exit /b 1
