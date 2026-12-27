# Mortal Kombat: Unchained Recomped

*Mortal Kombat: Unchained* (PSP, ULUS-10102 v1.03) recompilado para correr nativo en Windows.
Derivado de [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp) (MIT), cuyo README está en
[docs/README.tkdr.md](docs/README.tkdr.md) y cuyas notas técnicas siguen en [NOTES.md](NOTES.md).

**No hay datos del juego en este repositorio, ni debe haberlos**: ni ISO, ni ejecutable, ni el C
traducido (`build/gen/`), ni binarios compilados con él.

## Jugar

Necesitas tu propio ISO del juego (USA, ULUS-10102 v1.03), Windows 10 u 11 de 64 bits y una gráfica con OpenGL 3.3.

1. Baja `MK-Unchained-Recomp-v…-windows-x64.zip` de [Releases](https://github.com/MatiasSeb/mk-u-recomped/releases/latest) y descomprímelo **entero** en una carpeta tuya.
2. Abre `MK Unchained.exe`. Si sale SmartScreen: *Más información > Ejecutar de todas formas* (no tiene firma digital).
3. **Elegir ISO...**, **INSTALAR** y **JUGAR**.

No hay que instalar nada más ni hace falta internet: el ZIP trae un compilador recortado y el juego se arma en tu PC, a
partir de tu disco, una sola vez. Las partidas quedan en `datos/`. Para actualizar, descomprime la versión nueva encima.

*English: you need your own ISO (USA, ULUS-10102 v1.03). Unzip the release, open `MK Unchained.exe`, choose the ISO, press
INSTALAR (builds the game on your PC, offline) and then JUGAR.*

## Compilar (Git Bash)

    tools/build_win.sh <ruta a PSP_GAME/SYSDIR/BOOT.BIN>   # la primera vez
    tools/build_win.sh                                      # después de cambiar código

Descarga SDL2 y FFmpeg, traduce el ejecutable, corre los tests y deja `build/native/mku.exe` y el launcher,
`build/native/MK Unchained.exe`. Requisitos en la cabecera del script.
`BOOT.BIN` se saca de tu propio ISO con 7-Zip u otro programa que abra imágenes ISO.

## Jugar desde el repositorio

Abre `build/native/MK Unchained.exe`. Busca el ISO en `game/` (aquí o en la carpeta de arriba) y comprueba que sea la versión correcta.
Tiene que quedarse en `build/native`; para abrirlo desde otro lugar, *Disco y ayuda > Crear en el escritorio* hace un acceso directo.

- Mientras se juega se oculta, y vuelve al cerrar el juego. Si el juego falla, muestra el final del registro (`run/jugar.log`).
- Las partidas quedan en `run/ms0/`, los respaldos en `run/respaldos/`, las texturas en `run/textures/ULUS10102/`.
- Imagen, sonido y controles se guardan en los mismos archivos que usa F1 dentro del juego (`run/ms0/tkdr-*.cfg`).
- El fondo y el logo se leen del ISO al abrir; no hay arte del juego en el repositorio. El ícono es propio (`launcher/icon.py`).

Sin launcher: `mku.exe build/gen/image.bin <juego.iso>`; usa `ms0/` del directorio actual.

## Preparar el ZIP

    tools/package_win.sh    # después de build_win.sh; deja dist/MK-Unchained-Recomp-v<VERSION>-windows-x64.zip

Lleva el launcher, el runtime ya compilado (`motor/lib`), el traductor, y clang y Python recortados. `launcher/instalar.py` hace
el resto en el PC del jugador. **Solo se publica ese ZIP**: `build/` y una carpeta ya instalada contienen código del juego. El
script se detiene si encuentra archivos del juego o rutas locales, y antes de comprimir prueba el compilador recortado.

## RecompLauncher

El ZIP trae `recomplauncher.json`, con el que [RecompLauncher](https://recomplauncher.com) pide el ISO, arma el juego, lo abre y
guarda sus ajustes (video y sonido, en `datos/ms0/tkdr-video.cfg`) y respalda las partidas. Usa dos modos sin ventana del launcher:

- `"MK Unchained.exe" --prepare --game=<iso>`: arma el juego. Imprime `progress <0-1> <texto>`, o `wrong-input game <motivo>`.
- `"MK Unchained.exe" --play --game=<iso>`: abre el juego y termina con su código de salida.

## Controles por defecto

| PSP | Teclado | Mando |
|---|---|---|
| Stick (caminar en Konquest; también sirve en menús y peleas) | I J K L | stick izquierdo |
| Cruceta (en Konquest: cámara, mapa e inventario) | flechas | cruceta |
| ✕ ○ □ △ | X C Z S | A B X Y |
| L / R | Q / W | LB / RB o gatillos |
| START / SELECT | Enter / Espacio | Start / Back |

## Qué cambia respecto de tkdr-recomp

- `runtime/coro.c`: los "procs" de Midway son corrutinas escritas a mano (0x089E0644-0x089E1210)
  que cambian de pila; eso no se puede traducir a C, así que cada proc corre en un fiber de
  Windows. `setjmp`/`longjmp` del juego cruzan fibers.
- `runtime/interp.c`: el juego genera código MIPS en RAM durante las peleas. Se interpreta.
- `runtime/win/`: capa de compatibilidad con Windows.
- HLE: dispositivo crudo `umd0:` (en sectores), `waitType` real en `sceKernelReferThreadStatus`
  (lo exige la librería de sonido 989snd).
- `sceDisplaySetFrameBuf` espera al siguiente vblank si ya hubo un cambio de buffer en el actual. Los menús
  y Konquest avanzan 1/60 s por cuadro sin esperar a nada; sin ese techo iban unas diez veces más rápido.
- Guardado: el juego no vuelve a consultar el diálogo tras cerrarlo, así que `InitStart` acepta uno
  ya cerrado; las partidas se escriben aparte y se renombran, y un fallo de disco se informa al juego.

`coro.c` solo existe para Windows; la versión web y las demás plataformas de tkdr-recomp no
sirven con este juego.

## Tests

`tests/` no necesita archivos del juego.

- `test_interp`: compara el intérprete con lo que genera `recomp/emit.py` para las mismas
  instrucciones, y con resultados escritos a mano. El generador falla si el emisor soporta una
  instrucción sin caso de prueba. La VFPU queda fuera: ambos lados usan `vfpu_exec`.
- `test_savedata`: guardar, cargar, sobrescribir, borrar y fallos de escritura, en una carpeta real.
- `test_input`: el stick analógico, con un mando virtual de SDL.
- `test_glr`: el renderer GPU al usar como textura lo que se acaba de dibujar (sombras). Necesita OpenGL 3.3.
- `test_launcher`: lectura del ISO (también dañado), ajustes viejos y nuevos, respaldos y restauración con fallos.
- `test_thread`: ningún otro hilo corre mientras el juego tiene las interrupciones apagadas.
- `test_coro`: yields anidados, muerte de procs (también desde el gancho previo del planificador), fugas de memoria, `longjmp` y usos inválidos.

`tools/debug/go.sh <nombre> <segundos> INPUT="..."` hace una corrida sin ventana con
capturas. Cada nombre usa su propia `ms0`, así que no toca las partidas del jugador (`run/ms0`).
Con `LIVE=.` la corrida además obedece a `python tools/debug/live.py run/<nombre> CROSS:0.15,:1 SUP:2`
(botones:segundos; `SUP`/`SDOWN`/`SLEFT`/`SRIGHT` son el stick) y deja una captura por argumento.
`LIVE` también funciona con ventana y GPU (`HIDDEN_WINDOW=1` para no mostrarla).

El launcher acepta `LAUNCHER_RUN=<carpeta>` para no tocar `run/`, y `LAUNCHER_SHOT="página,archivo.png[,AxB]"` para
dibujar una sección (0-5) en un PNG sin abrir ventana.

## Notas

Las peleas se limitan solas a 50 fps (20000 us por cuadro, cerca de 0x08865490). El juego se salta ese
limitador cuando la escala de tiempo (0x08D92EBC) vale 1.0, como en los menús y Konquest: ahí va a 60.
