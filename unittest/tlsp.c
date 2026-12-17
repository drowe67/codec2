/*---------------------------------------------------------------------------*\

  FILE........: tlsp.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  LPC -> LSP -> LPC round trip test, without quantisation.  For each set
  of LPCs checks that:

    1. lpc_to_lsp() finds all the roots
    2. the LSPs are strictly increasing in (0, pi)
    3. the LPCs from lsp_to_lpc() describe a stable filter
    4. the spectral distortion between the original and round trip
       LPC spectra is small

  The LPCs come from a speech file (analysed the same way as the
  encoder), and from a set of contrived filters that stress the root
  finder: poles close to the unit circle, closely spaced poles, and
  poles near 0 and Fs/2.

  Usage: tlsp speechFile.raw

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

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "codec2_fft.h"
#include "defines.h"
#include "lsp.h"
#include "quantise.h"
#include "sd.h"
#include "sine.h"

#define ORDER 10    /* LPC order used by the encoder              */
#define NB 5        /* root search sub-intervals, as quantise.c   */
#define DELTA 0.01  /* root search grid spacing, as quantise.c    */
#define FS 8000.0   /* sample rate                                */
#define N 80        /* frame step, 10ms                           */
#define M 320       /* analysis buffer, 40ms                      */
#define NSD FFT_ENC /* DFT size for spectral distortion           */

/* Pass thresholds.  With the encoder's root search settings above, the
   floating point reference gives a mean SD of about 0.014 dB on speech, and
   up to 0.21 dB on the contrived filters (poles near 0 and Fs/2 are the
   worst case).  The SD is set by the root search precision (it scales with
   DELTA).  For comparison, about 1 dB SD is a typical target for LSP
   quantisers. */
#define SD_MEAN_MAX_DB 0.05 /* mean spectral distortion           */
#define SD_FRAME_MAX_DB 0.5 /* worst case for any one frame       */

struct results {
  int frames, root_fails, order_fails, unstable;
  float sd_sum, sd_max;
};

/* stable if all reflection coefficients have magnitude < 1 (step down
   recursion) */
static int stable(float ak[], int order) {
  float a[order + 1], tmp[order + 1];
  for (int i = 0; i <= order; i++) a[i] = ak[i];
  for (int m = order; m >= 1; m--) {
    float k = a[m];
    if (fabsf(k) >= 1.0) return 0;
    for (int i = 1; i < m; i++) tmp[i] = (a[i] - k * a[m - i]) / (1.0 - k * k);
    for (int i = 1; i < m; i++) a[i] = tmp[i];
  }
  return 1;
}

static void round_trip(float ak[], codec2_fft_cfg fft, struct results *r,
                       char *label, int verbose) {
  float lsp[ORDER], ak2[ORDER + 1];

  r->frames++;
  int roots = lpc_to_lsp(ak, ORDER, lsp, NB, DELTA);
  if (roots != ORDER) {
    r->root_fails++;
    fprintf(stderr, "%s: found %d of %d roots\n", label, roots, ORDER);
    return;
  }
  int ordered = (lsp[0] > 0.0) && (lsp[ORDER - 1] < M_PI);
  for (int i = 1; i < ORDER; i++)
    if (lsp[i] <= lsp[i - 1]) ordered = 0;
  if (!ordered) {
    r->order_fails++;
    fprintf(stderr, "%s: LSPs not strictly increasing in (0,pi)\n", label);
  }
  lsp_to_lpc(lsp, ak2, ORDER);
  if (!stable(ak2, ORDER)) {
    r->unstable++;
    fprintf(stderr, "%s: round trip filter unstable\n", label);
  }
  float sd = sqrtf(spectral_dist(ak, ak2, ORDER, fft, NSD));
  if (verbose) printf("  %-8s SD: %8.6f dB\n", label, (double)sd);
  r->sd_sum += sd;
  if (sd > r->sd_max) r->sd_max = sd;
}

/* build LPCs from conjugate pole pairs, A(z) = prod(1 - 2r cos(w) z^-1 +
   r^2 z^-2) */
