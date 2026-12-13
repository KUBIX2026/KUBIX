# `cores/spiram/` — SPI-RAM como RAM del procesador

Controlador Quad-SPI para 4 memorias APS6404L-3SQR de 8 MB con selección por
SN74HCS138, del grupo SPI_RAM ([KUBIX2026/SPI_RAM](https://github.com/KUBIX2026/SPI_RAM)),
y el envoltorio que lo conecta al bus de memoria de la FemtoRV32. Se usa cuando
`SOC.v` se compila con `-DSPIRAM` (ver la sección 1.2 del README principal).

| Archivo | Origen | Qué es |
|---|---|---|
| `spiram_ctrl.v`, `acceso.v`, `decodificacion.v`, `direccionamiento.v`, `escritura.v`, `espera.v`, `inicializacion.v`, `lectura.v`, `pausa_cem.v`, `reloj.v`, `serial.v`, `vigilante_cem.v` | KUBIX2026/SPI_RAM, `rtl/`, commit 4311d36, **sin cambios** | El controlador, tal como salió de los diagramas de diseño y se probó en la Tang Nano 9K (47 rondas sin errores). |
| `sim/aps6404l_modelo.v`, `sim/sn74hcs138_modelo.v` | Igual, sin cambios | Modelos de simulación de las memorias y del decodificador; comprueban protocolo y tiempos. |
| `spiram_mem.v` | Nuevo | Envoltorio de bus: hace de la SPI-RAM la RAM del procesador. |
| `spiram_mem_TB.v` | Nuevo | Prueba de `spiram_mem` con los modelos. |

## `spiram_mem`

`spiram_ctrl` atiende una petición de una palabra (`cs`, `rd`, `wr`, `addr`,
`wdata`) y da `rbusy` / `wbusy`. El envoltorio la adapta a la CPU:

1. **Retiene la petición.** La CPU da `mem_rstrb` o `mem_wmask` un solo ciclo,
   y `spiram_ctrl` solo captura peticiones en su estado de reposo; durante la
   inicialización (unos 165 µs tras el reset) no las acepta. `spiram_mem`
   guarda la petición y la entrega un ciclo cuando `spiram_ctrl` está libre.
2. **Escrituras parciales.** `spiram_ctrl` escribe palabras de 32 bits. Un `sb`
   o `sh` se hace como lectura de la palabra, mezcla de los bytes de
   `mem_wmask` y escritura.
3. **Alinea la dirección a palabra.** La CPU recibe la palabra completa y toma
   el byte o la media palabra con `addr[1:0]`.

`busy` vale 1 desde el ciclo de la petición hasta que el dato está listo o la
escritura terminó, y va a `mem_rbusy` y a `mem_wbusy`. La CPU revisa
`mem_wbusy` en el mismo ciclo en que da `mem_wmask`, por eso `busy` incluye el
término combinacional `sel & |wmask`.

| Estado | Hace |
|---|---|
| `M_IDLE` | Espera una petición (`sel & (rstrb \| wmask)`); la guarda. |
| `M_RDY` | Espera a que `spiram_ctrl` esté libre (`rbusy = wbusy = 0`). |
| `M_GO` | Entrega la petición un ciclo (`cs = 1` y `rd` o `wr`). |
| `M_FIN` | Espera el fin de la trama. Si era la lectura de un `sb`/`sh`, mezcla y vuelve a `M_GO` para escribir; si no, vuelve a `M_IDLE`. |

## Pruebas (desde `rtl/`)

```bash
make sim_spiram_mem          # spiram_mem_TB: PASS: spiram_mem (...)
make sim_quark_flash_spiram  # SOC + flash + SPI-RAM con spiram_test.c: PASS: SOC + ...
```

`spiram_mem_TB` maneja el bus como la CPU (un ciclo de `rstrb` o `wmask` y
espera con `busy`) y compara con una memoria de referencia: peticiones durante
la inicialización, palabras en las 4 memorias, `sb` y `sh` en cada carril y
400 operaciones al azar. Una versión del envoltorio sin lectura-mezcla o sin la
espera de `M_RDY` hace fallar la prueba.

`sim_quark_flash_spiram` arranca el SOC desde el modelo de flash con
`firmware/PROGRAMS/spiram_test.c` (palabras, `sb`/`sh`/`lb`/`lh`, los extremos
`0x000000` y `0x3FFFFC`, y 300 niveles de recursión en la pila) y termina con
`PASS` si el programa informa `SPIRAM-RAM: PASS` y los modelos no vieron
violaciones. Con `+JUEGOS` corre `main.c` y deja la imagen del panel en
`panel_fondo.hex` y `panel_sprites.hex`.

Esperas medidas en simulación, en ciclos de 27 MHz: hasta 80 un `lw`, 63 un
`sw` y 141 un `sb` (lectura más escritura).
