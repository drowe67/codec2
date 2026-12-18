/*---------------------------------------------------------------------------*\

  FILE........: freedv_api_internal.h
  AUTHOR......: David Rowe
  DATE CREATED: August 2014

  This declares the structure freedv.  A pointer to this structure is
  returned by the FreeDV API freedv_open() function.  The pointer is used
  by the other FreeDV API functions declared in freedv_api.h.  This
  structure is intended to be internal to the FreeDV API.  The public
  functions are declared in freedv_api.h.  Changes to this structure
  are expected.  Changes (except additions) to freedv_api.h are
  discouraged.

\*---------------------------------------------------------------------------*/

/*
  Copyright (C) 2014 David Rowe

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

#ifndef __FREEDV_API_INTERNAL__
#define __FREEDV_API_INTERNAL__

#include <stdint.h>

#include "codec2_modem_stats.h"
#include "freedv_api.h"

#ifdef __cplusplus
extern "C" {
#endif

extern char
    *rx_sync_flags_to_text[];  // converts flags above to more meaningful text

struct freedv {
  int mode;

  // states for various modules we support
  struct OFDM *ofdm;
  struct LDPC *ldpc;
  struct MODEM_STATS stats;  // working memory for when we call xxx_stats
                             // function for each demod

  int n_nom_modem_samples;  // size of tx modem sample buffers
  int n_max_modem_samples;  // make your rx modem sample buffers this big
  int n_nat_modem_samples;  // tx modem sample block length
  int modem_sample_rate;    // Caller is responsible for meeting this
  int modem_symbol_rate;

  int bits_per_modem_frame;  // number of modem payload bits in each modem frame
  uint8_t *tx_payload_bits;  // payload bits for a modem frame, one bit per char
  uint8_t *rx_payload_bits;

  /* test frame states
   * -------------------------------------------------------------------------*/

  int test_frames;  // set this to 1 to tx/rx test frames to look at bit
                    // error stats
  int total_bits;
  int total_bit_errors;
  int total_bits_coded;
  int total_bit_errors_coded;
  int total_packets;
  int total_packet_errors;

  /* Misc
   * ---------------------------------------------------------------------------------------------*/

  int frames;
  bool clip_en;  /* non-zero for modem Tx clipping to lower PAPR */
  int sync;      /* we set this when a mode is in sync */
  float snr_est; /* we set this each time the modes's demod estimates SNR */
  int nin, nin_prev;
  int verbose;

  /* useful constants for OFDM modes
   * ------------------------------------------------------------------*/

  int ofdm_bitsperpacket;
  int ofdm_bitsperframe;
  int ofdm_nuwbits;
  int ofdm_ntxtbits;
  int rx_status;

  /* interleaved LDPC OFDM states
   * ---------------------------------------------------------------------*/

  COMP *rx_syms;
  float *rx_amps;
};

void freedv_ofdm_data_open(struct freedv *f, struct freedv_advanced *adv);
void freedv_comptx_ofdm(struct freedv *f, COMP mod_out[]);
int freedv_comp_short_rx_ofdm(struct freedv *f, void *demod_in_8kHz,
                              int demod_in_is_short, float gain);

#ifdef __cplusplus
}
#endif

#endif