static void poles_to_lpc(float f_hz[], float radius[], int npairs, float ak[]) {
  float a[ORDER + 1] = {1.0};
  for (int p = 0; p < npairs; p++) {
    float w = 2.0 * M_PI * f_hz[p] / FS;
    float c1 = -2.0 * radius[p] * cosf(w), c2 = radius[p] * radius[p];
    for (int i = 2 * (p + 1); i >= 1; i--) {
      float prev1 = a[i - 1], prev2 = (i >= 2) ? a[i - 2] : 0.0;
      a[i] = a[i] + c1 * prev1 + c2 * prev2;
    }
  }
  for (int i = 0; i <= ORDER; i++) ak[i] = a[i];
}

/* the mean SD threshold applies to speech; the contrived filters are
   deliberately extreme so each is just checked against the frame limit */
static int report(char *name, struct results *r, int check_mean) {
  int n = r->frames - r->root_fails;
  float sd_mean = (n > 0) ? r->sd_sum / n : 0.0;
  int pass = (r->root_fails == 0) && (r->order_fails == 0) &&
             (r->unstable == 0) && (r->sd_max < SD_FRAME_MAX_DB);
  if (check_mean) pass &= (sd_mean < SD_MEAN_MAX_DB);
  printf(
      "%-9s frames: %4d root fails: %d order fails: %d unstable: %d "
      "SD mean: %8.6f dB max: %8.6f dB %s\n",
      name, r->frames, r->root_fails, r->order_fails, r->unstable,
      (double)sd_mean, (double)r->sd_max, pass ? "PASS" : "FAIL");
  return pass;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s speechFile.raw\n", argv[0]);
    exit(1);
  }
  FILE *fin = fopen(argv[1], "rb");
  if (fin == NULL) {
    fprintf(stderr, "Error opening %s\n", argv[1]);
    exit(1);
  }
  codec2_fft_cfg fft = codec2_fft_alloc(NSD, 0, NULL, NULL);

  /* LPCs from speech, from the encoder's own LPC analysis
     (speech_to_uq_lsps()).  It replaces the LSPs with default values if
     root finding fails, so the round trip uses its LPCs and finds the
     roots again here, where failures are counted. */

  struct results speech = {0};
  C2CONST c2const = c2const_create(FS, N_S);
  assert(c2const.m_pitch == M);
  float Sn[M] = {0}, w[M], ak[ORDER + 1], lsp_enc[ORDER];
  float W[FFT_ENC];
  make_analysis_window(&c2const, fft, w, W);
  short buf[N];
  char label[32];
  int frame = 0;
  while (fread(buf, sizeof(short), N, fin) == N) {
    for (int i = 0; i < M - N; i++) Sn[i] = Sn[i + N];
    for (int i = 0; i < N; i++) Sn[M - N + i] = buf[i];
    frame++;
    float E = speech_to_uq_lsps(lsp_enc, ak, Sn, w, M, ORDER);
    if (E == 0.0) continue; /* silence, no LPC analysis */
    sprintf(label, "frame %d", frame);
    round_trip(ak, fft, &speech, label, 0);
  }
  fclose(fin);

  /* contrived filters that stress the root finder */

  struct {
    char *name;
    int npairs;
    float f_hz[ORDER / 2];
    float radius[ORDER / 2];
  } filters[] = {
      {"vowel", 5, {300, 1200, 2500, 3300, 3700}, {0.97, 0.97, 0.95, 0.9, 0.9}},
      {"sharp",
       5,
       {500, 1500, 2500, 3000, 3500},
       {0.999, 0.999, 0.999, 0.999, 0.999}},
      {"close",
       5,
       {1000, 1060, 2000, 2050, 3000},
       {0.99, 0.99, 0.99, 0.99, 0.95}},
      {"edges",
       5,
       {60, 800, 2000, 3200, 3940},
       {0.995, 0.95, 0.95, 0.95, 0.995}},
      {"flat", 5, {500, 1000, 2000, 3000, 3500}, {0.3, 0.3, 0.3, 0.3, 0.3}},
  };
  int nfilters = sizeof(filters) / sizeof(filters[0]);
  struct results contrived = {0};
  for (int f = 0; f < nfilters; f++) {
    poles_to_lpc(filters[f].f_hz, filters[f].radius, filters[f].npairs, ak);
    round_trip(ak, fft, &contrived, filters[f].name, 1);
  }

  int pass = report("speech", &speech, 1);
  pass &= report("contrived", &contrived, 0);
  codec2_fft_free(fft);
  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
