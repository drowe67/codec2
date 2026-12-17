/*---------------------------------------------------------------------------*\

  FILE........: tquant.c
  AUTHOR......: David Rowe
  DATE CREATED: December 2026

  Quantiser round trip tests.  Each quantiser is checked by decoding
  indexes to values, encoding those values, and comparing the indexes:

    1. scalar quantisers (Wo linear, energy, LSPs, 700C Wo and energy):
       every index round trips, the decoded values increase with the index,
       and random values in range are quantised to within half a step
    2. differential LSPs (3200): random index vectors round trip, which
       checks the encoder's closed loop predictor matches the decoder
    3. joint Wo/energy VQ (2400, 1400, 1200): from the same predictor state,
       every index round trips (except for energies below -20 dB, see
       woe()), which checks the encoder and decoder update their predictor
       states the same way
    4. multi stage VQs (LSP VQ, 700C VQ): the stages are searched one at a
       time (or with an m-best search), so a codevector combination is not
       always recovered exactly.  We check stage 1 codevectors are found
       (for the 700C VQ, the encoder does at least as well as the stage 1
       codevector plus the smallest stage 2 vector), the fraction of random
       combinations recovered exactly (about 99% for 700C, 60% for the LSP
       VQ), and for 700C the m-best search error on noisy vectors compared
       to an exhaustive search
    5. bit packing: random fields round trip through pack()/unpack() in
       natural and Gray code, consecutive Gray coded values differ in one
       bit, and a known answer checks the bit order (MSB first)

  The differential LSPs are also checked with inputs off the quantiser grid
  (which separates a closed loop predictor from an open loop one), and the
  VQ decoders are checked against the encoders.

  Usage: tquant [mode]

  With a mode (e.g. 3200 or 700C), only the checks for the quantisers used
  by that mode are run.  Bit packing is used by all modes.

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
#include "newamp1.h"
#include "quantise.h"
#include "sine.h"

#define FS 8000
#define NRAND 1000 /* random trials per check */

/* modes that use the current check, printed with each result */
static char *modes_now = "";

static int report(char *name, int pass, char *detail) {
  printf("%-22s %-22s %-58s %s\n", name, modes_now, detail,
         pass ? "PASS" : "FAIL");
  return pass;
}

/* a simple generator for the 700C search check, so its vectors don't
   depend on the other checks and can be reproduced in other languages */
static unsigned long lcg_state = 1;
static float lcg_uniform(float lo, float hi) {
  lcg_state = lcg_state * 1103515245 + 12345;
  return lo + (hi - lo) * ((lcg_state / 65536) % 32768) / 32767.0;
}

static float uniform(float lo, float hi) {
  return lo + (hi - lo) * (float)rand() / RAND_MAX;
}

/* 1. scalar quantisers -------------------------------------------------- */

/* decode/encode wrappers so the scalar checks can be shared */
static C2CONST c2const;
static float dec_Wo(int i) { return decode_Wo(&c2const, i, WO_BITS); }
static int enc_Wo(float x) { return encode_Wo(&c2const, x, WO_BITS); }
static float dec_logWo6(int i) { return decode_log_Wo(&c2const, i, 6); }
static int enc_logWo6(float x) { return encode_log_Wo(&c2const, x, 6); }
static float dec_E(int i) { return 10.0 * log10f(decode_energy(i, E_BITS)); }
static int enc_E(float x) {
  return encode_energy(powf(10.0, x / 10.0), E_BITS);
}

/* every index round trips, decoded values increase, and values in range
   are quantised to the nearest level */
