/*---------------------------------------------------------------------------*\

  FILE........: tcodec2.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  End to end test of Codec 2 3200.  Contrived signals with known spectra are
  encoded and decoded with the public API (codec2_encode(), codec2_decode())
  and the decoded speech is analysed.  The unit tests check each signal
  processing block; this test checks the blocks are joined up correctly:
  parameter scaling between stages, bit packing and Gray coding, the post
  filters, voicing.  Bit exact output is not the criterion, so the test can
  be applied to any implementation of the encoder and decoder.  It is a first
  pass that looks for gross errors, plus some averages over all the cases
  that are sensitive to small systematic errors.

  The voiced signals are a sum of harmonics with the amplitudes and phases of
  an all pole filter 1/A(z), with two formants (pole radii 0.95 and 0.93) and
  a spectral tilt pole, like a vowel.  Each case holds F0 and the filter
  steady for 1 second, and the decoded speech is analysed in the second
  half, so the codec delay and start up do not matter.  The decoded speech is
  analysed in 40 ms windows (hop 20 ms), which follow the frame to frame
  changes of the quantised parameters, and averaged over the windows:

    1. F0: the F0 of each window, found by maximising the energy at the
       harmonics (below 1 kHz) of a trial F0 within 3% of the input F0.  The
       worst error must be less than 1.5 Hz + 2% of F0, allowing for the Wo
       quantiser step (2.8 Hz) and the pitch refinement step (0.25 samples).
    2. voicing: the fraction of the energy at the harmonics of F0, and the
       periodicity (the largest normalised autocorrelation over the pitch
       lags, after centre clipping).
    3. spectral envelope: the decoded harmonic powers are compared with the
       expected powers, which are the input powers shaped by the LPC post
       filter, as the decoder applies it by default.  The spectral distortion
       (SD) is the RMS difference in dB, with the mean (level) removed, from
       200 Hz up and for harmonics within 25 dB of the largest.  Lower level
       harmonics have their phases randomised by the decoder's background
       noise post filter.
    4. level: the decoded harmonic energy compared with the expected energy.
    5. first harmonic: for F0 < 150 Hz the decoder attenuates it by 30 dB.

  The averages over all the voiced cases (SD, level, F0 error) must be close
  to those of the reference.

  Unvoiced signals are white noise through the same filters, and the decoded
  speech must have a low periodicity, the expected level and the expected
  spectral envelope.  Silence must decode to near silence.

  The test signals are chosen where the reference is well behaved.  Low F1
  vowels (F1 300 to 450 Hz) are tested only up to F0 = 230 Hz: at higher F0
  a single harmonic near F1 holds most of the energy, and the LPC model
  represents the formant peak 3 to 8 dB too low.  The 3200 energy is the LPC
  prediction error energy, which for peaky spectra also depends on where the
  analysis window falls in the pitch cycle, so on these exactly periodic
  signals the energy of some cases changes by several quantiser steps from
  frame to frame.  The level steps (0, -12 and -24 dB) stay within the
  range of the energy quantiser.

  Validated by fault injection: the test catches a missing LPC post filter or
  bass boost, log/linear energy errors, an energy index off by one, Wo
  quantiser step and rounding errors, Gray decoding missing, LSP differences
  not accumulated, a missing LPC analysis window, inverted voicing, sub
  frames synthesised in the wrong order, a missing first harmonic correction
  and a wrong background noise estimate.  As the signals are steady, it does
  not catch faults that only show when the speech changes within a 20 ms
  frame, such as the two voicing bits swapped or no LSP interpolation.

  Usage: tcodec2 [-v | -vv]   (-v: harmonic amplitudes, -vv: also the
                               voicing, Wo and energy indexes of each frame)

\*---------------------------------------------------------------------------*/

/*
  Copyright (C) 2026 David Rowe

  All rights reserved.

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU Lesser General Public License version 2.1, as
  published by the Free Software Foundation.  This program is
  distributed in the hope that it will be useful, but WITHOUT ANY
  WARRANTY; without even the implied warranty of MERCHANTABILITY or
  FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public
  License for more details.

  You should have received a copy of the GNU Lesser General Public License
  along with this program; if not, see <http://www.gnu.org/licenses/>.
*/

#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codec2.h"

