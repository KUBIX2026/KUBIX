# Mouse PS/2 en KUBIX 9c06901, Nano 9K a 27 MHz

Ejecuta desde la carpeta rtl del clon de KUBIX:

```bash
make current
```

El comando simula el menú y abre GTKWave. En el árbol de test puedes explorar
firmware (flash SPI) y cores (instancias del SoC). Usa `make current GUI=0`
para omitir la ventana o `make wave-current` para abrir la última traza. Usa Zoom Full.
Usa sim_irq para el menú y [sim para el sistema completo](../sim_system/README.md).
Para ejecutar los seis casos usa `make -j2 sim_mouse_all GUI=0`. Cada caso genera
build/sim_mouse/<caso>/result.log y mouse.fst. Ejecuta de nuevo el caso tras
editar el firmware. Los objetivos wave reutilizan la última traza disponible.

| Caso | Simular | Ver | Comprobación |
|---|---|---|---|
| Menú | make current | make wave-current | ID 03, nueve paquetes, seis acciones |
| Mouse básico | make basic | make wave-basic | ID 00, tres bytes |
| Reinicio | make reset | make wave-reset | Segunda inicialización y movimiento |
| UART | make uart | make wave-uart | 57600 8N1, informes 80, 80, 08 |
| Pong | make pong | make wave-pong | Movimiento de paleta y pausa |
| Snake | make snake | make wave-snake | Giros y pausa |

Se requiere Bash, Make, Python 3 con Pillow, GNU binutils para RISC-V,
riscv64-unknown-elf-gcc, Verilator con --timing y g++ con corrutinas. GTKWave
solo se usa para abrir trazas. Se puede especificar MOUSE_VERILATOR, CROSS
(prefijo de herramientas con guion final), MOUSE_PYTHON y GTKWAVE.
El primer compilado de Verilator deja su registro en build/sim_mouse/compile.log.

El banco usa el SoC local, flash SPI simulada y un dispositivo PS/2 emulado.
Comprueba init, cmd, packets, buttons, irq, data_reads, queued y last_key.
Los casos de menú y juegos toman la ISR de ../firmware/PROGRAMS/main.c.
En esta revisión faltan games/spaceInvaders.h y la definición de IO_BUTTONS.
Solo para simular, program.py omite Space Invaders si falta la cabecera y
asigna IO_BUTTONS a NES_DATA. El teclado y NES permanecen en reposo.
Pong y Snake arrancan directamente y avanzan por eventos. El banco comprueba
su estado en RAM, sin evaluar el renderizado. UART usa su propio programa.
Las imágenes de build son exclusivamente de simulación.