static int scalar(char *name, float (*dec)(int), int (*enc)(float), int levels,
                  int log_domain) {
  int fails = 0, nonmono = 0, notnearest = 0;
  for (int i = 0; i < levels; i++) {
    if (enc(dec(i)) != i) fails++;
    if (i && dec(i) <= dec(i - 1)) nonmono++;
  }
  float lo = dec(0), hi = dec(levels - 1);
  for (int n = 0; n < NRAND; n++) {
    float x = log_domain ? expf(uniform(logf(lo), logf(hi))) : uniform(lo, hi);
    float xq = dec(enc(x));
    /* nearest: no other level is closer (log distance for log quantisers) */
    for (int i = 0; i < levels; i++) {
      float d = log_domain ? fabsf(logf(dec(i) / x)) : fabsf(dec(i) - x);
      float dq = log_domain ? fabsf(logf(xq / x)) : fabsf(xq - x);
      if (d < dq - 1E-4 * (log_domain ? 1.0 : fabsf(hi - lo))) {
        notnearest++;
        break;
      }
    }
  }
  char detail[80];
  snprintf(detail, sizeof(detail),
           "levels: %3d index fails: %d non-monotonic: %d not nearest: %d",
           levels, fails, nonmono, notnearest);
  return report(name, !fails && !nonmono && !notnearest, detail);
}

/* scalar codebooks (LSPs, 700C energy) via quantise() */
static int scalar_cb(char *name, const struct lsp_codebook *cb, int n) {
  int fails = 0, nonmono = 0;
  float w[1] = {1.0}, se;
  for (int c = 0; c < n; c++) {
    for (int i = 0; i < cb[c].m; i++) {
      float x = cb[c].cb[i];
      if (quantise(cb[c].cb, &x, w, 1, cb[c].m, &se) != i) fails++;
      if (i && cb[c].cb[i] <= cb[c].cb[i - 1]) nonmono++;
    }
  }
  char detail[80];
  snprintf(detail, sizeof(detail),
           "codebooks: %2d index fails: %d non-monotonic: %d", n, fails,
           nonmono);
  return report(name, !fails && !nonmono, detail);
}

/* 2. differential LSPs -------------------------------------------------- */

static int lspd(void) {
  int fails = 0;
  for (int n = 0; n < NRAND; n++) {
    int ind[LPC_ORD], ind2[LPC_ORD];
    float lsp[LPC_ORD];
    for (int i = 0; i < LPC_ORD; i++) ind[i] = rand() % lsp_cbd[i].m;
    decode_lspds_scalar(lsp, ind, LPC_ORD);
    encode_lspds_scalar(ind2, lsp, LPC_ORD);
    if (memcmp(ind, ind2, sizeof(ind))) fails++;
  }
  /* LSPs perturbed off the quantiser grid by up to 0.4 of a step: the
     closed loop predictor (each difference taken from the previous
     quantised LSP) still finds the same indexes, an open loop one does not */
  int perturbed_fails = 0;
  for (int n = 0; n < NRAND; n++) {
    int ind[LPC_ORD], ind2[LPC_ORD];
    float lsp[LPC_ORD];
    for (int i = 0; i < LPC_ORD; i++) ind[i] = 1 + rand() % (lsp_cbd[i].m - 2);
    decode_lspds_scalar(lsp, ind, LPC_ORD);
    for (int i = 0; i < LPC_ORD; i++) {
      const float *cb = lsp_cbd[i].cb;
      float step =
          fminf(cb[ind[i] + 1] - cb[ind[i]], cb[ind[i]] - cb[ind[i] - 1]);
      lsp[i] += (M_PI / 4000.0) * uniform(-0.4, 0.4) * step;
    }
    encode_lspds_scalar(ind2, lsp, LPC_ORD);
    if (memcmp(ind, ind2, sizeof(ind))) perturbed_fails++;
  }
  char detail[80];
  snprintf(detail, sizeof(detail),
           "index vectors: %d fails: %d perturbed fails: %d", NRAND, fails,
           perturbed_fails);
  return report("LSP differential", !fails && !perturbed_fails, detail);
}

/* 3. joint Wo/energy VQ, with predictor state --------------------------- */

