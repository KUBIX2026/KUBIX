#ifndef SOUND_H
#define SOUND_H

/* Sonidos de los juegos sobre perip_i2s (el periferico del equipo de audio,
 * RTL/DEVICES/i2s, sin cambios). Nada bloquea: sound_play() solo anota el
 * efecto y sound_service() llena la FIFO desde el lazo principal.
 *
 * En una FPGA sin NRV_IO_I2S las escrituras no van a ningun lado. */

#include "../../LIBFEMTORV32/femtorv32.h"
#include <stdint.h>

/* Registros de perip_i2s (include/i2s/i2s.h) */
#include "i2s/i2s.h"
#define SND_CONTROL I2S_CONTROL
#define SND_STATUS I2S_STATUS
#define SND_DATA I2S_DATA
#define SND_CLKDIV I2S_CLKDIV

#define SND_FS 8000      /* muestras por segundo */
#define SND_TARGET 768   /* nivel de FIFO que se intenta mantener (96 ms) */
#define SND_BURST 64     /* muestras como maximo por llamada */
#define SND_VOL 48       /* amplitud de la onda cuadrada (0..127) */

typedef struct {
  uint16_t hz; /* 0 = silencio */
  uint16_t ms; /* 0 = fin del efecto */
} SndNote;

enum {
  SFX_MOVE,
  SFX_OK,
  SFX_BACK,
  SFX_PAUSE,
  SFX_OVER,
  SFX_POINT,
  SFX_HIT,
  SFX_WALL,
  SFX_LOST,
  SFX_LEVEL,
  SFX_SHOOT,
  SFX_LINE,
  SFX_CRASH,
  SFX_ENGINE,
  SFX_FINISH,
  SFX_START,
  SFX_COUNT
};

static const SndNote snd_move[] = {{660, 25}, {0, 0}};
static const SndNote snd_ok[] = {{660, 40}, {990, 60}, {0, 0}};
static const SndNote snd_back[] = {{660, 40}, {440, 60}, {0, 0}};
static const SndNote snd_pause[] = {{523, 60}, {0, 30}, {523, 60}, {0, 0}};
static const SndNote snd_over[] = {{440, 130}, {349, 130}, {262, 130},
                                   {196, 260}, {0, 0}};
static const SndNote snd_point[] = {{988, 45}, {1319, 70}, {0, 0}};
static const SndNote snd_hit[] = {{880, 35}, {0, 0}};
static const SndNote snd_wall[] = {{330, 25}, {0, 0}};
static const SndNote snd_lost[] = {{220, 90}, {165, 90}, {110, 140}, {0, 0}};
static const SndNote snd_level[] = {{523, 70}, {659, 70}, {784, 70},
                                    {1047, 120}, {0, 0}};
static const SndNote snd_shoot[] = {{1500, 20}, {1100, 20}, {800, 20}, {0, 0}};
static const SndNote snd_line[] = {{784, 60}, {988, 60}, {1175, 100}, {0, 0}};
static const SndNote snd_crash[] = {{150, 40}, {90, 40}, {170, 40},
                                    {70, 120}, {0, 0}};
static const SndNote snd_engine[] = {{95, 30}, {0, 0}};
static const SndNote snd_finish[] = {{659, 100}, {784, 100}, {988, 100},
                                     {1319, 300}, {0, 0}};
static const SndNote snd_start[] = {{262, 90}, {392, 90}, {523, 160}, {0, 0}};

static const SndNote *const snd_table[SFX_COUNT] = {
    snd_move, snd_ok,    snd_back,  snd_pause, snd_over,   snd_point,
    snd_hit,  snd_wall,  snd_lost,  snd_level, snd_shoot,  snd_line,
    snd_crash, snd_engine, snd_finish, snd_start};

/* Un efecto no corta a otro de prioridad mayor. */
static const uint8_t snd_priority[SFX_COUNT] = {1, 2, 2, 3, 5, 3, 2, 1,
                                                4, 4, 1, 3, 4, 0, 5, 3};

static struct {
  const SndNote *note;
  uint32_t left;  /* muestras que faltan de la nota */
  uint16_t phase;
  uint16_t step;
  uint8_t priority;
} snd;

static void snd_load_note(void) {
  if (snd.note->ms == 0) {
    snd.note = 0;
    return;
  }
  snd.left = (uint32_t)snd.note->ms * (SND_FS / 1000);
  snd.step = (uint16_t)(((uint32_t)snd.note->hz << 16) / SND_FS);
  snd.phase = 0;
}

static void sound_init(void) {
  uint32_t mhz = FEMTORV32_FREQ;
  SND_CONTROL = 0;
  SND_CLKDIV = (mhz * 1000000u + 16u * SND_FS) / (32u * SND_FS);
  SND_CONTROL = 6; /* FLUSH | CLR_ERR */
  SND_CONTROL = 1; /* EN */
}

static void sound_play(int id) {
  if (id < 0 || id >= SFX_COUNT)
    return;
  if (snd.note && snd_priority[id] < snd.priority)
    return;
  snd.note = snd_table[id];
  snd.priority = snd_priority[id];
  snd_load_note();
}

/* Llamar en cada vuelta del lazo principal y antes de dibujos largos. */
static void sound_service(void) {
  if (!snd.note)
    return;
  uint32_t level = SND_STATUS & 0x7FFu;
  for (int n = 0; n < SND_BURST && level < SND_TARGET && snd.note; n++) {
    uint32_t sample = 128;
    if (snd.step) {
      sample = (snd.phase & 0x8000u) ? 128 + SND_VOL : 128 - SND_VOL;
      snd.phase = (uint16_t)(snd.phase + snd.step);
    }
    SND_DATA = sample;
    level++;
    if (--snd.left == 0) {
      snd.note++;
      snd_load_note();
    }
  }
}

#endif
