Primera versión de prueba de Maneja-Fotos-MX: pases de diapositivas con fotos, video, música y títulos.
Es software libre (GPL-3.0-or-later), sin cuentas, sin marcas de agua, sin pagos y sin topes.

## ¿Qué archivo descargo?

| Tu equipo | Archivo |
|---|---|
| Windows 10 (1809) u 11 | el que termina en `-instalador.exe` (el `.zip` es portátil, sin instalar) |
| Mac con chip Apple, macOS 14.4 o posterior | el que termina en `-arm64.dmg` |
| Mac con chip Intel, macOS 14.4 o posterior | el que termina en `-x86_64.dmg` |
| Linux de 64 bits | `.deb` para Ubuntu y Debian; `.AppImage` para las demás |
| Android 9 o posterior | `.apk` |

## Tu sistema mostrará una advertencia

Los instaladores todavía no llevan una firma de pago.

- **Windows:** en el aviso de SmartScreen elige «Más información» y «Ejecutar de todas formas».
- **macOS:** intenta abrir la app una vez y luego autorízala en Ajustes del Sistema › Privacidad y seguridad.
- **Linux:** al AppImage hay que darle permiso de ejecución.
- **Android:** permite instalar apps desde tu navegador o gestor de archivos. Es una compilación de prueba:
  para pasar a otra versión quizá tengas que desinstalar esta, lo que borra los pases guardados dentro de la app.
  Antes de hacerlo, guarda un respaldo desde el menú.

## Qué se probó

Cada instalador de Windows, macOS y Linux se instaló en una máquina limpia, donde la app dibujó, exportó y revisó un pase.
En Android, la app se probó en un emulador. Falta probarla en teléfonos reales.