static int woe(void) {
  int fails = 0, tested = 0;
  int m = ge_cb[0].m;
  for (int s = 0; s < 20; s++) {
    /* a realistic predictor state, from decoding random indexes */
    float xq_state[2] = {0.0, 0.0};
    MODEL model;
    float e;
    for (int k = 0; k < 5 + s; k++)
      decode_WoE(&c2const, &model, &e, xq_state, rand() % m);
    for (int n = 0; n < m; n++) {
      float xq_dec[2] = {xq_state[0], xq_state[1]};
      float xq_enc[2] = {xq_state[0], xq_state[1]};
      decode_WoE(&c2const, &model, &e, xq_dec, n);
      /* skip if the decoder clamped Wo, the encoder can't know */
      float Wo_unclamped = powf(2.0, xq_dec[0]) * (M_PI * 50.0) / 4000.0;
      if (fabsf(Wo_unclamped - model.Wo) > 1E-6) continue;
      /* the encoder adds 1E-4 to the energy before taking the log (to avoid
         log(0)), so very low energies (well below one LSB of 16 bit speech)
         don't round trip; skip those where it changes the energy by more
         than 0.05 dB */
      if (e < 1E-2) continue;
      tested++;
      int n2 = encode_WoE(&model, e, xq_enc);
      if ((n2 != n) || fabsf(xq_enc[0] - xq_dec[0]) > 1E-4 ||
          fabsf(xq_enc[1] - xq_dec[1]) > 1E-2)
        fails++;
    }
  }
  char detail[80];
  snprintf(detail, sizeof(detail), "states: 20 indexes tested: %d fails: %d",
           tested, fails);
  return report("Wo/energy joint VQ", !fails && tested > 0, detail);
}

/* 4. multi stage VQs ---------------------------------------------------- */

static int lsp_vq(void) {
  int fails = 0;
  int m = lsp_cbjmv[0].m;
  for (int n = 0; n < m; n++) {
    int ind[3];
    float x[LPC_ORD], xq[LPC_ORD];
    for (int i = 0; i < LPC_ORD; i++) x[i] = lsp_cbjmv[0].cb[LPC_ORD * n + i];
    encode_lsps_vq(ind, x, xq, LPC_ORD);
    if (ind[0] != n) fails++;
  }
  /* random combinations of all three stages: the decoder must rebuild the
     input when the encoder recovers the indexes */
  int exact = 0, dec_fails = 0;
  int m2 = lsp_cbjmv[1].m, m3 = lsp_cbjmv[2].m;
  for (int n = 0; n < NRAND; n++) {
    int i1 = rand() % m, i2 = rand() % m2, i3 = rand() % m3, ind[3];
    float x[LPC_ORD], xq[LPC_ORD], xd[LPC_ORD];
    for (int i = 0; i < LPC_ORD; i++) x[i] = lsp_cbjmv[0].cb[LPC_ORD * i1 + i];
    for (int i = 0; i < LPC_ORD / 2; i++) {
      x[2 * i] += lsp_cbjmv[1].cb[LPC_ORD / 2 * i2 + i];
      x[2 * i + 1] += lsp_cbjmv[2].cb[LPC_ORD / 2 * i3 + i];
    }
    encode_lsps_vq(ind, x, xq, LPC_ORD);
    decode_lsps_vq(ind, xd, LPC_ORD, 3);
    if (ind[0] == i1 && ind[1] == i2 && ind[2] == i3) {
      exact++;
      for (int i = 0; i < LPC_ORD; i++)
        if (fabsf(xd[i] - x[i]) > 1E-5) {
          dec_fails++;
          break;
        }
    }
  }
  char detail[80];
  snprintf(detail, sizeof(detail),
           "stage 1 fails: %d recovered: %4.1f%% decode fails: %d", fails,
           100.0 * exact / NRAND, dec_fails);
  return report("LSP VQ", !fails && !dec_fails && exact > 0.5 * NRAND, detail);
}

