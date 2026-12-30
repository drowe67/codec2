/*---------------------------------------------------------------------------*\

  FILE........: declick.c
  AUTHOR......: David Rowe
  DATE CREATED: 2009-09-13

  Background noise declicker.  Improves the quality of background noise
  passed through the codec, without sending any extra bits.

\*---------------------------------------------------------------------------*/

/*
  Copyright (C) 2009 David Rowe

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

#include "declick.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "codec2_comp.h"
#include "defines.h"
#include "dump.h"
#include "sine.h"

/*---------------------------------------------------------------------------*\

                                DEFINES

\*---------------------------------------------------------------------------*/

#define BG_THRESH 40.0 /* bg_est is only updated below this level, dB  */
#define BG_BETA 0.1    /* bg_est averaging filter constant            */
#define BG_MARGIN                                         \
  6.0 /* harmonics below bg_est + BG_MARGIN dB have their \
         phases randomised. */

/*---------------------------------------------------------------------------*\

  background_noise_declick()

  Speech with background noise passed through the codec tends to sound
  "clicky".  The decoder synthesises voiced speech with the zero phase
  model, a continuous phase track for every harmonic.  With high levels of
  background noise, the low level inter-formant parts of the spectrum
  contain noise rather than speech harmonics, so modelling them as voiced
  is inaccurate, and the noise is synthesised as a pulse train.

  Some codecs (like MBE) have a mixed voicing model that breaks the
  spectrum into voiced and unvoiced regions.  Several bits/frame (5-12)
  are required to transmit the frequency selective voicing information.
  Mixed excitation also requires accurate voicing estimation (parameter
  estimators always break occasionally under exceptional conditions).

  Instead, the decoder estimates the background noise level bg_est (dB)
  from the average harmonic energy of low level (< BG_THRESH dB) unvoiced
  frames, with a first order averaging filter.  In voiced frames, harmonics
  with an amplitude less than BG_MARGIN dB above bg_est are made unvoiced by
  randomising their phases.  No additional bits are transmitted.

  Known limitations:

  1/ During a long sustained vowel ("aaaaaaaahhhhhhhhh") the estimate
     might track up towards the speech level.

  2/ The estimate may not drop quickly if the background noise suddenly
     stops, or rise quickly when it starts again.

  3/ The spectrum is considered as a whole, so background noise with a
     non-flat spectrum is not handled well.  It could be broken up into
     bands, each with its own estimate.

  4/ The performance for male and female speakers with the same level of
     background noise has not been compared.  Wo sets the width of each
     harmonic band, which may affect the energy estimates.

  5/ The behaviour during long periods of unvoiced speech (e.g.
     "sshhhhhhh") has not been checked.

\*---------------------------------------------------------------------------*/

void background_noise_declick(MODEL *model, float *bg_est,
                              uint32_t *rand_state) {
  int m, uv;
  float e, thresh;

  /* determine average energy across spectrum */

  e = 1E-12;
  for (m = 1; m <= model->L; m++) e += model->A[m] * model->A[m];

  assert(e > 0.0);
  e = 10.0 * log10f(e / model->L);

  /* If beneath threshold, update bg estimate.  The idea
     of the threshold is to prevent updating during high level
     speech. */

  if ((e < BG_THRESH) && !model->voiced)
    *bg_est = *bg_est * (1.0 - BG_BETA) + e * BG_BETA;

  /* in voiced frames, make the harmonics near or below the background
     noise estimate unvoiced by randomising their phases */

  uv = 0;
  thresh = POW10F((*bg_est + BG_MARGIN) / 20.0);
  if (model->voiced)
    for (m = 1; m <= model->L; m++)
      if (model->A[m] < thresh) {
        model->phi[m] =
            (TWO_PI / CODEC2_RAND_MAX) * (float)codec2_rand(rand_state);
        uv++;
      }

#ifdef DUMP
  dump_bg(e, *bg_est, 100.0 * uv / model->L);
#endif
}
