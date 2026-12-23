# mku-recomp

*Mortal Kombat: Unchained* (PSP, ULUS-10102 v1.03) recompilado para correr nativo en Windows.
Derivado de [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp) (MIT), cuyo README está en
[docs/README.tkdr.md](docs/README.tkdr.md) y cuyas notas técnicas siguen en [NOTES.md](NOTES.md).

**No hay datos del juego en este repositorio, ni debe haberlos**: ni ISO, ni ejecutable, ni el C
traducido (`build/gen/`), ni binarios compilados con él.

## Compilar (Git Bash)

    tools/build_win.sh <ruta a PSP_GAME/SYSDIR/BOOT.BIN>   # la primera vez
    tools/build_win.sh                                      # después de cambiar código

Descarga SDL2 y FFmpeg, traduce el ejecutable, corre los tests y deja `build/native/mku.exe`.
Requisitos en la cabecera del script. Jugar: `mku.exe build/gen/image.bin <juego.iso>`;
las partidas quedan en `ms0/` del directorio actual. F1 abre los ajustes.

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
- `test_thread`: ningún otro hilo corre mientras el juego tiene las interrupciones apagadas.
- `test_coro`: yields anidados, muerte de procs (también desde el gancho previo del planificador), fugas de memoria, `longjmp` y usos inválidos.

`tools/debug/go.sh <nombre> <segundos> INPUT="..."` hace una corrida sin ventana con
capturas. Cada nombre usa su propia `ms0`, así que no toca las partidas del jugador (`run/ms0`).
Con `LIVE=.` la corrida además obedece a `python tools/debug/live.py run/<nombre> CROSS:0.15,:1 SUP:2`
(botones:segundos; `SUP`/`SDOWN`/`SLEFT`/`SRIGHT` son el stick) y deja una captura por argumento.
`LIVE` también funciona con ventana y GPU (`HIDDEN_WINDOW=1` para no mostrarla).

## Notas

Las peleas se limitan solas a 50 fps (20000 us por cuadro, cerca de 0x08865490). El juego se salta ese
limitador cuando la escala de tiempo (0x08D92EBC) vale 1.0, como en los menús y Konquest: ahí va a 60.