#define FS 8000
#define NSAM FS      /* 1 second per case                          */
#define WIN_ST 3600  /* analysis window start, samples             */
#define WIN_LEN 4096 /* analysis window length, samples            */
#define SWIN 320     /* short window for the decoded speech, 40 ms */
#define SHOP 160     /* short window hop, 20 ms                    */
#define ORDER 5      /* input filter order                         */
#define NFFT 512     /* grid for the post filter response          */
#define PF_BETA 0.2  /* LPC post filter constants (decoder default) */
#define PF_GAMMA 0.5
#define F_LO 200.0 /* band for the noise envelope check, Hz      */
#define F_HI 3600.0
#define F0_MIN 80.0     /* voiced F0 sweep, Hz                        */
#define F0_STEP 11.3    /* not a multiple of the Wo quantiser step    */
#define RMS_NOM 2000.0  /* nominal level                            */
#define RMS_LOUD 5000.0 /* level steps, 0 dB                        */

static int verbose = 0;

/* input filter A(z) = a[0] + a[1] z^-1 + ... + a[ORDER] z^-ORDER: two
   formants (pole pairs) and a real pole for the spectral tilt */
typedef struct {
  char *name;
  float f1, f2; /* formants, Hz */
  float f0_max; /* highest F0 tested, Hz */
  float a[ORDER + 1];
} VOWEL;

static void make_filter(VOWEL *v) {
  float r1 = 0.95, r2 = 0.93, tilt = 0.8;
  float p1[3], p2[3];
  float w1 = 2.0 * M_PI * v->f1 / FS, w2 = 2.0 * M_PI * v->f2 / FS;
  p1[0] = 1.0;
  p1[1] = -2.0 * r1 * cosf(w1);
  p1[2] = r1 * r1;
  p2[0] = 1.0;
  p2[1] = -2.0 * r2 * cosf(w2);
  p2[2] = r2 * r2;
  float q[5] = {0};
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) q[i + j] += p1[i] * p2[j];
  memset(v->a, 0, sizeof(v->a));
  for (int i = 0; i < 5; i++) {
    v->a[i] += q[i];
    v->a[i + 1] -= tilt * q[i];
  }
}

/* A(e^jw) */
static float complex A_of_w(float a[], float w, float g) {
  float complex s = 0;
  float gk = 1.0;
  for (int k = 0; k <= ORDER; k++) {
    s += a[k] * gk * cexpf(-I * w * k);
    gk *= g;
  }
  return s;
}

/* LPC post filter gain at w (power, dB), as applied by the decoder to the
   LPC power spectrum P(w) = 1/|A|^2: P(w) is multiplied by
   (|A(e^jw/gamma)|/|A(e^jw)|)^(2 beta), normalised to the same total power,
   and then boosted by 3 dB below 1 kHz */
static float pf_dB(float a[], float w) {
  static float *last_a = NULL;
  static float g;
  if (last_a != a) {
    double e_before = 0.0, e_after = 0.0;
    for (int i = 0; i < NFFT / 2; i++) {
      float wi = 2.0 * M_PI * i / NFFT;
      float A = cabsf(A_of_w(a, wi, 1.0)), Ag = cabsf(A_of_w(a, wi, PF_GAMMA));
      float P = 1.0 / (A * A);
      e_before += P;
      e_after += P * powf(Ag / A, 2.0 * PF_BETA);
    }
    g = e_before / e_after;
    last_a = a;
  }
  float A = cabsf(A_of_w(a, w, 1.0)), Ag = cabsf(A_of_w(a, w, PF_GAMMA));
  float bass = (w < 2.0 * M_PI * 1000.0 / FS) ? 1.4 * 1.4 : 1.0;
  return 10.0 * log10f(g * powf(Ag / A, 2.0 * PF_BETA) * bass);
}

/* voiced: harmonics of f0 with the amplitudes and phases of 1/A(z), scaled
   to an RMS of rms */
static void voiced(short s[], VOWEL *v, float f0, float rms) {
  int L = floorf((FS / 2 - 50) / f0);
  float amp[L + 1], ph[L + 1];
  double p = 0.0;
  for (int m = 1; m <= L; m++) {
    float complex H = 1.0 / A_of_w(v->a, 2.0 * M_PI * m * f0 / FS, 1.0);
    amp[m] = cabsf(H);
    ph[m] = cargf(H);
    p += amp[m] * amp[m] / 2.0;
  }
  float g = rms / sqrt(p);
  for (int n = 0; n < NSAM; n++) {
    double x = 0.0;
    for (int m = 1; m <= L; m++)
      x += amp[m] * cos(2.0 * M_PI * m * f0 * n / FS + ph[m]);
    s[n] = lrint(g * x);
  }
}

