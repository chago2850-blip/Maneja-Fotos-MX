<p align="center"><img src="recursos/logo/icono-256.png" width="128" alt="Logo de Maneja-Fotos-MX: un papel picado con el botón de reproducir"></p>

# Maneja-Fotos-MX

Pases de diapositivas con fotos, video, música y títulos, para Windows, macOS, Linux y Android.
Es software libre bajo la [GPL, versión 3 o posterior](LICENSE): sin cuentas, sin marcas de agua,
sin versiones de pago y sin topes de fotos, capas o duración.

> En desarrollo. La versión más reciente está en la [página de descargas](../../releases); esta lista describe el código actual, que puede ir más adelante.

## Qué hace

- Importa fotos (JPEG, PNG, WebP, HEIC, AVIF, GIF, TIFF, BMP), videos y música, también arrastrándolos a la ventana.
- Cada diapositiva puede llevar varias capas de foto, video y texto, con posición, escala, giro, perspectiva, recorte y opacidad.
- Color y luz, desenfoque, enfoque, viñeta, fondo verde transparente, bordes, sombras, formas, máscaras, grupos y 18 modos de fusión.
- Veinticinco títulos de cine listos para usar: aperturas, rótulos, frases, créditos que suben y cierres. Se ven en movimiento, con tu texto y tu foto, antes de ponerlos.
- Treinta y cuatro animaciones para que el texto entre y salga por letra, palabra o renglón, y quince efectos mientras se ve: neón, fuego, brillo, máquina de escribir, polvo, humo y más.
- Texto con degradado, metal, contorno, resplandor y recuadro, y video de 0.1× a 10× sin cambiar el tono del sonido.
- Quince plantillas (boda, fiesta, México lindo, ofrenda, viaje, cine, blanco y negro y más) que cambian el aspecto de todo el pase sin tocar tus fotos ni su orden, y lo ajustan a la canción.
- Cambios de foto al ritmo de la canción, que la app detecta sola.
- Estilos de diapositiva con un toque: fondo suave, marco, instantánea, círculo y cine.
- Capas de ajuste y títulos con datos automáticos de cada foto (nombre, fecha, número).
- Efectos de sonido propios y grabación de voz, con la música bajando sola mientras hablas.
- Video H.264 o AV1, con fila de exportaciones que se puede pausar mientras sigues editando.
- Fotos RAW de cámara y panorámicas que se recorren de orilla a orilla.
- Animación por claves con siete curvas de velocidad, y movimientos listos para usar.
- Treinta y cuatro transiciones de diseño propio: luz, 3D, papel y fiesta, con muestras en movimiento hechas con tus fotos. También puedes guardar las tuyas.
- Guarda el diseño de un pase como plantilla y tus estilos de diapositiva para usarlos en otros.
- Trayectorias curvas, desenfoque de movimiento y cámara lenta suave.
- Varias pistas de música, con forma de onda, volumen por puntos, y bajada automática cuando suena un video.
- Tu propia marca o logotipo, si quieres.
- Formatos horizontal, vertical, cuadrado y otros.
- Deshacer y rehacer, recuperación automática y búsqueda de archivos perdidos.
- Exporta imágenes, y respaldos en ZIP con las fotos, videos y música del pase para llevarlo a otro equipo.
- Presentación a pantalla completa, que puede esperar un clic y llevar botones a otra diapositiva o a una página web.
- Pase para el navegador: una carpeta que se abre en cualquier equipo, con sus esperas y botones.
- DVD en imagen ISO, NTSC o PAL, con un capítulo por diapositiva, y carpeta Blu-ray o AVCHD.
- Color de gama amplia (Display P3) y lectura de videos HDR, en HLG y PQ, con sus luces adaptadas a la pantalla.
- Trae fotos de enlaces compartidos y de tu propia nube por WebDAV (Nextcloud, ownCloud y otras), y sube ahí tus videos. En Android usa el selector y el menú para compartir del sistema.
- Abre la página de tu red social con el video a la mano para publicarlo. La app no pide ni guarda cuentas de esas redes.
- Exporta MP4 (H.264 y AAC) de 720p a 8K, hasta donde lo permita el equipo, a 24, 25, 30, 50 o 60 cuadros por segundo.

La vista previa y la exportación usan el mismo motor, así que el video sale como se ve en pantalla.

## Instalar

Descarga el archivo de tu sistema en la [página de descargas](../../releases).
Todavía no llevan firma de pago, por lo que el sistema mostrará una advertencia:

| Sistema | Archivo | Qué hacer |
|---|---|---|
| Windows 10 (1809) u 11 | `…-instalador.exe` o el ZIP portátil | En el aviso de SmartScreen: «Más información» y «Ejecutar de todas formas» |
| macOS 14.4 o posterior | `…-arm64.dmg` (Apple Silicon) o `…-x86_64.dmg` (Intel) | Intenta abrirla una vez y luego autorízala en Ajustes del Sistema › Privacidad y seguridad |
| Linux de 64 bits (Ubuntu 22.04 o equivalente) | `.AppImage` o `.deb` | Al AppImage hay que darle permiso de ejecución |
| Android 9 o posterior, ARM de 64 bits | `.apk` | Permite instalar apps desde el navegador o el gestor de archivos |

## Desde la terminal

```sh
maneja-fotos-mx --exportar video.mp4 --alto 1080 pase.mfmx   # exporta sin abrir la ventana
maneja-fotos-mx --autoprueba                                  # revisa que el motor funcione en este equipo
```

## Compilar

Se necesita CMake 3.24, Ninja, un compilador de C++20, NASM, Meson y Qt 6.9 o posterior
con los módulos *Qt Shader Tools* y *Qt Image Formats*.

```sh
paquetes/ffmpeg/construir.sh linux ffmpeg        # o macos; en Windows: paquetes\windows\ffmpeg.cmd ffmpeg
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/ruta/a/Qt -DMFMX_FFMPEG=$PWD/ffmpeg
cmake --build build
ctest --test-dir build
```

Los pasos exactos de cada sistema están en [`compilar.yml`](.github/workflows/compilar.yml).

| Carpeta | Contenido |
|---|---|
| `nucleo` | Proyecto, tiempo, animación y formato `.mfmx` |
| `medios` | Lectura, mezcla y codificación con FFmpeg |
| `render` | Composición, transiciones y exportación |
| `app` | Interfaz |
| `paquetes` | Instaladores de cada sistema |
| `pruebas` | Pruebas automáticas |

## Licencias

El código y el logo son GPL-3.0-or-later. Los componentes de terceros están en [`TERCEROS.md`](TERCEROS.md).
Los códecs H.264 y AAC pueden estar sujetos a patentes en algunos países; la GPL no las resuelve.