static int newamp1_vq(void) {
  int K = NEWAMP1_K, m1 = newamp1vq_cb[0].m, m2 = newamp1vq_cb[1].m;
  int stage1_fails = 0, exact = 0, dec_fails = 0;
  /* stage 2 has no zero vector, so for a stage 1 codevector the best the
     search can do is that codevector plus the smallest stage 2 vector */
  float e2_min = 1E32;
  for (int j = 0; j < m2; j++) {
    float e2 = 0.0;
    for (int k = 0; k < K; k++)
      e2 += newamp1vq_cb[1].cb[K * j + k] * newamp1vq_cb[1].cb[K * j + k];
    if (e2 < e2_min) e2_min = e2;
  }
  for (int n = 0; n < m1; n++) {
    int ind[2];
    float x[K], xq[K];
    for (int k = 0; k < K; k++) x[k] = newamp1vq_cb[0].cb[K * n + k];
    float mse = rate_K_mbest_encode(ind, x, xq, K, NEWAMP1_VQ_MBEST_DEPTH);
    if (mse > e2_min + 1E-4) stage1_fails++;
  }
  for (int n = 0; n < NRAND; n++) {
    int i1 = rand() % m1, i2 = rand() % m2, ind[2];
    float x[K], xq[K];
    for (int k = 0; k < K; k++)
      x[k] = newamp1vq_cb[0].cb[K * i1 + k] + newamp1vq_cb[1].cb[K * i2 + k];
    float mse = rate_K_mbest_encode(ind, x, xq, K, NEWAMP1_VQ_MBEST_DEPTH);
    if (mse < 1E-6) exact++;
    /* the decoder rebuilds the encoder's quantised vector */
    float rate_K_vec_[K], no_mean_[K], mean_, freqs[K];
    int ind4[4] = {ind[0], ind[1], 0, 0};
    for (int k = 0; k < K; k++) freqs[k] = 0.0;
    newamp1_indexes_to_rate_K_vec(rate_K_vec_, no_mean_, freqs, K, &mean_, ind4,
                                  NULL, 0);
    for (int k = 0; k < K; k++)
      if (fabsf(no_mean_[k] - xq[k]) > 1E-4) {
        dec_fails++;
        break;
      }
  }
  /* noisy vectors (codevector pairs plus up to +/-1.5 dB per element): the
     total squared error (dB^2, over all elements and vectors) of the m-best
     search, as a ratio of the total for the best pairs found by an
     exhaustive search.  For this set of 300 vectors the reference (depth 5)
     gives 1.13 (RMS error 0.92 dB per element, against 0.87 dB for the
     optimum), a depth 3 search 1.18 and a depth 1 search 1.38 (1.02 dB).
     The threshold catches a much reduced search, not a small reduction. */
  const float *c1 = newamp1vq_cb[0].cb, *c2 = newamp1vq_cb[1].cb;
  double se = 0.0, se_best = 0.0;
  int nnoisy = 300;
  lcg_state = 1;
  for (int n = 0; n < nnoisy; n++) {
    int i1 = (int)lcg_uniform(0, m1 - 0.01),
        i2 = (int)lcg_uniform(0, m2 - 0.01);
    int ind[2];
    float x[K], xq[K];
    for (int k = 0; k < K; k++)
      x[k] = c1[K * i1 + k] + c2[K * i2 + k] + lcg_uniform(-1.5, 1.5);
    se += rate_K_mbest_encode(ind, x, xq, K, NEWAMP1_VQ_MBEST_DEPTH);
    float best = 1E32;
    for (int a = 0; a < m1; a++)
      for (int b = 0; b < m2; b++) {
        float e = 0.0;
        for (int k = 0; k < K; k++) {
          float d = x[k] - c1[K * a + k] - c2[K * b + k];
          e += d * d;
        }
        if (e < best) best = e;
      }
    se_best += best;
  }
  double ratio = se / se_best;
  char detail[80];
  snprintf(detail, sizeof(detail),
           "stage 1 fails: %d recovered: %4.1f%% decode fails: %d",
           stage1_fails, 100.0 * exact / NRAND, dec_fails);
  report("700C VQ", !stage1_fails && !dec_fails && exact > 0.9 * NRAND, detail);
  snprintf(detail, sizeof(detail),
           "vectors: %d error: %5.3f x optimum (RMS %4.2f/%4.2f dB)", nnoisy,
           ratio, sqrt(se / (nnoisy * K)), sqrt(se_best / (nnoisy * K)));
  return report("700C VQ search", ratio < 1.2, detail) && !stage1_fails &&
         !dec_fails && exact > 0.9 * NRAND;
}