static float gauss(void) {
  float u1 = (rand() + 1.0) / (RAND_MAX + 2.0), u2 = rand() / (RAND_MAX + 1.0);
  return sqrtf(-2.0 * logf(u1)) * cosf(2.0 * M_PI * u2);
}

/* unvoiced: white noise through 1/A(z), scaled to an RMS of rms */
static void unvoiced(short s[], VOWEL *v, float rms) {
  float *x = malloc(sizeof(float) * NSAM);
  float mem[ORDER] = {0};
  double p = 0.0;
  srand(1);
  for (int n = 0; n < NSAM; n++) {
    float y = gauss();
    for (int k = 1; k <= ORDER; k++) y -= v->a[k] * mem[k - 1];
    for (int k = ORDER - 1; k > 0; k--) mem[k] = mem[k - 1];
    mem[0] = y;
    x[n] = y;
    if (n >= 1000) p += y * y;
  }
  float g = rms / sqrt(p / (NSAM - 1000));
  for (int n = 0; n < NSAM; n++) s[n] = lrint(g * x[n]);
  free(x);
}

static void run_codec(short in[], short out[]) {
  struct CODEC2 *c2 = codec2_create(CODEC2_MODE_3200);
  int nsam = codec2_samples_per_frame(c2);
  unsigned char bits[codec2_bytes_per_frame(c2)];
  for (int n = 0; n + nsam <= NSAM; n += nsam) {
    codec2_encode(c2, bits, &in[n]);
    codec2_decode(c2, &out[n], bits);
    if (verbose > 1 && n >= WIN_ST - nsam && n < WIN_ST + WIN_LEN) {
      /* diagnostic only, from the 3200 bit packing: two voicing bits, then
         the Wo and energy indexes (Gray coded) */
      unsigned v = bits[0] >> 6;
      unsigned w = ((bits[0] & 0x3f) << 1) | (bits[1] >> 7);
      unsigned e = (bits[1] >> 2) & 0x1f;
      printf("    frame: %3d voicing: %u%u Wo index: %3u E index: %2u\n",
             n / nsam, v >> 1, v & 1, w, e);
    }
  }
  codec2_destroy(c2);
}

/* Hann windowed DFT of s[st] ... s[st+len-1] at frequency f, scaled so a
   sinusoid of amplitude a gives a */
static float complex dft(short s[], int st, int len, float f) {
  double complex acc = 0, ph = 1.0, step = cexp(-I * 2.0 * M_PI * f / FS);
  double wsum = 0.0;
  for (int n = 0; n < len; n++) {
    float w = 0.5 - 0.5 * cosf(2.0 * M_PI * (n + 0.5) / len);
    acc += w * s[st + n] * ph;
    ph *= step;
    wsum += w;
  }
  return 2.0 * acc / wsum;
}

/* power of s[st] ... s[st+len-1] through the same Hann window, so a
   sinusoid of amplitude a gives a^2/2 */
static float power(short s[], int st, int len) {
  double p = 0.0, w2 = 0.0;
  for (int n = 0; n < len; n++) {
    float w = 0.5 - 0.5 * cosf(2.0 * M_PI * (n + 0.5) / len);
    p += (double)w * w * s[st + n] * s[st + n];
    w2 += w * w;
  }
  return p / w2;
}

/* F0 of s[st] ... s[st+len-1] within +/- 3% of f0: maximises the energy at
   the harmonics below 1 kHz */
static float find_f0(short s[], int st, int len, float f0, float *e_best) {
  float best = 0.0, f0_best = f0;
  int L = floorf(1000.0 / f0);
  if (L < 3) L = 3;
  for (float f = 0.97 * f0; f <= 1.03 * f0; f += 0.1) {
    double e = 0.0;
    for (int m = 1; m <= L; m++) {
      float complex X = dft(s, st, len, m * f);
      e += crealf(X * conjf(X));
    }
    if (e > best) {
      best = e;
      f0_best = f;
    }
  }
  if (e_best) *e_best = best;
  return f0_best;
}

/* periodicity of s[st] ... s[st+len+160-1]: the largest normalised
   autocorrelation over the pitch lags 20 to 160 samples (50 to 400 Hz),
   after centre clipping at 30% of the peak, which removes most of the
   correlation due to the formants (Sondhi 1968) */
