//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/*
 * synth.h - moteur de synthese sonore pour ESP32forth VSC v1.0.5
 * Module optionnel, vocabulaire Forth : synth
 *
 * Le noyau l'inclut s'il est present dans src/. Pour compiler un noyau
 * sans synthe, il suffit de le renommer ou de le retirer.
 *
 * Sortie : DAC I2S PCM5100 / PCM5101 / PCM5102 (Philips, 32 bits, stereo)
 *
 * Le son est calcule par une tache FreeRTOS sur le coeur 0. Forth tourne sur
 * le coeur 1 et ne fait que deposer des parametres (mots de 32 bits), lus par
 * le moteur au debut de chaque bloc de 64 echantillons.
 *
 * Demande arduino-esp32 3.x (driver/i2s_std.h), 2 coeurs et une FPU :
 * ESP32 et ESP32-S3. Sur les autres puces, le module est vide.
 */

#ifndef SYNTH_H
#define SYNTH_H

#include "soc/soc_caps.h"

#if __has_include("driver/i2s_std.h") && \
    (defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S3))

#include <math.h>
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SYNTH_VOICES      8
#define SYNTH_BLOCK      64      // trames par bloc (1,45 ms a 44100 Hz)
#define SYNTH_SUB        16      // filtre recalcule tous les 16 echantillons
#define SYNTH_FILTER_OFF 18000.0f // coupure >= 18 kHz : filtre hors circuit
#define SYNTH_DMA_BLOCKS  4      // latence DMA : 4 blocs = 5,8 ms
#define SYNTH_TABLE_BITS 10
#define SYNTH_TABLE_SIZE (1 << SYNTH_TABLE_BITS)

enum { SYNTH_SINE = 0, SYNTH_TRIANGLE, SYNTH_SAW, SYNTH_SQUARE, SYNTH_WAVES };
enum { SYNTH_LP = 0, SYNTH_BP, SYNTH_HP, SYNTH_FMODES };
enum { SYNTH_IDLE = 0, SYNTH_ATTACK, SYNTH_DECAY, SYNTH_RELEASE };

// Parametres ecrits par Forth, lus par la tache audio
typedef struct {
  volatile uint32_t wave;
  volatile float freq;
  volatile float gain_l, gain_r;               // panoramique
  volatile float level;
  volatile float attack, decay, sustain, release;  // ms, ms, 0..1, ms
  volatile uint32_t wave2;                     // SYNTH_WAVES = comme l'oscillateur 1
  volatile float semi2, mix2;                  // transposition (demi-tons), niveau
  volatile float ring;                         // 0 = osc 1 seul, 1 = osc 1 x osc 2
  volatile float sub;                          // carre une octave plus bas
  volatile float noise;                        // 0 = oscillateurs, 1 = bruit seul
  volatile float width, pwm;                   // largeur du carre, profondeur LFO
  volatile uint32_t fmode;                     // passe-bas, bande, haut
  volatile float cutoff, reso;                 // Hz, 0..1
  volatile float fattack, fdecay, fsustain, frelease;  // enveloppe du filtre
  volatile float fdepth;                       // profondeur, en octaves
  volatile float vibrato;                      // LFO -> hauteur, demi-tons
  volatile float wah;                          // LFO -> filtre, octaves
  volatile uint32_t gate;
  volatile uint32_t trig;                      // incremente a chaque SYNTH.on
} SYNTH_PARAMS;

// Etat prive de la tache audio
typedef struct {
  uint32_t phase, phase2, phase_sub;
  uint32_t rng;                                // bruit (xorshift32)
  uint32_t trig_seen;
  int stage;
  float env;
  float gl, gr;                                // gains lisses
  int fstage;
  float fenv;
  float ic1, ic2;                              // memoires du filtre
  bool filter_on;
} SYNTH_STATE;

