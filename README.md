# Mortal Kombat: Unchained Recomped

<a href="https://recomplauncher.com/game/mk-u-recomped"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Mortal Kombat: Unchained for PSP, statically recompiled to run natively on Windows, with its own launcher and up to 4x resolution (1920x1088). Unofficial.

**[Download](https://github.com/MatiasSeb/mk-u-recomped/releases/latest)** · [Español](#español) · [Report a problem](https://github.com/MatiasSeb/mk-u-recomped/issues/new/choose) · [Technical guide (Spanish)](https://github.com/MatiasSeb/mk-u-recomped/blob/main/docs/TECNICO.md)

**No game files here.** You need your own unmodified `.iso` of the USA version (ULUS-10102 v1.03). Other regions and compressed copies (`.cso`, `.chd`) won't work.

## How to play

You need 64-bit Windows 10 or 11 and a graphics card with OpenGL 3.3.

**With [RecompLauncher](https://recomplauncher.com/game/mk-u-recomped):** install it, pick your ISO and press Play.

**On its own:**

1. Download the ZIP from [Releases](https://github.com/MatiasSeb/mk-u-recomped/releases/latest) and unzip **everything** into a folder of yours.
2. Open `MK Unchained.exe`. If SmartScreen appears, choose *More info > Run anyway*: the program isn't signed.
3. Press **Elegir ISO...** (choose your ISO), **INSTALAR** (install) and **JUGAR** (play). The launcher is in Spanish.

The game is built on your PC from your own disc, once and offline. There is nothing else to install. Your saves are in the `datos` folder. To update, unzip the new version over the same folder and press **ACTUALIZAR**.

## Controls

All of them can be changed in the launcher.

| PSP | Keyboard | Gamepad |
|---|---|---|
| Analog stick (walk in Konquest; also menus and fights) | I J K L | left stick |
| D-pad (camera, map and inventory in Konquest) | arrows | D-pad |
| ✕ ○ □ △ | X C Z S | A B X Y |
| L / R | Q / W | LB / RB or triggers |
| START / SELECT | Enter / Space | Start / Back |

In the game: **F1** settings, **F11** fullscreen, **F2** FPS, **Esc** closes the game without asking.

## Good to know

- Fights run at 50 FPS, like the original. Menus and Konquest run at 60.
- Konquest hasn't been played from start to finish yet.
- PSP ad-hoc multiplayer and texture packs are untested.

## Español

Mortal Kombat: Unchained de PSP, recompilado para correr nativo en Windows, con launcher propio y hasta 4x de resolución (1920x1088). No es oficial.

**Aquí no hay archivos del juego.** Necesitas tu propio `.iso` sin modificar de la versión USA (ULUS-10102 v1.03). No sirven otras regiones ni copias comprimidas (`.cso`, `.chd`).

### Cómo jugar

Necesitas Windows 10 u 11 de 64 bits y una tarjeta gráfica con OpenGL 3.3.

**Con [RecompLauncher](https://recomplauncher.com/game/mk-u-recomped):** instálalo, elige tu ISO y aprieta Jugar.

**Por separado:**

1. Baja el ZIP de [Releases](https://github.com/MatiasSeb/mk-u-recomped/releases/latest) y descomprímelo **entero** en una carpeta tuya.
2. Abre `MK Unchained.exe`. Si sale SmartScreen, elige *Más información > Ejecutar de todas formas*: el programa no tiene firma digital.
3. Aprieta **Elegir ISO...**, **INSTALAR** y **JUGAR**.

El juego se arma en tu PC a partir de tu disco, una sola vez y sin internet. No hay que instalar nada más. Tus partidas quedan en la carpeta `datos`. Para actualizar, descomprime la versión nueva encima de la misma carpeta y aprieta **ACTUALIZAR**.

### Controles

Son los de la [tabla de arriba](#controls) y se cambian en el launcher. En el juego: **F1** ajustes, **F11** pantalla completa, **F2** FPS, **Esc** cierra el juego sin preguntar.

### Qué debes saber

- Las peleas van a 50 FPS, como en el original. Los menús y Konquest van a 60.
- Konquest todavía no se ha jugado de principio a fin.
- El multijugador ad-hoc de PSP y los packs de texturas no están probados.

## Credits and licenses

Based on [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp) by gasparegas. The code of this project is [MIT](https://github.com/MatiasSeb/mk-u-recomped/blob/main/LICENSE). Third-party code keeps its own license: FFmpeg and at3_standalone (LGPL 2.1), Dear ImGui (MIT), SDL2 (zlib) and stb (public domain). The ZIP also carries parts of LLVM and Python, with their licenses in `licencias`.

Mortal Kombat belongs to its owners. This project is not affiliated with them.
