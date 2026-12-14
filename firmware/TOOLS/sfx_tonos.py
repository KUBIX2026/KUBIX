#!/usr/bin/env python3
"""sfx_tonos.py: efectos cortos de 8 bits hechos con ondas cuadradas y ruido.

    python3 firmware/TOOLS/sfx_tonos.py firmware/PROGRAMS/ASSETS/SONIDOS

Escribe un WAV PCM de 16 bits, mono, 44 100 Hz por efecto (menu_mover.wav,
comer.wav, ...). Son las fuentes de los efectos que no salen de los WAV del
Equipo I; wav2sonidos.py los pasa a la frecuencia del I2S como a los demas.

Cada nota es una onda cuadrada de frecuencia f (o un barrido lineal f0 -> f1)
con envolvente de 2 ms de subida y caida lineal hasta 0, asi que el efecto
empieza y termina en silencio (sin chasquidos). El ruido es un LFSR de 15
bits como el del canal de ruido de la NES. Las armonicas de la cuadrada que
pasan de Fs/2 las quita el filtro de banda limitada de wav2sonidos.py.
"""
import math
import os
import struct
import sys
import wave

FE = 44100
AMP = 0.5        # pico antes de normalizar (wav2sonidos ajusta el pico final)


def nota(f0, ms, f1=None, amp=AMP, caida=True):
    """Cuadrada de f0 a f1 Hz (barrido lineal en frecuencia), ms milisegundos."""
    n = int(FE * ms / 1000)
    f1 = f0 if f1 is None else f1
    fase, out = 0.0, []
    sube = int(FE * 0.002)
    for k in range(n):
        f = f0 + (f1 - f0) * k / max(1, n - 1)
        fase += f / FE
        v = amp if (fase % 1.0) < 0.5 else -amp
        env = min(1.0, k / sube) if sube else 1.0
        if caida:
            env *= 1.0 - k / n
        out.append(v * env)
    return out


def seno(f, ms, amp=AMP):
    """Seno puro con subida y bajada de 5 ms (tono de prueba)."""
    n = int(FE * ms / 1000)
    r = int(FE * 0.005)
    return [amp * math.sin(2 * math.pi * f * k / FE) * min(1.0, k / r, (n - 1 - k) / r)
            for k in range(n)]


def silencio(ms):
    return [0.0] * int(FE * ms / 1000)


def ruido(ms, amp=AMP, periodo=4):
    """LFSR de 15 bits (taps 0 y 1); cambia de valor cada `periodo` muestras."""
    n = int(FE * ms / 1000)
    reg, out, v = 1, [], amp
    for k in range(n):
        if k % periodo == 0:
            bit = (reg ^ (reg >> 1)) & 1
            reg = (reg >> 1) | (bit << 14)
            v = amp if reg & 1 else -amp
        out.append(v * (1.0 - k / n) ** 2)
    return out


EFECTOS = {
    # prueba: La4 = 440 Hz durante 150 ms (para medir con el osciloscopio)
    "beep": lambda: seno(440, 150),
    # menu
    "menu_mover": lambda: nota(1047, 25),
    "menu_ok": lambda: nota(784, 35, caida=False) + nota(1175, 45),
    "menu_atras": lambda: nota(1175, 35, caida=False) + nota(784, 45),
    "pausa": lambda: nota(523, 50) + silencio(20) + nota(392, 60),
    # snake
    "comer": lambda: nota(600, 70, f1=1400),
    # pong
    "punto": lambda: nota(1568, 50, caida=False) + nota(2093, 90),
    # tetris
    "tetris_rotar": lambda: nota(1500, 15),
    "tetris_linea": lambda: nota(523, 45, caida=False) + nota(659, 45, caida=False) + nota(784, 60),
    "tetris_cuatro": lambda: (nota(523, 60, caida=False) + nota(659, 60, caida=False)
                              + nota(784, 60, caida=False) + nota(1047, 180)),
    # space invaders
    "explosion": lambda: ruido(180),
}


def escribir(ruta, x):
    with wave.open(ruta, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FE)
        w.writeframes(b"".join(struct.pack("<h", max(-32768, min(32767, int(round(v * 32767)))))
                               for v in x))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    carpeta = sys.argv[1]
    os.makedirs(carpeta, exist_ok=True)
    for nombre, fn in EFECTOS.items():
        x = fn()
        escribir(os.path.join(carpeta, nombre + ".wav"), x)
        print(f"  {nombre:14s} {1000 * len(x) / FE:6.1f} ms")


if __name__ == "__main__":
    main()