static SYNTH_PARAMS synth_param[SYNTH_VOICES];
static SYNTH_STATE  synth_state[SYNTH_VOICES];
static float *synth_sine = NULL;               // table + 1 point
static i2s_chan_handle_t synth_chan = NULL;
static TaskHandle_t synth_task_handle = NULL;
static volatile bool  synth_run  = false;
static volatile bool  synth_done = true;
static volatile float synth_master = 0.5f;
static volatile float synth_lfo_hz = 5.0f;     // LFO commun a toutes les voix
static uint32_t synth_lfo_phase = 0;
static volatile uint32_t synth_render_max = 0; // us, pire bloc
static float synth_rate = 44100.0f;
static bool  synth_params_ready = false;

// Calcul du son : optimise pour la vitesse (le core Arduino compile en -Os)
#pragma GCC push_options
#pragma GCC optimize ("O2")

static inline float SynthClamp(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

// Correction PolyBLEP : adoucit la discontinuite d'une dent de scie / d'un carre
static inline float SynthBlep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}

// w : largeur d'impulsion du carre (0..1)
static inline float SynthOsc(uint32_t wave, uint32_t phase, float dt, float w) {
  const float t = (float) phase * (1.0f / 4294967296.0f);
  switch (wave) {
    case SYNTH_TRIANGLE:
      return t < 0.25f ? 4.0f * t : (t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f);
    case SYNTH_SAW:
      return 2.0f * t - 1.0f - SynthBlep(t, dt);
    case SYNTH_SQUARE: {
      float t2 = t + 1.0f - w; if (t2 >= 1.0f) t2 -= 1.0f;
      return (t < w ? 1.0f : -1.0f) + SynthBlep(t, dt) - SynthBlep(t2, dt)
             + 1.0f - 2.0f * w;                // retire la composante continue
    }
    default: {
      const uint32_t idx  = phase >> (32 - SYNTH_TABLE_BITS);
      const uint32_t mask = (1u << (32 - SYNTH_TABLE_BITS)) - 1;
      const float frac = (float) (phase & mask) * (1.0f / (float) (mask + 1));
      return synth_sine[idx] + frac * (synth_sine[idx + 1] - synth_sine[idx]);
    }
  }
}

// Au-dela de 0,8 : ecretage doux, ne depasse jamais 1
static inline float SynthSoftClip(float x) {
  const float k = 0.8f, a = fabsf(x);
  if (a <= k) return x;
  const float u = (a - k) / (1.0f - k);
  const float y = k + (1.0f - k) * u / (1.0f + u);
  return x < 0.0f ? -y : y;
}

// Coefficient exponentiel : -60 dB en ms millisecondes
static inline float SynthCoef(float ms) {
  if (ms < 1.0f) ms = 1.0f;
  return 1.0f - expf(-6907.755f / (ms * synth_rate));
}

// Coefficient equivalent pour une enveloppe calculee tous les SYNTH_SUB
static inline float SynthSubCoef(float ms) {
  if (ms < 1.0f) ms = 1.0f;
  return 1.0f - expf(-6907.755f * SYNTH_SUB / (ms * synth_rate));
}

// 2^x, approximation a moins de 0,1 % (x limite a +/- 12)
static inline float SynthExp2(float x) {
  x = SynthClamp(x, -12.0f, 12.0f);
  int n = (int) x; if (x < (float) n) --n;
  const float f = x - (float) n;
  const float m = 1.0f + f * (0.6951786f + f * (0.2261698f + f * 0.0786516f));
  return n >= 0 ? m * (float) (1 << n) : m / (float) (1 << -n);
}

// tan(x), approximation pour 0 <= x <= 1,26
static inline float SynthTan(float x) {
  const float x2 = x * x;
  return x * (15.0f - x2) / (15.0f - 6.0f * x2);
}

