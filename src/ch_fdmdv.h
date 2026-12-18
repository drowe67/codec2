/*---------------------------------------------------------------------------*\

  FILE........: ch_fdmdv.h
  AUTHOR......: David Rowe
  DATE CREATED: May 2015

  Header for the frequency shift function used by the ch channel simulation
  tool.

\*---------------------------------------------------------------------------*/

#ifndef __CH_FDMDV__
#define __CH_FDMDV__

#include "codec2_comp.h"

#define COHPSK_NOM_SAMPLES_PER_FRAME 600

void fdmdv_freq_shift_coh(COMP rx_fdm_fcorr[], COMP rx_fdm[], float foff,
                          float Fs, COMP *foff_phase_rect, int nin);

#endif
