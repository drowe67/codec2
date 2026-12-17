/*---------------------------------------------------------------------------*\

  FILE........: tanalysis.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  Sinusoidal analysis test.  A contrived harmonic signal with known
  fundamental Wo, amplitudes A[m] and phases phi[m] is analysed as the
  encoder does: dft_speech(), two_stage_pitch_refinement() (starting from
  an initial pitch a few samples away from the true value, as a pitch
  estimator would provide), and estimate_amplitudes().  We check:

    1. the refined pitch is close to the true pitch, and L is correct
    2. the amplitude of each harmonic is close to the true amplitude
       (estimate_amplitudes() returns half the time domain amplitude, the
       inverse of the synthesiser's one sided spectrum)
    3. the phase of each harmonic is close to the true phase at the
       centre of the analysis window, sample m_pitch/2 of the analysis
       buffer

  The pitch refinement searches in steps of 0.25 samples of pitch period.
  With the bin rounding of its harmonic sum, the refined pitch is within
  about 0.2 samples of the true pitch.  As the step is in samples, the
  relative error grows with pitch, to about 0.9% of Wo at 370 Hz, where the
  top harmonic can be 2 FFT bins off; the "top" case is the worst case found
  in a sweep of 50 to 400 Hz.  Below about 75 Hz the 279 sample analysis
  window holds fewer than two pitch periods and the harmonics are not
  resolved, so pitch and amplitude errors grow (to about 2 samples and 4 dB
  at 50 Hz); the cases start above this.  The codec drops the top
  harmonic if it is within 5% of Fs/2, so L is checked against that rule.

  The window main lobe is wider than the harmonic spacing at low pitch,
  so neighbouring harmonics leak into each other's amplitude and phase
  estimates; the thresholds of each case allow for this.  Phases are only
  checked for harmonics within 20 dB of the strongest, as leakage
  dominates the phase of weak harmonics.

  A second check uses a contrived flat spectrum (every DFT bin 1.0) to test
  the harmonic band edges used by estimate_amplitudes(): A[m]^2 is then the
  number of bins in band m, and the bands must tile the spectrum, with no
  bin counted twice or missed.  This matters for unvoiced speech, where
  energy is spread across each band.

  Usage: tanalysis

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

#include "codec2_fft.h"
#include "defines.h"
#include "sine.h"

#define FS 8000
#define PHASE_FLOOR_DB                               \
  20.0 /* phase checked for harmonics within this of \
          the strongest */

struct test_case {
  char *name;
  float f0_hz;        /* true fundamental                          */
  float start_offset; /* initial pitch error, samples              */
  float pitch_tol;    /* pass threshold, pitch error in samples    */
  float amp_tol_db;   /* pass threshold, amplitude error (any m)   */
  float phase_tol;    /* pass threshold, phase error (strong m)    */
};

/* amplitude profile: falls with frequency like voiced speech, with a
   formant-like peak */
static float amplitude(float f_hz) {
  float formant = 1.0 + 3.0 * expf(-powf((f_hz - 700.0) / 300.0, 2.0));
  return 1000.0 * formant / (1.0 + f_hz / 500.0);
}

