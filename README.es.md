# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · [Italiano](README.it.md) · [Français](README.fr.md) · **Español**

R AppMarket te permite explorar e instalar todas las apps de cada repositorio configurado, desde una ventana, sin tener que escribir comandos `pkgman` en Terminal.

![R AppMarket](screenshot.png)

## Actualizaciones

Los paquetes instalados que tienen una versión más reciente en un repositorio se marcan con **actualización**, con ambas versiones bajo el nombre. **Mostrar: Actualizaciones** lista solo esos; el botón **Actualizar** de una fila actualiza ese paquete y **Actualizar todo** los actualiza todos con un solo `pkgman update`. Los repositorios se comprueban (`pkgman refresh`) al iniciar R AppMarket, y de nuevo con **Repositorios > Buscar actualizaciones**. Si el repositorio publica el registro de cambios del paquete (vea [Formato del repositorio](#formato-del-repositorio)), la descripción muestra las novedades desde la versión instalada.

Después de una actualización o una reversión, R AppMarket hace que los iconos del Escritorio del paquete apunten a donde está ahora la aplicación: un icono es un enlace a la ruta de la aplicación, y una actualización puede moverla o dejar que Tracker muestre el enlace antiguo como roto. Cada icono conserva su nombre y su lugar en el Escritorio.

## Seguridad

- **Repositorio firmado.** Antes de instalar o actualizar nada, R AppMarket descarga `SHA256SUMS` y `SHA256SUMS.sig` de cada repositorio de pkgman.rainygirl.com, comprueba la firma Ed25519 con la clave incluida en la aplicación y se asegura de que el índice de paquetes que usará pkgman sea el firmado (pkgman comprueba cada paquete que descarga con ese índice). Un archivo de paquete que R AppMarket descarga por sí mismo se compara directamente con la lista. Si algo no coincide, no se instala nada. El resultado aparece en la parte inferior de la ventana. La huella SHA-256 de la clave (de su forma DER) es

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  La aplicación acepta también una segunda clave, de reserva, que solo se usa si la primera se retira:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  Para comprobar un equipo a mano, descargue [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) y ejecute `sh verify-repo.sh`; muestra la misma huella.
- **Otros repositorios.** Los repositorios distintos de pkgman.rainygirl.com no están firmados con la clave de la aplicación, y algunos se alcanzan por http sin cifrar. Los incluidos de serie aparecen al final del menú **Repositorios** y ahí se pueden activar y desactivar. fatelk.com (http, sin firma) está desactivado salvo que ya estuviera registrado en pkgman. Desactivar un repositorio también lo quita de pkgman; los paquetes instalados desde él siguen instalados.
- **Cambios seguros.** Cada cambio se consulta primero a pkgman sin llevarlo a cabo. Si pkgman también eliminara paquetes que no pidió eliminar, bajara otros a versiones anteriores o tocara el paquete del sistema (`haiku`, `haiku_loader`, `haiku_x86`), R AppMarket se detiene y enumera esos cambios.
- **Volver atrás.** Haiku conserva los paquetes que reemplazó cada cambio (en `/boot/system/packages/administrative/state_*`). Si conservó una versión anterior de un paquete instalado, seleccione el paquete y pulse **Volver a &lt;versión&gt;**.
- **Historial.** **Archivo > Historial** muestra, de más reciente a más antiguo, cada instalación, actualización, desinstalación y vuelta atrás que hizo R AppMarket (guardadas en `~/config/settings/RAppMarket_history`, las 1000 últimas). Para una entrada, **Volver a antes de este cambio** instala de nuevo la versión que tenía el paquete antes de ese cambio, si el sistema conservó su archivo; si no, el botón aparece desactivado.
- **Revisión del sistema.** El paquete instala también `renku-doctor`, una revisión de los paquetes instalados en busca de lo que ya ha impedido arrancar algún equipo (un paquete activado que falta, dependencias sin cumplir, transacciones a medias, controladores antiguos que quedaron en `non-packaged`). Se ejecuta en silencio un minuto después de cada inicio de sesión y solo muestra una notificación si algo va mal; el último informe está en `~/config/settings/renku-doctor/last.txt`, y `echo off > ~/config/settings/renku-doctor/boot_check` lo desactiva. `renku-doctor --fix` ofrece mover (nunca borrar) los archivos non-packaged antiguos y las transacciones a medias a `~/renku-doctor-backup/`, con un `restore.sh` que los devuelve a su sitio; las rutas listadas en `~/config/settings/renku-doctor/keep` no se tocan. También avisa de una carga media imposible (un error del núcleo en equipos de un solo núcleo), de un reloj del sistema que va demasiado lento y de los dispositivos USB que ningún controlador toma (una webcam solo se indica; `usb:<vid>:<pid>` en el archivo keep silencia uno).
- **Comprobación del sistema.** **Archivo > Comprobación del sistema...** ejecuta `renku-doctor` en una ventana, en segundo plano, y lista lo que encuentra por gravedad (problemas, avisos, notas, omitidos, correctos), cada uno con la indicación del doctor; **Rápido** omite la lenta comprobación de dependencias. **Limpiar...** muestra primero lo que movería `renku-doctor --fix` (archivos non-packaged más antiguos, transacciones sobrantes, informes de fallos en el Escritorio), luego los mueve, sin borrar nunca, e indica dónde quedaron y qué `restore.sh` los devuelve. **Ignorar...** añade a `~/config/settings/renku-doctor/keep`, tras preguntar, un aviso que la lista keep admite (un archivo non-packaged, una transacción sobrante, `usb:<vid>:<pid>`).
- **Uso del disco.** **Archivo > Uso del disco...** muestra cada paquete instalado, de mayor a menor, con su archivo de paquete, los ajustes y la caché que guarda en `~/config` y cuándo se usó por última vez, además del espacio libre de cada volumen local (los volúmenes de red como R SMB no tienen un tamaño propio y no aparecen). Solo se cuentan las rutas de ajustes y caché que el propio código de la app escribe con seguridad (R AppMarket y las apps de RENKU; nada se deduce de un nombre); los datos que dejó una app desinstalada tienen su propia fila. "Último uso" dice de dónde sale: el puesto en la lista de aplicaciones recientes del sistema (un orden, sin hora), si no la última modificación de sus ajustes o caché, y si no la fecha del archivo del paquete. **Vaciar caché...** solo vacía las rutas de caché; **Borrar ajustes...** es un botón aparte con su propio aviso, y no actúa mientras la app se ejecuta. **Desinstalar...** pregunta antes y pasa por el mismo trabajo de pkgman y la misma comprobación del plan que la ventana principal. Los paquetes del sistema (`haiku`, `haiku_x86`, `haiku_*`) y el propio R AppMarket nunca se ofrecen para quitar.

## Selecciones

El menú **Selecciones** instala de una vez un conjunto de paquetes recomendados: **Usuarios coreanos** (método de entrada coreano, fuentes coreanas, R Chromium), **Desarrolladores** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python y más) y **Todo** (todas las aplicaciones y herramientas excepto los controladores de hardware). Las selecciones se definen en [bundles.txt](bundles.txt); cada paquete se busca en el repositorio de tu arquitectura; uno que falte vale si ya está instalado, si no se toma de otro repositorio configurado en pkgman, y solo se omite si ninguno lo tiene. Tus propias selecciones pueden ir en `~/config/settings/RAppMarket_bundles.txt`, con el mismo formato.

## Instalación

Disponible para **arm64**, **x86_64** y **x86** de 32 bits (híbrido gcc2).

1. Abre **Terminal**: haz clic en el menú de la pluma arriba a la derecha de la pantalla y luego en **Applications > Terminal**.
2. Añade el repositorio de tu arquitectura y luego instala (¿no sabes cuál es? `ls /system/packages/haiku-*.hpkg` te lo dice):

   En **arm64** o **x86_64**:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # o .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   En **x86** de 32 bits (híbrido gcc2), el paquete se llama `rappmarket_x86`:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. Si Terminal te hace una pregunta, escribe **y** y pulsa **Intro**.
4. Cuando termine, aparecerá un icono de **R AppMarket** en el Escritorio. Haz doble clic para explorar e instalar apps.

## Instalar con un solo comando

`install.sh` detecta la arquitectura, añade el repositorio adecuado (primero corrige el reloj si está mal, y en imágenes sin TLS usa HTTP) e instala R AppMarket. En Terminal:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

Indica nombres de paquetes para instalar esos, con el mismo nombre en cualquier arquitectura (en x86 de 32 bits se prueba antes el nombre con `_x86`):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

O una selección (`--list-bundles` muestra qué contiene cada una en esta máquina):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

Sin curl (las imágenes mínimas no lo tienen), descárgalo con openssl:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` muestra las opciones (`--with-webpositive`, `--with-system` para arm64, `--repo-only`, `--bundle`, `--list-bundles`).

## Formato del repositorio

R AppMarket construye la lista a partir del `packages.txt` de cada repositorio (un nombre de paquete por línea) y lee el resto de los archivos que descarga pkgman (`repo`, `repo.info`, `packages/`). Junto a ellos, un repositorio puede ofrecer, para cada paquete, dos archivos opcionales; si faltan, simplemente no se muestra nada:

- `changelogs/<paquete>.txt`: texto UTF-8 en bloques, cada uno empieza con una línea `== <versión>-<revisión>` seguida de lo que cambió en esa versión. Cuando un paquete instalado tiene una actualización, los bloques más recientes que la versión instalada (hasta la del repositorio) aparecen bajo su descripción. Una traducción puede ir al lado como `changelogs/<paquete>.<idioma>.txt` (`ko`, `ja`, `it`, `fr` o `es`) y se usa en su lugar en ese idioma. Desde la 1.2.4, un registro de cambios solo se muestra si el `SHA256SUMS` firmado del repositorio lo incluye (como `changelogs/<paquete>.txt` o `changelogs/<paquete>.<idioma>.txt`) con el sha256 del archivo descargado; un archivo que falta, no está en la lista o es distinto no muestra nada.

  ```
  == 1.2.0-1
  - Ventana de historial
  - Novedades de las actualizaciones

  == 1.1.0-1
  - Repositorio firmado
  ```

- `screenshots/<paquete>.png`: se muestra, reducida, en el panel a la izquierda de la descripción; un clic la abre a tamaño completo.

Ese panel muestra también el icono del paquete, su página web (la primera URL de su información; un clic la abre en el navegador) y sus tamaños instalado y de descarga.

`notice.txt` (desde la 1.2.6): un aviso breve del repositorio, como mucho 4 KiB de texto UTF-8 plano, que se muestra una vez en una alerta tras actualizar la lista (otra vez solo si su texto cambia). `notice.<idioma>.txt` se usa en su lugar en ese idioma. Como un registro de cambios, solo se muestra si el `SHA256SUMS` firmado lo incluye (como `notice.txt` o `notice.<idioma>.txt`) con el sha256 del archivo descargado; si no, no se muestra nada.

## Licencia

MIT.

## Aviso sobre el uso de IA

Partes de R AppMarket se desarrollaron con la ayuda de herramientas de programación con IA (Claude de Anthropic). Todo el código ha sido revisado y probado por el autor.