static float periodicity(short s[], int st, int len) {
  int n_x = len + 160;
  float x[n_x], peak = 0.0;
  for (int n = 0; n < n_x; n++)
    if (abs(s[st + n]) > peak) peak = abs(s[st + n]);
  float c_l = 0.3 * peak;
  for (int n = 0; n < n_x; n++) {
    float v = s[st + n];
    x[n] = (v > c_l) ? v - c_l : (v < -c_l) ? v + c_l : 0.0;
  }
  float best = 0.0;
  for (int lag = 20; lag <= 160; lag++) {
    double r = 0.0, e0 = 0.0, e1 = 0.0;
    for (int n = 0; n < len; n++) {
      r += x[n] * x[n + lag];
      e0 += x[n] * x[n];
      e1 += x[n + lag] * x[n + lag];
    }
    float c = r / sqrt(e0 * e1 + 1E-12);
    if (c > best) best = c;
  }
  return best;
}

static float dB(float x) { return 10.0 * log10f(x + 1E-12); }

/* thresholds, per case: gross errors */
#define F0_TOL_HZ 1.5 /* F0 error, Hz, plus F0_TOL_REL of F0       */
#define F0_TOL_REL 0.02
#define HEF_MIN 0.9    /* voiced harmonic energy fraction          */
#define PR_MIN 0.8     /* voiced periodicity                       */
#define SD_MAX 4.0     /* dB, voiced envelope                      */
#define ENV_RANGE 25.0 /* dB below the largest harmonic measured    */
#define LEVEL_TOL 4.0  /* dB, voiced level                         */
#define UV_PR_MAX 0.65 /* unvoiced periodicity                     */
#define UV_SD_MAX 4.0  /* dB, unvoiced envelope                    */
#define UV_LEVEL_TOL 3.0
#define SILENCE_MAX 20.0 /* RMS of decoded silence                 */

#define H1_TOL 12.0 /* dB, first harmonic for F0 < 150 Hz        */

/* thresholds, averaged over the voiced cases: small systematic errors.
   MEAN_LEVEL is the mean level of the reference relative to the expected
   level; the tolerance is half a step of the 5 bit energy quantiser
   (1.56 dB) */
#define MEAN_SD_MAX 1.7     /* dB                                    */
#define MEAN_LEVEL -0.9     /* dB                                    */
#define MEAN_LEVEL_TOL 0.75 /* dB                                    */
#define MEAN_F0_REL_TOL 0.003

static double sum_sd = 0.0, sum_level = 0.0, sum_f0_rel = 0.0;
static int n_voiced = 0;

