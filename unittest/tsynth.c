/*---------------------------------------------------------------------------*\

  FILE........: tsynth.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  Sinusoidal synthesiser test.  Contrived models (harmonics with constant
  amplitudes, phases advanced by l*Wo*N each frame as the decoder does)
  are synthesised with synthesise() and overlap-add over many frames.
  The output should be a smooth sum of sinusoids, with no amplitude
  ripple or phase jumps at frame boundaries.

  For each case a least squares fit of the expected sinusoids is made to
  the steady part of the output, and we check:

    1. the SNR of the output against the fit, over the whole signal and
       for the worst frame (a phase jump or glitch at a frame boundary
       shows up as a low frame SNR)
    2. the gain of each harmonic (synthesise() uses a one sided spectrum,
       so a harmonic of amplitude A gives a sinusoid of amplitude 2A)
    3. the phase of each harmonic (the model phases apply at the centre of
       each frame's synthesis window)

  synthesise() places each harmonic in the nearest FFT bin, so harmonics
  that fall exactly on a bin are synthesised exactly, while other
  frequencies are approximated.  Both cases are tested.

  Usage: tsynth [prefix]

  With a prefix, the output and the error (output minus fit) of each case
  are also written to prefix_case.raw and prefix_case_err.raw (16 bit, 8
  kHz; the error is scaled up to half full scale).  Problems at the frame rate
  are easy to hear, and to see in a spectrogram, e.g.:

    sox -t raw -r 8000 -e signed -b 16 -c 1 prefix_one_sine_err.raw -n \
        spectrogram -o err.png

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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codec2_fft.h"
#include "defines.h"
#include "sine.h"

#define FS 8000
#define FRAMES 150 /* 1.5 seconds of 10ms frames                  */
#define SKIP 4     /* start up frames excluded from measurements  */
#define GAIN 2.0   /* expected gain, see above                    */

struct test_case {
  char *name;
  float Wo;          /* fundamental, radians/sample                 */
  int L;             /* number of harmonics                         */
  float snr_min_db;  /* pass threshold, worst frame SNR             */
  float gain_tol_db; /* pass threshold, gain error of any harmonic  */
  float phase_tol;   /* pass threshold, phase error of any harmonic */
};

static float clampf(float x) { return x < 1E-12 ? 1E-12 : x; }

static void write_raw(char *prefix, char *name, char *suffix, float x[],
                      int n) {
  char fn[256];
  snprintf(fn, sizeof(fn), "%s_%s%s.raw", prefix, name, suffix);
  for (char *p = fn + strlen(prefix); *p; p++)
    if (*p == ' ') *p = '_';
  FILE *f = fopen(fn, "wb");
  if (f == NULL) {
    fprintf(stderr, "Error opening %s\n", fn);
    exit(1);
  }
  for (int i = 0; i < n; i++) {
    float v = x[i] > 32767.0 ? 32767.0 : (x[i] < -32767.0 ? -32767.0 : x[i]);
    short s = (short)v;
    fwrite(&s, sizeof(short), 1, f);
  }
  fclose(f);
}

