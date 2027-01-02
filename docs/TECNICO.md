# Guía técnica

Derivado de [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp) (MIT), cuyo README está en
[README.tkdr.md](README.tkdr.md) y cuyas notas técnicas siguen en [NOTES.md](../NOTES.md).
Las rutas de esta guía parten de la raíz del repositorio.

**No hay datos del juego en este repositorio, ni debe haberlos**: ni ISO, ni ejecutable, ni el C
traducido (`build/gen/`), ni binarios compilados con él.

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