/* 5. bit packing --------------------------------------------------------- */

static int packing(void) {
  int fails = 0, gray_fails = 0;
  for (int gray = 0; gray <= 1; gray++) {
    for (int n = 0; n < NRAND; n++) {
      unsigned char bits[32];
      int width[16], val[16];
      unsigned int nbit = 0;
      memset(bits, 0, sizeof(bits));
      for (int f = 0; f < 16; f++) {
        width[f] = 1 + rand() % 12;
        val[f] = rand() % (1 << width[f]);
        pack_natural_or_gray(bits, &nbit, val[f], width[f], gray);
      }
      nbit = 0;
      for (int f = 0; f < 16; f++)
        if (unpack_natural_or_gray(bits, &nbit, width[f], gray) != val[f])
          fails++;
    }
  }
  /* consecutive Gray coded values differ in one bit */
  for (int v = 0; v < 127; v++) {
    unsigned char b1[2] = {0}, b2[2] = {0};
    unsigned int n1 = 0, n2 = 0;
    pack_natural_or_gray(b1, &n1, v, 7, 1);
    pack_natural_or_gray(b2, &n2, v + 1, 7, 1);
    if (__builtin_popcount((b1[0] ^ b2[0]) & 0xfe) != 1) gray_fails++;
  }
  /* known answer: fields are packed MSB first, so 3 bits of 5 (101) then 5
     bits of 3 (00011) give 0xa3, and in Gray code 5 -> 111, 3 -> 00010 give
     0xe2 */
  unsigned char kb[2] = {0}, kg[2] = {0};
  unsigned int nb = 0, ng = 0;
  pack_natural_or_gray(kb, &nb, 5, 3, 0);
  pack_natural_or_gray(kb, &nb, 3, 5, 0);
  pack_natural_or_gray(kg, &ng, 5, 3, 1);
  pack_natural_or_gray(kg, &ng, 3, 5, 1);
  int known = (kb[0] == 0xa3) && (kg[0] == 0xe2);
  char detail[80];
  snprintf(detail, sizeof(detail),
           "field fails: %d Gray adjacency fails: %d known answer: %s", fails,
           gray_fails, known ? "ok" : "wrong");
  return report("bit packing", !fails && !gray_fails && known, detail);
}

/* run a check if it applies to the selected mode (or no mode selected) */
static char *mode_sel = NULL;
static int want(char *modes) {
  modes_now = modes;
  return (mode_sel == NULL) || !strcmp(modes, "all") ||
         (strstr(modes, mode_sel) != NULL);
}

int main(int argc, char *argv[]) {
  if (argc > 1) mode_sel = argv[1];
  c2const = c2const_create(FS, N_S);
  srand(1);
  int pass = 1;
  if (want("3200 1600 1300"))
    pass &= scalar("Wo linear 7 bit", dec_Wo, enc_Wo, 1 << WO_BITS, 0);
  if (want("3200 1600 1300"))
    pass &= scalar("energy", dec_E, enc_E, 1 << E_BITS, 0);
  if (want("3200")) pass &= lspd();
  if (want("2400 1600 1400 1300"))
    pass &= scalar_cb("LSP scalar", lsp_cb, LPC_ORD);
  if (want("2400 1400 1200")) pass &= woe();
  if (want("1200")) pass &= lsp_vq();
  if (want("700C"))
    pass &= scalar("Wo log 6 bit", dec_logWo6, enc_logWo6, 64, 1);
  if (want("700C")) pass &= scalar_cb("700C energy", newamp1_energy_cb, 1);
  if (want("700C")) pass &= newamp1_vq();
  if (want("all")) pass &= packing();
  printf("%s\n", pass ? "PASS" : "FAIL");
  return pass ? 0 : 1;
}
