# R AppMarket

[English](README.md) · [한국어](README.ko.md) · [日本語](README.ja.md) · [Italiano](README.it.md) · [Français](README.fr.md) · **Español**

R AppMarket te permite explorar e instalar todas las apps de cada repositorio configurado, desde una ventana, sin tener que escribir comandos `pkgman` en Terminal.

![R AppMarket](screenshot.png)

## Actualizaciones

Los paquetes instalados que tienen una versión más reciente en un repositorio se marcan con **actualización**, con ambas versiones bajo el nombre. **Mostrar: Actualizaciones** lista solo esos; el botón **Actualizar** de una fila actualiza ese paquete y **Actualizar todo** los actualiza todos con un solo `pkgman update`. Los repositorios se comprueban (`pkgman refresh`) al iniciar R AppMarket, y de nuevo con **Repositorios > Buscar actualizaciones**.

## Seguridad

- **Repositorio firmado.** Antes de instalar o actualizar nada, R AppMarket descarga `SHA256SUMS` y `SHA256SUMS.sig` de cada repositorio de pkgman.rainygirl.com, comprueba la firma Ed25519 con la clave incluida en la aplicación y se asegura de que el índice de paquetes que usará pkgman sea el firmado (pkgman comprueba cada paquete que descarga con ese índice). Un archivo de paquete que R AppMarket descarga por sí mismo se compara directamente con la lista. Si algo no coincide, no se instala nada. El resultado aparece en la parte inferior de la ventana. La huella SHA-256 de la clave (de su forma DER) es

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  La aplicación acepta también una segunda clave, de reserva, que solo se usa si la primera se retira:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  Para comprobar un equipo a mano, descargue [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) y ejecute `sh verify-repo.sh`; muestra la misma huella.
- **Cambios seguros.** Cada cambio se consulta primero a pkgman sin llevarlo a cabo. Si pkgman también eliminara paquetes que no pidió eliminar, bajara otros a versiones anteriores o tocara el paquete del sistema (`haiku`, `haiku_loader`, `haiku_x86`), R AppMarket se detiene y enumera esos cambios.
- **Volver atrás.** Haiku conserva los paquetes que reemplazó cada cambio (en `/boot/system/packages/administrative/state_*`). Si conservó una versión anterior de un paquete instalado, seleccione el paquete y pulse **Volver a &lt;versión&gt;**.
- **Revisión del sistema.** El paquete instala también `renku-doctor`, una revisión de los paquetes instalados en busca de lo que ya ha impedido arrancar algún equipo (un paquete activado que falta, dependencias sin cumplir, transacciones a medias, controladores antiguos que quedaron en `non-packaged`). Se ejecuta en silencio un minuto después de cada inicio de sesión y solo muestra una notificación si algo va mal; el último informe está en `~/config/settings/renku-doctor/last.txt`, y `echo off > ~/config/settings/renku-doctor/boot_check` lo desactiva. `renku-doctor --fix` ofrece mover (nunca borrar) los archivos non-packaged antiguos y las transacciones a medias a `~/renku-doctor-backup/`, con un `restore.sh` que los devuelve a su sitio; las rutas listadas en `~/config/settings/renku-doctor/keep` no se tocan.

## Selecciones

El menú **Selecciones** instala de una vez un conjunto de paquetes recomendados: **Usuarios coreanos** (método de entrada coreano, fuentes coreanas, R Chromium), **Desarrolladores** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python y más) y **Todo** (todas las aplicaciones y herramientas excepto los controladores de hardware). Las selecciones se definen en [bundles.txt](bundles.txt); cada paquete se busca en el repositorio de tu arquitectura y lo que falta se omite. Tus propias selecciones pueden ir en `~/config/settings/RAppMarket_bundles.txt`, con el mismo formato.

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

## Licencia

MIT.

## Aviso sobre el uso de IA

Partes de R AppMarket se desarrollaron con la ayuda de herramientas de programación con IA (Claude de Anthropic). Todo el código ha sido revisado y probado por el autor.