// Enveloppe du filtre, un pas tous les SYNTH_SUB echantillons
static inline void SynthFilterEnv(SYNTH_STATE *s, float a_step, float d_coef,
                                  float sustain, float r_coef) {
  if (s->fstage == SYNTH_ATTACK) {
    s->fenv += a_step;
    if (s->fenv >= 1.0f) { s->fenv = 1.0f; s->fstage = SYNTH_DECAY; }
  } else if (s->fstage == SYNTH_DECAY) {
    s->fenv += (sustain - s->fenv) * d_coef;
  } else {
    s->fenv -= s->fenv * r_coef;
  }
}

static void SynthRenderVoice(int v, float *mix, float lfo) {
  SYNTH_PARAMS *p = &synth_param[v];
  SYNTH_STATE  *s = &synth_state[v];

  const uint32_t trig = p->trig;
  if (trig != s->trig_seen) {                  // nouvelle note
    s->trig_seen = trig;
    if (s->stage == SYNTH_IDLE) {
      s->phase = 0; s->phase2 = 0; s->phase_sub = 0;
      s->env = 0.0f; s->fenv = 0.0f;
      if (!s->rng) s->rng = 0x9E3779B9u + v;   // jamais nul
      s->ic1 = 0.0f; s->ic2 = 0.0f;
    }
    s->stage = SYNTH_ATTACK;                   // reprend au niveau courant : pas de clic
    s->fstage = SYNTH_ATTACK;
  }
  if (!p->gate && s->stage != SYNTH_IDLE) {
    s->stage = SYNTH_RELEASE;
    s->fstage = SYNTH_RELEASE;
  }

  const float level = p->level;
  const float gl = level * p->gain_l, gr = level * p->gain_r;
  if (s->stage == SYNTH_IDLE) { s->gl = gl; s->gr = gr; return; }

  const uint32_t wave = p->wave;
  float freq = p->freq;
  const float vibrato = p->vibrato;
  if (vibrato != 0.0f) freq *= SynthExp2(vibrato * lfo * (1.0f / 12.0f));
  const float dt = SynthClamp(freq / synth_rate, 0.0f, 0.45f);
  const uint32_t inc = (uint32_t) (dt * 4294967296.0f);

  // Second oscillateur, anneau, sous-oscillateur, bruit : calcules si utilises
  uint32_t wave2 = p->wave2; if (wave2 >= SYNTH_WAVES) wave2 = wave;
  const float mix2 = p->mix2, ring = p->ring, sub = p->sub, noise = p->noise;
  const bool osc2_on = mix2 > 0.0f || ring > 0.0f;
  float dt2 = 0.0f;
  if (osc2_on) dt2 = SynthClamp(freq / synth_rate * SynthExp2(p->semi2 * (1.0f / 12.0f)),
                                0.0f, 0.45f);
  const uint32_t inc2 = (uint32_t) (dt2 * 4294967296.0f);
  const float dts = 0.5f * dt;
  const uint32_t inc_sub = inc >> 1;
  const float w = SynthClamp(p->width + p->pwm * lfo, 0.05f, 0.95f);
  const float osc_gain = 1.0f / (1.0f + 0.7f * (mix2 + sub));
  float at = p->attack; if (at < 1.0f) at = 1.0f;
  const float a_step  = 1000.0f / (at * synth_rate);
  const float d_coef  = SynthCoef(p->decay);
  const float r_coef  = SynthCoef(p->release);
  const float sustain = p->sustain;
  const float dgl = (gl - s->gl) / SYNTH_BLOCK, dgr = (gr - s->gr) / SYNTH_BLOCK;

  float env = s->env, cgl = s->gl, cgr = s->gr;
  uint32_t phase = s->phase, phase2 = s->phase2, phase_sub = s->phase_sub;
  uint32_t rng = s->rng;
  int stage = s->stage;

  // Filtre resonant 12 dB/octave (SVF trapezoidal)
  const float cutoff = p->cutoff;
  const uint32_t fmode = p->fmode;
  const bool filter_on = cutoff < SYNTH_FILTER_OFF;
  float fa_step = 0, fd_coef = 0, fr_coef = 0, fsus = 0, fdepth = 0, fmod = 0;
  float k = 2.0f, fgain = 1.0f;
  if (filter_on) {
    float fat = p->fattack; if (fat < 1.0f) fat = 1.0f;
    fa_step = 1000.0f * SYNTH_SUB / (fat * synth_rate);
    fd_coef = SynthSubCoef(p->fdecay);
    fr_coef = SynthSubCoef(p->frelease);
    fsus = p->fsustain;
    fdepth = p->fdepth;
    fmod = p->wah * lfo;
    const float reso = p->reso;
    k = 2.0f - 1.93f * reso;                   // Q de 0,5 a 14
    fgain = 1.0f - 0.5f * reso;                // compense en partie le pic
    if (!s->filter_on) {                       // mise en circuit sans clic
      s->ic1 = 0.0f;
      s->ic2 = fmode == SYNTH_LP ? fgain * osc_gain * SynthOsc(wave, phase, dt, w) : 0.0f;
    }
  }
  s->filter_on = filter_on;
  float ic1 = s->ic1, ic2 = s->ic2;

  for (int n = 0; n < SYNTH_BLOCK; n += SYNTH_SUB) {
    float a1 = 0, a2 = 0, a3 = 0;
    if (filter_on) {
      SynthFilterEnv(s, fa_step, fd_coef, fsus, fr_coef);
      const float fc = SynthClamp(cutoff * SynthExp2(fdepth * s->fenv + fmod),
                                  20.0f, 0.4f * synth_rate);
      const float g = SynthTan(3.14159265f * fc / synth_rate);
      a1 = 1.0f / (1.0f + g * (g + k));
      a2 = g * a1;
      a3 = g * a2;
    }
    for (int i = n; i < n + SYNTH_SUB; i++) {
      switch (stage) {
        case SYNTH_ATTACK:
          env += a_step;
          if (env >= 1.0f) { env = 1.0f; stage = SYNTH_DECAY; }
          break;
        case SYNTH_DECAY:                      // decay puis maintien
          env += (sustain - env) * d_coef;
          break;
        case SYNTH_RELEASE:
          env -= env * r_coef;
          if (env < 0.0005f) { env = 0.0f; stage = SYNTH_IDLE; }
          break;
        default:
          env = 0.0f;
      }
      cgl += dgl; cgr += dgr;
      float x = SynthOsc(wave, phase, dt, w);
      phase += inc;
      if (osc2_on) {
        const float x2 = SynthOsc(wave2, phase2, dt2, w);
        phase2 += inc2;
        x += ring * (x * x2 - x) + mix2 * x2;
      }
      if (sub > 0.0f) {
        x += sub * SynthOsc(SYNTH_SQUARE, phase_sub, dts, 0.5f);
        phase_sub += inc_sub;
      }
      x *= osc_gain;
      if (noise > 0.0f) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        x += noise * ((float) (int32_t) rng * (1.0f / 2147483648.0f) - x);
      }
      if (filter_on) {
        const float v3 = fgain * x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        x = fmode == SYNTH_LP ? v2 :
            fmode == SYNTH_BP ? v1 : fgain * x - k * v1 - v2;
      }
      x *= env;
      mix[2 * i]     += x * cgl;
      mix[2 * i + 1] += x * cgr;
    }
  }
  s->env = env; s->gl = gl; s->gr = gr; s->phase = phase; s->stage = stage;
  s->phase2 = phase2; s->phase_sub = phase_sub; s->rng = rng;
  s->ic1 = ic1; s->ic2 = ic2;
}