static int voiced_case(VOWEL *v, float f0, float rms) {
  short in[NSAM], out[NSAM];
  voiced(in, v, f0, rms);
  run_codec(in, out);
  int L = floorf((FS / 2 - 50) / f0);

  /* input harmonic amplitudes, from the whole (steady) analysis window */
  float a_in[L + 1], a_max = 0.0;
  for (int m = 1; m <= L; m++) {
    a_in[m] = cabsf(dft(in, WIN_ST, WIN_LEN, m * f0));
    if (a_in[m] > a_max) a_max = a_in[m];
  }

  /* decoded speech, in short windows: F0 of each window, harmonic powers
     averaged over the windows */
  double p_out[L + 1], e_harm = 0.0, e_tot = 0.0;
  float f0_err = 0.0, f0_mean = 0.0;
  double pr_sum = 0.0;
  int nw = 0;
  for (int m = 1; m <= L; m++) p_out[m] = 0.0;
  for (int st = WIN_ST; st + SWIN <= WIN_ST + WIN_LEN; st += SHOP) {
    float f0w = find_f0(out, st, SWIN, f0, NULL);
    if (fabsf(f0w - f0) > fabsf(f0_err)) f0_err = f0w - f0;
    f0_mean += f0w;
    for (int m = 1; m <= L; m++) {
      float a = cabsf(dft(out, st, SWIN, m * f0w));
      p_out[m] += a * a / 2.0;
      e_harm += a * a / 2.0;
    }
    e_tot += power(out, st, SWIN);
    pr_sum += periodicity(out, st, SWIN);
    nw++;
  }
  f0_mean /= nw;
  float pr = pr_sum / nw;

  /* compare with the expected decoded amplitudes: the input shaped by the
     LPC post filter */
  double e_out = 0.0, e_exp = 0.0, d_sum = 0.0, d2_sum = 0.0;
  float h1_err = 0.0;
  int nd = 0;
  for (int m = 1; m <= L; m++) {
    float w = 2.0 * M_PI * m * f0 / FS;
    float exp_dB = dB(a_in[m] * a_in[m]) + pf_dB(v->a, w);
    /* the decoder attenuates the first harmonic for low F0 */
    if (m == 1 && f0 < 150.0) exp_dB += dB(0.032 * 0.032);
    float out_dB = dB(2.0 * p_out[m] / nw);
    if (m == 1) h1_err = out_dB - exp_dB;
    e_out += p_out[m] / nw;
    e_exp += powf(10.0, exp_dB / 10.0) / 2.0;
    if (verbose)
      printf("  m: %2d f: %6.1f in: %6.1f exp: %6.1f out: %6.1f dB\n", m,
             m * f0, dB(a_in[m] * a_in[m]), exp_dB, out_dB);
    /* envelope from 200 Hz up, harmonics within ENV_RANGE dB of the
       largest input harmonic */
    if (m * f0 > 200.0 &&
        dB(a_in[m] * a_in[m]) > dB(a_max * a_max) - ENV_RANGE) {
      float d = out_dB - exp_dB;
      d_sum += d;
      d2_sum += d * d;
      nd++;
    }
  }
  float mean = d_sum / nd;
  float sd = sqrtf(fmaxf(d2_sum / nd - mean * mean, 0.0));
  float hef = e_harm / e_tot;
  float level = dB(e_out) - dB(e_exp);

  int pass = fabsf(f0_err) < F0_TOL_HZ + F0_TOL_REL * f0 && hef > HEF_MIN &&
             pr > PR_MIN && sd < SD_MAX && fabsf(level) < LEVEL_TOL;
  /* the decoder attenuates the first harmonic by 30 dB for F0 < 150 Hz */
  if (f0 < 150.0) pass &= fabsf(h1_err) < H1_TOL;
  sum_sd += sd;
  sum_level += level;
  sum_f0_rel += (f0_mean - f0) / f0;
  n_voiced++;
  printf(
      "voiced   %-3s F0: %5.1f rms: %5.0f  F0 err: %5.2f  HEF: %4.2f  "
      "periodicity: %4.2f  SD: %4.2f dB  level: %5.2f dB  H1: %6.2f dB  %s\n",
      v->name, f0, rms, f0_err, hef, pr, sd, level, h1_err,
      pass ? "PASS" : "FAIL");
  return pass;
}

static int unvoiced_case(VOWEL *v, float rms) {
  short in[NSAM], out[NSAM];
  unvoiced(in, v, rms);
  run_codec(in, out);

  /* periodicity, averaged over short windows */
  double pr_sum = 0.0;
  int nw = 0;
  for (int st = WIN_ST; st + SWIN <= WIN_ST + WIN_LEN; st += SHOP) {
    pr_sum += periodicity(out, st, SWIN);
    nw++;
  }
  float pr = pr_sum / nw;
  if (verbose) {
    double pi = 0.0;
    for (int st = WIN_ST; st + SWIN <= WIN_ST + WIN_LEN; st += SHOP)
      pi += periodicity(in, st, SWIN);
    printf("  input periodicity: %4.2f\n", pi / nw);
  }

  /* envelope: averaged 256 point periodograms of the input and output,
     in bands, compared with the expected post filter shaping */
  int nb = 16;
  float band_in[nb], band_out[nb];
  memset(band_in, 0, sizeof(band_in));
  memset(band_out, 0, sizeof(band_out));
  for (int st = WIN_ST; st + 256 <= WIN_ST + WIN_LEN; st += 128) {
    for (int k = 0; k < 128; k++) {
      float f = k * FS / 256.0;
      if (f < F_LO || f >= F_HI) continue;
      int b = (f - F_LO) / ((F_HI - F_LO) / nb);
      float complex Xi = 0, Xo = 0;
      for (int n = 0; n < 256; n++) {
        float w = 0.5 - 0.5 * cosf(2.0 * M_PI * (n + 0.5) / 256);
        float complex e = cexpf(-I * 2.0 * M_PI * k * n / 256);
        Xi += w * in[st + n] * e;
        Xo += w * out[st + n] * e;
      }
      band_in[b] += crealf(Xi * conjf(Xi));
      band_out[b] += crealf(Xo * conjf(Xo));
    }
  }
  double d_sum = 0.0, d2_sum = 0.0;
  float b_max = 0.0;
  for (int b = 0; b < nb; b++)
    if (band_in[b] > b_max) b_max = band_in[b];
  int nd = 0;
  for (int b = 0; b < nb; b++) {
    if (dB(band_in[b]) < dB(b_max) - ENV_RANGE) continue;
    float fc = F_LO + (b + 0.5) * (F_HI - F_LO) / nb;
    float d =
        dB(band_out[b]) - dB(band_in[b]) - pf_dB(v->a, 2.0 * M_PI * fc / FS);
    d_sum += d;
    d2_sum += d * d;
    nd++;
  }
  float mean = d_sum / nd;
  float sd = sqrtf(fmaxf(d2_sum / nd - mean * mean, 0.0));
  float level =
      dB(power(out, WIN_ST, WIN_LEN)) - dB(power(in, WIN_ST, WIN_LEN));

  int pass = pr < UV_PR_MAX && sd < UV_SD_MAX && fabsf(level) < UV_LEVEL_TOL;
  printf(
      "unvoiced %-3s           rms: %5.0f  periodicity: %4.2f  "
      "SD: %4.2f dB  level: %5.2f dB  %s\n",
      v->name, rms, pr, sd, level, pass ? "PASS" : "FAIL");
  return pass;
}

