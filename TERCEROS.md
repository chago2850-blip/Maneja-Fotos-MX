# Componentes de terceros

Maneja-Fotos-MX se publica bajo la GPL, versión 3 o posterior. Incluye o usa:

| Componente | Licencia | Origen |
|---|---|---|
| Qt 6 | LGPL-3.0 (algunos módulos, GPL-3.0) | https://code.qt.io |
| FFmpeg | GPL-3.0-or-later, por la configuración usada | https://github.com/FFmpeg/FFmpeg |
| x264 | GPL-2.0-or-later | https://code.videolan.org/videolan/x264 |
| miniaudio 0.11.26 | Dominio público o MIT-0 | https://github.com/mackron/miniaudio |
| Bricolage Grotesque, Figtree, Fraunces, Caveat, Anton, Pacifico, Playfair Display | SIL Open Font License 1.1 | https://github.com/google/fonts |

Las versiones exactas de FFmpeg y x264, y cómo se compilan, están en
[`paquetes/ffmpeg/construir.sh`](paquetes/ffmpeg/construir.sh). Nunca se usa `--enable-nonfree`.
La licencia de cada fuente está en [`recursos/fuentes`](recursos/fuentes).

El logo, los sombreadores y las transiciones se hicieron para este proyecto y tienen su misma licencia.