// Calcule un bloc stereo ; *master suit la consigne sur la duree du bloc
static void SynthRender(int32_t *out, float *master, float target) {
  float mix[2 * SYNTH_BLOCK];
  memset(mix, 0, sizeof(mix));
  // LFO triangle, -1..1, mis a jour a chaque bloc
  synth_lfo_phase += (uint32_t) (synth_lfo_hz * SYNTH_BLOCK / synth_rate * 4294967296.0f);
  const float lfo = SynthOsc(SYNTH_TRIANGLE, synth_lfo_phase, 0.0f, 0.5f);
  for (int v = 0; v < SYNTH_VOICES; v++) SynthRenderVoice(v, mix, lfo);
  const float step = (target - *master) / SYNTH_BLOCK;
  float m = *master;
  for (int i = 0; i < SYNTH_BLOCK; i++) {
    m += step;
    out[2 * i]     = (int32_t) (SynthSoftClip(mix[2 * i] * m) * 2147483000.0f);
    out[2 * i + 1] = (int32_t) (SynthSoftClip(mix[2 * i + 1] * m) * 2147483000.0f);
  }
  *master = target;
}

#pragma GCC pop_options

static void SynthTask(void *arg) {
  (void) arg;
  static int32_t buf[2 * SYNTH_BLOCK];
  float master = 0.0f;
  int tail = SYNTH_DMA_BLOCKS + 2;             // fondu + silence avant l'arret
  while (tail > 0) {
    float target = synth_master;
    if (!synth_run) { target = 0.0f; --tail; }
    const int64_t t0 = esp_timer_get_time();
    SynthRender(buf, &master, target);
    const uint32_t us = (uint32_t) (esp_timer_get_time() - t0);
    if (us > synth_render_max) synth_render_max = us;
    size_t written = 0;
    if (i2s_channel_write(synth_chan, buf, sizeof(buf), &written, 1000) != ESP_OK) {
      vTaskDelay(1);
    }
  }
  synth_done = true;
  vTaskDelete(NULL);
}

