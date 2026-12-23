/*---------------------------------------------------------------------------*\

  FILE........: tnlp.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  Non-Linear Pitch (NLP) estimator test.  Contrived harmonic signals with a
  known fundamental F0 are passed through nlp() frame by frame, as the
  encoder does, and the estimated pitch period is compared to the true
  period.  NLP only needs to be close enough for the pitch refinement that
  follows it, which searches +/- 5 samples of pitch period, so the test
  passes if the period error is less than 4 samples for every frame (after
  the start up frames).  Gross errors, such as reporting double or half the
  pitch, fail by a large margin.

  The cases are:

    1. a sweep of F0 from 80 to 400 Hz with a speech like spectrum
    2. the same sweep with the harmonics below 300 Hz removed (a missing
       fundamental, as for band limited audio)
    3. the same sweep with the 2nd harmonic 18 dB stronger than the
       spectrum envelope, which tempts the estimator to report 2F0 (the
       reference starts to fail at about 21 dB)
    4. the same sweep with every even harmonic 6 dB stronger, another
       octave trap
    5. pitch glides, rising and falling, which exercise the pitch tracking
       from the previous frame's estimate

  The harmonic phases are those of a two formant minimum phase filter, as
  for voiced speech.  NLP depends on the harmonic phases: the cross products
  that create the F0 component of the squared signal can add in anti phase
  and cancel (Rowe 1997 thesis, Section 4.6), so contrived signals with
  phases unlike speech (for example phases rising as m^2) can fail.

  NLP estimates F0 from peaks in the DFT of the squared, notch filtered and
  decimated signal, in 3.125 Hz steps.  At low F0 a step is a large change
  in pitch period, so the error grows: about 2.4 samples at 80 Hz, 3.7
  samples at 75 Hz.  Below about 70 Hz the estimate breaks down, with errors
  of tens of samples or octave errors, as the DC notch filter (pole at 0.95)
  attenuates the F0 component of the squared signal and the 40 ms window
  holds only a few pitch periods.  The sweep starts above this.

  Usage: tnlp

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

#include "defines.h"
#include "nlp.h"
#include "sine.h"

#define FS 8000
#define FRAMES 30     /* frames per F0 in the sweeps               */
#define SKIP 8        /* start up frames excluded from measurements */
#define PITCH_TOL 4.0 /* pass threshold, pitch period error, samples */
#define F0_MIN 80.0   /* sweep range, Hz                            */
#define F0_MAX 400.0
#define F0_STEP 1.13     /* not a multiple of the 3.125 Hz NLP step    */
#define GLIDE_FRAMES 200 /* 2 seconds                                  */

enum { SPEECH, MISSING_F0, STRONG_H2, STRONG_EVEN };

/* spectrum envelope: falls with frequency like voiced speech, with a
   formant-like peak */
static float amplitude(float f_hz) {
  float formant = 1.0 + 3.0 * expf(-powf((f_hz - 700.0) / 300.0, 2.0));
  return 1000.0 * formant / (1.0 + f_hz / 500.0);
}

/* phase of a two formant all pole filter (700 and 1200 Hz, pole radius
   0.95) at w radians/sample, a minimum phase response like the vocal tract */
static float phase(float w) {
  float formants_hz[2] = {700.0, 1200.0}, r = 0.95, p = 0.0;
  for (int j = 0; j < 2; j++) {
    float wf = 2.0 * M_PI * formants_hz[j] / FS;
    /* A(z) = 1 - 2r cos(wf) z^-1 + r^2 z^-2 at z = exp(jw) */
    float re = 1.0 - 2.0 * r * cosf(wf) * cosf(w) + r * r * cosf(2.0 * w);
    float im = 2.0 * r * cosf(wf) * sinf(w) - r * r * sinf(2.0 * w);
    p -= atan2f(im, re);
  }
  return p;
}

static float harmonic_amplitude(int kind, int m, float f0) {
  float a = amplitude(m * f0);
  if (kind == MISSING_F0 && m * f0 < 300.0) a = 0.0;
  if (kind == STRONG_H2 && m == 2) a *= 8.0;         /* +18 dB */
  if (kind == STRONG_EVEN && (m % 2) == 0) a *= 2.0; /* +6 dB  */
  return a;
}

