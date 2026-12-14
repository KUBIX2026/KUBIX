# Simulación integrada de KUBIX

Desde `KUBIX/rtl` ejecuta uno de estos comandos. Se requiere Bash, GNU Make,
Python 3 con Pillow, GCC y binutils riscv64-unknown-elf con RV32I, Verilator
con soporte de --timing (probado con 5.051), g++ con C++20 y Yosys con ABC
para postsíntesis. Se requieren las cabeceras de zlib y LZ4 para las trazas FST.
En una sesión gráfica, GTKWave se abre al terminar cada prueba individual.
Usa `make sim GUI=0` para guardar la traza sin abrir el visor.

En el árbol SST de GTKWave despliega `system_tb`. La rama `firmware` muestra
el modelo de flash SPI que contiene el binario. La rama `cores` contiene
el SoC, con CPU, RAM, mouse0, nes0 y los demás periféricos. Selecciona una
instancia y agrega sus señales con Append. El árbol refleja instancias de
hardware. El código C se ejecuta en la CPU y sus variables locales no son
señales de Verilog. En postsíntesis pueden cambiar nombres internos.

Puedes definir SYS_VERILATOR, CROSS,
MOUSE_PYTHON, YOSYS y GTKWAVE al invocar make.

| Comando | Prueba |
|---|---|
| make sim | SoC RTL con Verilator |
| make sim_quark, make sim_quark_flash, make verilator, make sim_verilator | Misma prueba RTL con el procesador Quark |
| make sim_post_syn, make sim_post_syn_quark | Mismo banco sobre la netlist genérica de Yosys |
| make wave-system, make wave-post | Ejecuta la prueba correspondiente y abre GTKWave |
| make sim_audio | Prueba de audio I2S con salida UART y verificación de muestras |
| make sim_mouse_all GUI=0 | [Menú, juegos y UART con mouse](../sim_mouse/README.md) |

Make compila system.c con el arranque SPI y la biblioteca del proyecto, genera
flash.hex, prepara la imagen HUB75 y compila system.sv con el modelo de flash
y el SoC. La CPU a 27 MHz escribe el avance en RAM en 0x1C00. En GTKWave
usa Zoom Full y revisa stage, addr, rd, wr, rdata y wdata.

| stage alcanzado | Verificación del firmware |
|---|---|
| 1 | Arranque y lectura de retorno en BRAM |
| 2 | Inicio del mouse y envío a UART y pantalla |
| 3 | Prescaler I2C y NACK sin esclavo |
| 4 | Activación de I2S |
| 5 | Transferencia MAX7219 |
| 6 | Escritura de una fila blanca en la capa visible HUB75 |
| 7 y 8 | Botón B del NES y tecla J del teclado |
| 9 | Retorno de ambos controles por SIO maestro con salida conectada a entrada |
| 10 | Mouse ID 03, evento 0x80, un paquete y pendiente borrado al leer |

El banco comprueba también los bytes K y S, actividad de reloj I2C,
tramas y actividad de datos I2S, palabra MAX7219, barrido y píxel blanco
HUB75 y secuencia de comandos PS/2. Exige PASS SOC y termina con error
si hay discrepancias o si transcurren 90 ms simulados. Los archivos
result.log, compile.log y system.fst quedan en build/sim_system/rtl o post.

La postsíntesis conserva memorias, modela los buffers triestado y declara
el reloj SIO como salida en la netlist del maestro. No incluye retardos,
colocación ni enrutamiento de Gowin. El diagnóstico usa sondeo del mouse.
Para comprobar interrupciones con el menú usa make current. Estas pruebas
cubren casos concretos de integración y requieren validación adicional en placa.