static void SynthDefaults(void) {
  for (int v = 0; v < SYNTH_VOICES; v++) {
    SYNTH_PARAMS *p = &synth_param[v];
    p->wave = SYNTH_SINE;
    p->freq = 440.0f;
    p->gain_l = 0.70710678f;                   // centre
    p->gain_r = 0.70710678f;
    p->level = 0.5f;
    p->attack = 5.0f; p->decay = 100.0f; p->sustain = 0.7f; p->release = 200.0f;
    p->wave2 = SYNTH_WAVES; p->semi2 = 0.0f; p->mix2 = 0.0f; p->ring = 0.0f;
    p->sub = 0.0f; p->noise = 0.0f; p->width = 0.5f; p->pwm = 0.0f;
    p->fmode = SYNTH_LP;
    p->cutoff = 20000.0f; p->reso = 0.0f;      // filtre hors circuit
    p->fattack = 5.0f; p->fdecay = 300.0f; p->fsustain = 0.0f; p->frelease = 200.0f;
    p->fdepth = 0.0f; p->vibrato = 0.0f; p->wah = 0.0f;
  }
  synth_params_ready = true;
}

static void SynthEnd(void) {
  if (synth_task_handle) {
    synth_run = false;
    while (!synth_done) vTaskDelay(1);
    synth_task_handle = NULL;
  }
  if (synth_chan) {
    i2s_channel_disable(synth_chan);           // sans effet s'il n'etait pas actif
    i2s_del_channel(synth_chan);
    synth_chan = NULL;
  }
  for (int v = 0; v < SYNTH_VOICES; v++) synth_param[v].gate = 0;
}

static bool SynthPinOk(int pin) {
  return pin >= 0 && pin < GPIO_NUM_MAX && GPIO_IS_VALID_OUTPUT_GPIO(pin);
}