/* Runs nlp() on a harmonic signal whose F0 moves from f0_start to f0_end
   (equal for a steady F0), returns the largest period error (samples) over
   the frames after start up */
static float run(C2CONST *c2const, int kind, float f0_start, float f0_end,
                 int frames) {
  int m = c2const->m_pitch, n = c2const->n_samp;
  void *nlp_states = nlp_create(c2const);
  float Sn[m], W[FFT_ENC], pitch, prev_f0 = 1.0 / P_MAX_S;
  COMP Sw[FFT_ENC]; /* not used by nlp() */
  memset(Sn, 0, sizeof(Sn));
  memset(W, 0, sizeof(W));
  memset(Sw, 0, sizeof(Sw));

  float *f0 = malloc(sizeof(float) * frames * n);
  double theta = 0.0; /* phase of the fundamental */
  float err_max = 0.0;
  for (int f = 0; f < frames; f++) {
    /* harmonic amplitudes and phases change slowly, so are set once a frame
       from the F0 at the start of the frame */
    float f0_frame = f0_start * powf(f0_end / f0_start, (float)f / frames);
    int L = floorf((FS / 2) / f0_frame);
    float a[L + 1], ph[L + 1];
    for (int k = 1; k <= L; k++) {
      a[k] = harmonic_amplitude(kind, k, f0_frame);
      ph[k] = phase(2.0 * M_PI * k * f0_frame / FS);
    }
    for (int i = 0; i < m - n; i++) Sn[i] = Sn[i + n];
    for (int i = 0; i < n; i++) {
      int t = f * n + i;
      f0[t] = f0_start * powf(f0_end / f0_start, (float)t / (frames * n));
      double s = 0.0;
      for (int k = 1; k <= L; k++) s += a[k] * cos(k * theta + ph[k]);
      theta = fmod(theta + 2.0 * M_PI * f0[t] / FS, 2.0 * M_PI);
      Sn[m - n + i] = s;
    }
    nlp(nlp_states, Sn, n, &pitch, Sw, W, &prev_f0);

    /* compare with the true period at the centre of the analysis buffer */
    int t_centre = f * n + n - m / 2;
    if (f >= SKIP) {
      float err = pitch - FS / f0[t_centre];
      if (fabsf(err) > fabsf(err_max)) err_max = err;
    }
  }
  free(f0);
  nlp_destroy(nlp_states);
  return err_max;
}

static int sweep(C2CONST *c2const, char *name, int kind) {
  float err_max = 0.0, f0_worst = 0.0;
  int fails = 0, cases = 0;
  for (float f0 = F0_MIN; f0 <= F0_MAX; f0 += F0_STEP) {
    float err = run(c2const, kind, f0, f0, FRAMES);
    cases++;
    if (fabsf(err) >= PITCH_TOL) fails++;
    if (fabsf(err) > fabsf(err_max)) {
      err_max = err;
      f0_worst = f0;
    }
  }
  int pass = (fails == 0);
  printf(
      "%-12s F0: %3.0f to %3.0f Hz cases: %3d fails: %3d worst err: %6.2f "
      "samples at %5.1f Hz %s\n",
      name, F0_MIN, F0_MAX, cases, fails, (double)err_max, (double)f0_worst,
      pass ? "PASS" : "FAIL");
  return pass;
}

static int glide(C2CONST *c2const, float f0_start, float f0_end) {
  float err = run(c2const, SPEECH, f0_start, f0_end, GLIDE_FRAMES);
  int pass = fabsf(err) < PITCH_TOL;
  printf(
      "glide        F0: %3.0f to %3.0f Hz over %d frames      worst err: "
      "%6.2f samples          %s\n",
      f0_start, f0_end, GLIDE_FRAMES, (double)err, pass ? "PASS" : "FAIL");
  return pass;
}

int main(void) {
  C2CONST c2const = c2const_create(FS, N_S);
  int pass = 1;
  pass &= sweep(&c2const, "speech", SPEECH);
  pass &= sweep(&c2const, "missing F0", MISSING_F0);
  pass &= sweep(&c2const, "strong 2F0", STRONG_H2);
  pass &= sweep(&c2const, "strong even", STRONG_EVEN);
  pass &= glide(&c2const, 100.0, 200.0);
  pass &= glide(&c2const, 200.0, 100.0);
  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