static int run(struct test_case *t, C2CONST *c2const, codec2_fft_cfg fft) {
  int m_pitch = c2const->m_pitch;
  float w[m_pitch], W[FFT_ENC], Sn[m_pitch];
  COMP Sw[FFT_ENC];
  make_analysis_window(c2const, fft, w, W);

  /* contrived harmonic signal, harmonics up to Fs/2 */
  float Wo = 2.0 * M_PI * t->f0_hz / FS;
  int L = floorf(M_PI / Wo);
  float a[L + 1], phi[L + 1];
  for (int m = 1; m <= L; m++) {
    a[m] = amplitude(m * t->f0_hz);
    phi[m] = 0.7 * m * m;
  }
  for (int i = 0; i < m_pitch; i++) {
    Sn[i] = 0.0;
    for (int m = 1; m <= L; m++) Sn[i] += a[m] * cosf(m * Wo * i + phi[m]);
  }

  /* analyse as the encoder does, from an initial pitch estimate */
  MODEL model;
  model.Wo = 2.0 * M_PI / (FS / t->f0_hz + t->start_offset);
  dft_speech(c2const, fft, Sw, Sn, w);
  two_stage_pitch_refinement(c2const, &model, Sw);
  estimate_amplitudes(&model, Sw, W, 1);

  float pitch_err = 2.0 * M_PI / model.Wo - FS / t->f0_hz;
  /* the codec drops the top harmonic if it is within 5% of Fs/2 */
  int L_codec = L;
  if (Wo * L_codec >= 0.95 * M_PI) L_codec--;
  int L_ok = (model.L == L_codec);

  /* amplitude and phase errors, against the true values at the centre of
     the analysis window */
  float amp_err_max = 0.0, phase_err_max = 0.0, a_max = 0.0;
  for (int m = 1; m <= L; m++)
    if (a[m] > a_max) a_max = a[m];
  int nm = (model.L < L) ? model.L : L;
  for (int m = 1; m <= nm; m++) {
    float amp_err = fabs(20.0 * log10(model.A[m] / (a[m] / 2.0)));
    if (amp_err > amp_err_max) amp_err_max = amp_err;
    if (20.0 * log10f(a_max / a[m]) < PHASE_FLOOR_DB) {
      float expected = phi[m] + m * Wo * (m_pitch / 2);
      float phase_err = fabsf(remainderf(model.phi[m] - expected, 2.0 * M_PI));
      if (phase_err > phase_err_max) phase_err_max = phase_err;
    }
  }

  int pass = (fabsf(pitch_err) < t->pitch_tol) && L_ok &&
             (amp_err_max < t->amp_tol_db) && (phase_err_max < t->phase_tol);
  printf(
      "%-8s f0: %5.1f Hz pitch err: %6.3f samples L: %2d/%2d amp err: %5.2f dB "
      "phase err: %6.4f rad %s\n",
      t->name, (double)t->f0_hz, (double)pitch_err, model.L, L_codec,
      (double)amp_err_max, (double)phase_err_max, pass ? "PASS" : "FAIL");
  return pass;
}

/* flat spectrum: band m covers bins round((m-0.5)*Wo/r) up to (but not
   including) round((m+0.5)*Wo/r), so the bands tile the spectrum */
static int band_edges(float f0_hz) {
  COMP Sw[FFT_ENC];
  float W[FFT_ENC];
  for (int i = 0; i < FFT_ENC; i++) {
    Sw[i].real = 1.0;
    Sw[i].imag = 0.0;
  }
  MODEL model;
  model.Wo = 2.0 * M_PI * f0_hz / FS;
  model.L = floorf(M_PI / model.Wo);
  estimate_amplitudes(&model, Sw, W, 0);

  float r = 2.0 * M_PI / FFT_ENC;
  int first = (int)(0.5 * model.Wo / r + 0.5);
  int last = (int)((model.L + 0.5) * model.Wo / r + 0.5);
  float total = 0.0, width_err_max = 0.0;
  for (int m = 1; m <= model.L; m++) {
    float bins = model.A[m] * model.A[m];
    total += bins;
    float err = fabsf(bins - model.Wo / r);
    if (err > width_err_max) width_err_max = err;
  }
  /* bands must cover exactly the bins from first to last, and each must be
     within one bin of the harmonic spacing */
  int pass = (fabsf(total - (last - first)) < 0.5) && (width_err_max <= 1.0);
  printf("bands    f0: %5.1f Hz bins: %4.0f/%4d widest error: %4.2f bins %s\n",
         (double)f0_hz, (double)total, last - first, (double)width_err_max,
         pass ? "PASS" : "FAIL");
  return pass;
}

int main(void) {
  C2CONST c2const = c2const_create(FS, N_S);
  codec2_fft_cfg fft = codec2_fft_alloc(FFT_ENC, 0, NULL, NULL);

  struct test_case cases[] = {
      /* name, f0, start offset, pitch, amp and phase tolerances */
      {"low", 85.3, 3.4, 0.2, 1.0, 0.1},
      {"male", 121.7, -2.6, 0.2, 0.2, 0.03},
      {"female", 213.4, 2.2, 0.2, 0.2, 0.01},
      {"high", 377.9, -1.3, 0.2, 0.2, 0.01},
      {"top", 372.2, -2.93, 0.25, 0.2, 0.01},
  };
  int ncases = sizeof(cases) / sizeof(cases[0]);
  int pass = 1;
  for (int c = 0; c < ncases; c++) pass &= run(&cases[c], &c2const, fft);
  for (int c = 0; c < ncases; c++) pass &= band_edges(cases[c].f0_hz);

  codec2_fft_free(fft);
  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