// Renvoie 0 (ESP_OK) ou un code d'erreur esp_err_t
static cell_t SynthBegin(int bck, int lck, int din, int rate) {
  if (rate < 8000 || rate > 96000 ||
      !SynthPinOk(bck) || !SynthPinOk(lck) || !SynthPinOk(din)) {
    return ESP_ERR_INVALID_ARG;
  }
  SynthEnd();
  if (!synth_params_ready) SynthDefaults();
  if (!synth_sine) {
    synth_sine = (float *) heap_caps_malloc((SYNTH_TABLE_SIZE + 1) * sizeof(float),
                                            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!synth_sine) return ESP_ERR_NO_MEM;
    for (int i = 0; i <= SYNTH_TABLE_SIZE; i++) {
      synth_sine[i] = sinf(6.28318530718f * i / SYNTH_TABLE_SIZE);
    }
  }
  synth_rate = rate;
  for (int v = 0; v < SYNTH_VOICES; v++) {
    memset(&synth_state[v], 0, sizeof(SYNTH_STATE));
    synth_state[v].trig_seen = synth_param[v].trig;
  }

  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  chan_cfg.dma_desc_num  = SYNTH_DMA_BLOCKS;
  chan_cfg.dma_frame_num = SYNTH_BLOCK;
  chan_cfg.auto_clear    = true;               // silence en cas de retard
  esp_err_t err = i2s_new_channel(&chan_cfg, &synth_chan, NULL);
  if (err != ESP_OK) { synth_chan = NULL; return err; }

  i2s_std_config_t cfg = {};
  i2s_std_clk_config_t  clk  = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t) rate);
  i2s_std_slot_config_t slot =
      I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
  cfg.clk_cfg  = clk;
  cfg.slot_cfg = slot;
  cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk = (gpio_num_t) bck;
  cfg.gpio_cfg.ws   = (gpio_num_t) lck;
  cfg.gpio_cfg.dout = (gpio_num_t) din;
  cfg.gpio_cfg.din  = I2S_GPIO_UNUSED;
  err = i2s_channel_init_std_mode(synth_chan, &cfg);
  if (err == ESP_OK) err = i2s_channel_enable(synth_chan);
  if (err != ESP_OK) { SynthEnd(); return err; }

  synth_render_max = 0;
  synth_run  = true;
  synth_done = false;
  if (xTaskCreatePinnedToCore(SynthTask, "synth", 4096, NULL, 20,
                              &synth_task_handle, 0) != pdPASS) {
    synth_done = true;
    synth_task_handle = NULL;
    SynthEnd();
    return ESP_ERR_NO_MEM;
  }
  return ESP_OK;
}

// Une voix hors limites est ignoree
static inline SYNTH_PARAMS *SynthVoice(cell_t v) {
  static SYNTH_PARAMS trash;
  if (!synth_params_ready) SynthDefaults();
  return (v >= 0 && v < SYNTH_VOICES) ? &synth_param[v] : &trash;
}

static void SynthWave(cell_t wave, cell_t v) {
  if (wave >= 0 && wave < SYNTH_WAVES) SynthVoice(v)->wave = wave;
}

