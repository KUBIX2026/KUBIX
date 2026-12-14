"""Genera solo en build una variante del firmware de la rama activa."""
import sys
from pathlib import Path

source = Path(sys.argv[1])
mode = sys.argv[2]
main = source.read_text()
# En 9c06901 faltan los assets de Space Invaders y el alias IO_BUTTONS.
if not (source.parent / "games/spaceInvaders.h").exists():
    start = main.index('#include "games/spaceInvaders.c"')
    end = main.index('#include "include/hub75.h"', start)
    main = main[:start] + 'static int si_get_score(void) { return 0; }\n' + main[end:]
    start = main.index('    [SPACE_INVADERS] = {si_init')
    end = main.index('    [PONG] =', start)
    main = main[:start] + '    [SPACE_INVADERS] = {0},\n' + main[end:]
print("#ifndef IO_BUTTONS\n#define IO_BUTTONS NES_DATA\n#endif")
if mode in ("pong", "snake"):
    # Conservar la ISR, la inicialización y la cola. Avanzar un paso por entrada.
    main = main[:main.index("  sonido_iniciar();", main.index("int main(void)"))]
    main += f'  {mode}_init(SINGLE);\n'
    if mode == "pong":
        main += "  while (serve_delay) pong_update();\n"
    main += """
  for (;;) {
    int key = key_pop();
    if (!key) continue;
    unsigned result;
"""
    if mode == "pong":
        main += """
    int status = pong_input(key);
    pong_update();
    result = (status == GAME_REQ_PAUSE ? 512 : 0) | paddle_y;
"""
    else:
        main += """
    int status = snake_input(key);
    if (status == GAME_OK) snake_step();
    result = ((status & 255) << 16) | (snake_body[0].x << 8) | snake_body[0].y;
"""
    main += """
    *(volatile unsigned *)0x1c00 = result;
  }
}
"""
print(main)
