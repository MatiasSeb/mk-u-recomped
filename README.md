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

## Qué cambia respecto de tkdr-recomp

- `runtime/coro.c`: los "procs" de Midway son corrutinas escritas a mano (0x089E0644-0x089E1210)
  que cambian de pila; eso no se puede traducir a C, así que cada proc corre en un fiber de
  Windows. `setjmp`/`longjmp` del juego cruzan fibers.
- `runtime/interp.c`: el juego genera código MIPS en RAM durante las peleas. Se interpreta.
- `runtime/win/`: capa de compatibilidad con Windows.
- HLE: dispositivo crudo `umd0:` (en sectores), `waitType` real en `sceKernelReferThreadStatus`
  (lo exige la librería de sonido 989snd).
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
- `test_coro`: yields anidados, muerte de procs, fugas de memoria, `longjmp` y usos inválidos.

`tools/debug/go.sh <nombre> <segundos> INPUT="..."` hace una corrida sin ventana con
capturas. Cada nombre usa su propia `ms0`, así que no toca las partidas del jugador (`run/ms0`).

## Notas

El juego se limita solo a 50 fps (20000 us por cuadro, cerca de 0x08865490). El contador de
"display" muestra el doble porque llama a `sceDisplaySetFrameBuf` dos veces por cuadro.
