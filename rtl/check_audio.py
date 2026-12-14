#!/usr/bin/env python3
"""check_audio.py: revisa la salida de make sim_audio (Equipo I, audio I2S).

    python3 check_audio.py build/sim_audio ../firmware/PROGRAMS/include/i2s/sonidos.c

Lee sim_audio.log (lo que el firmware mando por la UART) e i2s_muestras.txt
(la muestra u8 de cada trama I2S que vio el banco) y comprueba:
  1. que audio_test.c termino con "audio_test: PASA";
  2. que el banco vio tramas I2S bien formadas a Fs = 27 MHz / (32 * 53);
  3. que SONIDO_beep aparece completo y en orden en la salida I2S: la cadena
     flash -> hal_sonido -> FIFO -> pines no pierde ni cambia muestras.
Sale con 1 si algo falla.
"""
import os
import re
import sys

FS_ESPERADA = 27_000_000 / (32 * 53)


def arreglo(fuente, nombre):
    m = re.search(r"SONIDO_%s\[\d+\][^{]*\{([^}]*)\}" % nombre, fuente)
    if not m:
        sys.exit(f"check_audio: no encuentro SONIDO_{nombre} en sonidos.c")
    return [int(v) for v in m.group(1).replace("\n", "").split(",") if v.strip()]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    carpeta, ruta_sonidos = sys.argv[1], sys.argv[2]
    log = open(os.path.join(carpeta, "sim_audio.log"), encoding="utf-8", errors="replace").read()
    salida = [int(l) for l in open(os.path.join(carpeta, "i2s_muestras.txt")) if l.strip()]
    beep = arreglo(open(ruta_sonidos, encoding="utf-8").read(), "beep")
    fallas = 0

    def revisar(que, ok, detalle=""):
        nonlocal fallas
        print(f"{'PASA ' if ok else 'FALLA'} {que}{(': ' + detalle) if detalle else ''}")
        fallas += 0 if ok else 1

    revisar("audio_test.c termino sin fallas", "audio_test: PASA" in log)
    m = re.search(r"semitramas mal formadas: (\d+)", log)
    revisar("tramas I2S bien formadas", bool(m) and m.group(1) == "0",
            f"{m.group(1) if m else '?'} mal formadas, {len(salida)} tramas")
    medidas = re.findall(r"periodo LRCLK.*Fs = ([0-9.]+) Hz", log)
    fs = float(medidas[-1]) if medidas else 0.0
    revisar("Fs medida", abs(fs - FS_ESPERADA) < 0.5, f"{fs:.1f} Hz (esperada {FS_ESPERADA:.1f})")

    # SONIDO_beep completo: busca la primera muestra distinta de silencio
    # y compara desde ahi.
    texto = ",".join(map(str, salida))
    patron = ",".join(map(str, beep))
    pos = texto.find(patron)
    revisar("SONIDO_beep sale completo por el I2S", pos >= 0,
            f"{len(beep)} muestras" + ("" if pos >= 0 else ", no aparece contiguo"))
    sys.exit(1 if fallas else 0)


if __name__ == "__main__":
    main()