static int run(struct test_case *t, C2CONST *c2const, codec2_fftr_cfg fftr,
               char *prefix) {
  int n_samp = c2const->n_samp;
  int nout = FRAMES * n_samp;
  float Pn[2 * n_samp], Sn_[2 * n_samp];
  float *out = malloc(sizeof(float) * nout);
  MODEL model;

  make_synthesis_window(c2const, Pn);
  for (int i = 0; i < 2 * n_samp; i++) Sn_[i] = 0.0;

  /* contrived model: amplitudes fall with harmonic number, a fixed set of
     starting phases */
  model.Wo = t->Wo;
  model.L = t->L;
  model.voiced = 1;
  for (int l = 1; l <= t->L; l++) {
    model.A[l] = 1000.0 / l;
    model.phi[l] = 0.7 * l * l;
  }

  for (int f = 0; f < FRAMES; f++) {
    synthesise(n_samp, fftr, Sn_, &model, Pn, 1);
    for (int i = 0; i < n_samp; i++) out[f * n_samp + i] = Sn_[i];
    /* advance phases by one frame, as the decoder does */
    for (int l = 1; l <= t->L; l++)
      model.phi[l] = fmodf(model.phi[l] + l * t->Wo * n_samp, 2.0 * M_PI);
  }

  /* Least squares fit of each harmonic to the steady part of the output.
     Measured over a whole number of FFT_DEC samples, so harmonics on FFT bins
     are exactly orthogonal (and close to orthogonal otherwise). */
  int n = ((nout - SKIP * n_samp) / FFT_DEC) * FFT_DEC, st = nout - n;
  float *fit = malloc(sizeof(float) * nout);
  for (int i = 0; i < nout; i++) fit[i] = 0.0;
  float gain_min = 1E32, gain_max = 0.0, phase_err_max = 0.0;
  for (int l = 1; l <= t->L; l++) {
    double a = 0.0, b = 0.0;
    for (int i = st; i < nout; i++) {
      a += out[i] * cos(l * t->Wo * i);
      b += out[i] * sin(l * t->Wo * i);
    }
    a *= 2.0 / n;
    b *= 2.0 / n;
    for (int i = st; i < nout; i++)
      fit[i] += a * cos(l * t->Wo * i) + b * sin(l * t->Wo * i);
    float gain = sqrt(a * a + b * b) / (1000.0 / l);
    if (gain < gain_min) gain_min = gain;
    if (gain > gain_max) gain_max = gain;
    /* each frame's model phase applies at the centre of its synthesis
       window, sample n_samp-1 of the frame, so harmonic l should be
       cos(l*Wo*(i - (n_samp-1)) + phi_l), i.e. a*cos() + b*sin() with
       atan2(-b, a) = phi_l - l*Wo*(n_samp-1) */
    float expected = 0.7 * l * l - l * t->Wo * (n_samp - 1);
    float phase_err = fabsf(remainderf(atan2f(-b, a) - expected, 2.0 * M_PI));
    if (phase_err > phase_err_max) phase_err_max = phase_err;
  }

  /* SNR of output against the fit, over the whole signal and per frame */
  double s = 0.0, e = 0.0;
  float snr_frame_min = 1E32;
  for (int f = (st + n_samp - 1) / n_samp; f < FRAMES; f++) {
    double sf = 0.0, ef = 0.0;
    for (int i = f * n_samp; i < (f + 1) * n_samp; i++) {
      sf += out[i] * out[i];
      ef += (out[i] - fit[i]) * (out[i] - fit[i]);
    }
    float snr = 10.0 * log10f(clampf(sf) / clampf(ef));
    if (snr < snr_frame_min) snr_frame_min = snr;
    s += sf;
    e += ef;
  }
  float snr = 10.0 * log10f(clampf(s) / clampf(e));
  float gain_err_db = fmax(fabs(20.0 * log10(clampf(gain_max) / GAIN)),
                           fabs(20.0 * log10(clampf(gain_min) / GAIN)));

  if (prefix) {
    float *err = malloc(sizeof(float) * nout);
    /* the error is small, so scale it to a peak of half full scale */
    float peak = 1E-12;
    for (int i = 0; i < nout; i++) {
      err[i] = (i < st) ? 0.0 : out[i] - fit[i];
      if (fabsf(err[i]) > peak) peak = fabsf(err[i]);
    }
    float scale = 16384.0 / peak;
    for (int i = 0; i < nout; i++) err[i] *= scale;
    fprintf(stderr, "%s: error scaled by %5.1f dB\n", t->name,
            (double)(20.0 * log10f(scale)));
    write_raw(prefix, t->name, "", out, nout);
    write_raw(prefix, t->name, "_err", err, nout);
    free(err);
  }

  int pass = (snr_frame_min > t->snr_min_db) &&
             (gain_err_db < t->gain_tol_db) && (phase_err_max < t->phase_tol);
  printf(
      "%-10s Wo: %6.4f L: %2d SNR: %6.2f dB worst frame: %6.2f dB "
      "gain: %6.4f to %6.4f phase err: %6.4f rad %s\n",
      t->name, (double)t->Wo, t->L, (double)snr, (double)snr_frame_min,
      (double)gain_min, (double)gain_max, (double)phase_err_max,
      pass ? "PASS" : "FAIL");
  free(out);
  free(fit);
  return pass;
}

int main(int argc, char *argv[]) {
  char *prefix = (argc > 1) ? argv[1] : NULL;
  C2CONST c2const = c2const_create(FS, N_S);
  codec2_fftr_cfg fftr = codec2_fftr_alloc(FFT_DEC, 1, NULL, NULL);
  float bin = 2.0 * M_PI / FFT_DEC; /* FFT bin spacing, radians/sample */

  struct test_case cases[] = {
      /* harmonics exactly on FFT bins */
      {"one sine", 32 * bin, 1, 65.0, 0.05, 0.01},
      {"on bins", 13 * bin, 19, 65.0, 0.05, 0.01},
      /* harmonics between FFT bins, as for typical speech */
      {"low pitch", 2.0 * M_PI * 101.3 / FS, 39, 30.0, 0.5, 0.05},
      {"high pitch", 2.0 * M_PI * 233.7 / FS, 17, 30.0, 0.5, 0.05},
  };
  int ncases = sizeof(cases) / sizeof(cases[0]);
  int pass = 1;
  for (int c = 0; c < ncases; c++)
    pass &= run(&cases[c], &c2const, fftr, prefix);

  codec2_fftr_free(fftr);
  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