static void SynthPan(float pan, cell_t v) {    // puissance constante
  const float a = (SynthClamp(pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
  SYNTH_PARAMS *p = SynthVoice(v);
  p->gain_l = cosf(a);
  p->gain_r = sinf(a);
}

static void SynthAdsr(cell_t a, cell_t d, cell_t s, cell_t r, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->attack  = a;
  p->decay   = d;
  p->sustain = SynthClamp(s * 0.01f, 0.0f, 1.0f);
  p->release = r;
}

static void SynthOsc2(cell_t wave, float semi, float mix, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  if (wave >= 0 && wave < SYNTH_WAVES) p->wave2 = wave;
  p->semi2 = SynthClamp(semi, -60.0f, 60.0f);
  p->mix2  = SynthClamp(mix, 0.0f, 1.0f);
}

// Oscillateur 2 identique au 1, decale de quelques centiemes de demi-ton
static void SynthDetune(float cents, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->wave2 = SYNTH_WAVES;
  p->semi2 = SynthClamp(cents * 0.01f, -60.0f, 60.0f);
  p->mix2  = cents != 0.0f ? 1.0f : 0.0f;
}

static void SynthPwm(float width, float depth, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->width = SynthClamp(width, 0.05f, 0.95f);
  p->pwm   = SynthClamp(depth, 0.0f, 0.45f);
}

static void SynthMode(cell_t mode, cell_t v) {
  if (mode >= 0 && mode < SYNTH_FMODES) SynthVoice(v)->fmode = mode;
}

static void SynthFilter(float hz, float reso, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->cutoff = SynthClamp(hz, 20.0f, 20000.0f);
  p->reso   = SynthClamp(reso, 0.0f, 1.0f);
}

static void SynthFenv(cell_t a, cell_t d, cell_t s, cell_t r, float octaves, cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->fattack  = a;
  p->fdecay   = d;
  p->fsustain = SynthClamp(s * 0.01f, 0.0f, 1.0f);
  p->frelease = r;
  p->fdepth   = SynthClamp(octaves, -10.0f, 10.0f);
}

static void SynthOn(cell_t v) {
  SYNTH_PARAMS *p = SynthVoice(v);
  p->gate = 1;
  p->trig = p->trig + 1;
}

static void SynthOff(cell_t v) { SynthVoice(v)->gate = 0; }

// Pire charge de calcul depuis le dernier appel, en % de la duree d'un bloc
static cell_t SynthLoad(void) {
  const uint32_t us = synth_render_max;
  synth_render_max = 0;
  return (cell_t) (us * synth_rate / (SYNTH_BLOCK * 10000.0f) + 0.5f);
}

#define OPTIONAL_SYNTH_VOCABULARY V(synth)
#define OPTIONAL_SYNTH_SUPPORT \
/** SYNTH.begin ( bck lck din rate -- err ) 0 = OK */ \
  XV(synth, "SYNTH.begin", SYNTH_BEGIN, n0 = SynthBegin(n3, n2, n1, n0); NIPn(3)) \
/** SYNTH.end ( -- ) */ \
  XV(synth, "SYNTH.end", SYNTH_END, SynthEnd()) \
/** SYNTH.wave ( wave voix -- ) */ \
  XV(synth, "SYNTH.wave", SYNTH_WAVE, SynthWave(n1, n0); DROPn(2)) \
/** SYNTH.freq ( voix -- ) ( F: hz -- ) */ \
  XV(synth, "SYNTH.freq", SYNTH_FREQ, SynthVoice(n0)->freq = *fp--; DROP) \
/** SYNTH.level ( voix -- ) ( F: 0..1 -- ) */ \
  XV(synth, "SYNTH.level", SYNTH_LEVEL, \
      SynthVoice(n0)->level = SynthClamp(*fp, 0.0f, 1.0f); --fp; DROP) \
/** SYNTH.pan ( voix -- ) ( F: -1..1 -- ) */ \
  XV(synth, "SYNTH.pan", SYNTH_PAN, SynthPan(*fp, n0); --fp; DROP) \
/** SYNTH.adsr ( attaque-ms decay-ms sustain-% release-ms voix -- ) */ \
  XV(synth, "SYNTH.adsr", SYNTH_ADSR, SynthAdsr(n4, n3, n2, n1, n0); DROPn(5)) \
/** SYNTH.osc2 ( wave voix -- ) ( F: demi-tons niveau-0..1 -- ) */ \
  XV(synth, "SYNTH.osc2", SYNTH_OSC2, SynthOsc2(n1, fp[-1], *fp, n0); fp -= 2; DROPn(2)) \
/** SYNTH.detune ( voix -- ) ( F: centiemes-de-demi-ton -- ) 0e = coupe */ \
  XV(synth, "SYNTH.detune", SYNTH_DETUNE, SynthDetune(*fp, n0); --fp; DROP) \
/** SYNTH.ring ( voix -- ) ( F: 0..1 -- ) modulation en anneau osc1 x osc2 */ \
  XV(synth, "SYNTH.ring", SYNTH_RING, \
      SynthVoice(n0)->ring = SynthClamp(*fp, 0.0f, 1.0f); --fp; DROP) \
/** SYNTH.sub ( voix -- ) ( F: 0..1 -- ) */ \
  XV(synth, "SYNTH.sub", SYNTH_SUBOSC, \
      SynthVoice(n0)->sub = SynthClamp(*fp, 0.0f, 1.0f); --fp; DROP) \
/** SYNTH.noise ( voix -- ) ( F: 0..1 -- ) 1 = bruit seul */ \
  XV(synth, "SYNTH.noise", SYNTH_NOISE, \
      SynthVoice(n0)->noise = SynthClamp(*fp, 0.0f, 1.0f); --fp; DROP) \
/** SYNTH.pwm ( voix -- ) ( F: largeur-0..1 profondeur-LFO -- ) */ \
  XV(synth, "SYNTH.pwm", SYNTH_PWM, SynthPwm(fp[-1], *fp, n0); fp -= 2; DROP) \
/** SYNTH.mode ( mode voix -- ) 0 passe-bas, 1 passe-bande, 2 passe-haut */ \
  XV(synth, "SYNTH.mode", SYNTH_MODE, SynthMode(n1, n0); DROPn(2)) \
/** SYNTH.filter ( voix -- ) ( F: coupure-hz resonance-0..1 -- ) */ \
  XV(synth, "SYNTH.filter", SYNTH_FILTER, SynthFilter(fp[-1], *fp, n0); fp -= 2; DROP) \
/** SYNTH.fenv ( a-ms d-ms s-% r-ms voix -- ) ( F: octaves -- ) */ \
  XV(synth, "SYNTH.fenv", SYNTH_FENV, \
      SynthFenv(n4, n3, n2, n1, *fp, n0); --fp; DROPn(5)) \
/** SYNTH.lfo ( -- ) ( F: hz -- ) */ \
  XV(synth, "SYNTH.lfo", SYNTH_LFO, synth_lfo_hz = SynthClamp(*fp, 0.0f, 50.0f); --fp) \
/** SYNTH.vibrato ( voix -- ) ( F: demi-tons -- ) */ \
  XV(synth, "SYNTH.vibrato", SYNTH_VIBRATO, \
      SynthVoice(n0)->vibrato = SynthClamp(*fp, -24.0f, 24.0f); --fp; DROP) \
/** SYNTH.wah ( voix -- ) ( F: octaves -- ) */ \
  XV(synth, "SYNTH.wah", SYNTH_WAH, \
      SynthVoice(n0)->wah = SynthClamp(*fp, -8.0f, 8.0f); --fp; DROP) \
/** SYNTH.on ( voix -- ) */ \
  XV(synth, "SYNTH.on", SYNTH_ON, SynthOn(n0); DROP) \
/** SYNTH.off ( voix -- ) */ \
  XV(synth, "SYNTH.off", SYNTH_OFF, SynthOff(n0); DROP) \
/** SYNTH.master ( -- ) ( F: 0..1 -- ) */ \
  XV(synth, "SYNTH.master", SYNTH_MASTER, synth_master = SynthClamp(*fp, 0.0f, 1.0f); --fp) \
/** SYNTH.load ( -- % ) pire charge depuis le dernier appel */ \
  XV(synth, "SYNTH.load", SYNTH_LOAD, PUSH SynthLoad()) \
/** SYNTH.voices ( -- n ) */ \
  XV(synth, "SYNTH.voices", SYNTH_NVOICES, PUSH SYNTH_VOICES)

#else   // puce ou version du core non prise en charge

#define OPTIONAL_SYNTH_VOCABULARY
#define OPTIONAL_SYNTH_SUPPORT

#endif

#endif  // SYNTH_H