static int silence_case(void) {
  short in[NSAM], out[NSAM];
  memset(in, 0, sizeof(in));
  run_codec(in, out);
  float rms = sqrtf(power(out, WIN_ST, WIN_LEN));
  int pass = rms < SILENCE_MAX;
  printf("silence                                 output rms: %5.1f  %s\n", rms,
         pass ? "PASS" : "FAIL");
  return pass;
}

int main(int argc, char *argv[]) {
  if (argc > 1 && strcmp(argv[1], "-v") == 0) verbose = 1;
  if (argc > 1 && strcmp(argv[1], "-vv") == 0) verbose = 2;
  setvbuf(stdout, NULL, _IONBF, 0);

  /* f0_max: at higher F0 the low F1 vowels reach the limits of the LPC
     model (see the notes at the top) */
  VOWEL vowels[] = {{"a", 700.0, 1200.0, 380.0},
                    {"e", 450.0, 1900.0, 230.0},
                    {"i", 300.0, 2300.0, 230.0},
                    {"o", 450.0, 850.0, 230.0},
                    {"u", 350.0, 900.0, 230.0}};
  int nv = sizeof(vowels) / sizeof(VOWEL);
  for (int i = 0; i < nv; i++) make_filter(&vowels[i]);

  int pass = 1;
  for (int i = 0; i < nv; i++)
    for (float f0 = F0_MIN; f0 <= vowels[i].f0_max; f0 += F0_STEP)
      pass &= voiced_case(&vowels[i], f0, RMS_NOM);
  /* level steps of 0, -12 and -24 dB: the 5 bit energy quantiser covers
     -10 to 40 dB, and for this vowel reaches its lower limit about 30 dB
     below RMS_LOUD, beneath which the decoded level is held up */
  float levels[] = {RMS_LOUD / 16.0, RMS_LOUD / 4.0, RMS_LOUD};
  for (unsigned j = 0; j < sizeof(levels) / sizeof(float); j++)
    pass &= voiced_case(&vowels[0], 140.0, levels[j]);

  float mean_sd = sum_sd / n_voiced, mean_level = sum_level / n_voiced;
  float mean_f0_rel = sum_f0_rel / n_voiced;
  int pass_mean = mean_sd < MEAN_SD_MAX &&
                  fabsf(mean_level - MEAN_LEVEL) < MEAN_LEVEL_TOL &&
                  fabsf(mean_f0_rel) < MEAN_F0_REL_TOL;
  printf(
      "voiced   mean over %d cases                   SD: %4.2f dB  level: "
      "%5.2f dB  F0 err: %5.3f%%  %s\n",
      n_voiced, mean_sd, mean_level, 100.0 * mean_f0_rel,
      pass_mean ? "PASS" : "FAIL");
  pass &= pass_mean;

  for (int i = 0; i < nv; i++) pass &= unvoiced_case(&vowels[i], RMS_NOM / 2);
  pass &= silence_case();

  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
