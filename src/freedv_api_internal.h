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

#include "codec2_cohpsk.h"
#include "codec2_fdmdv.h"
#include "freedv_api.h"
#include "varicode.h"

#ifdef __cplusplus
extern "C" {
#endif

// identifiers for non Codec 2 Speech codecs, make sure no overlap with
// CODEC2_XXX modes

extern char
    *rx_sync_flags_to_text[];  // converts flags above to more meaningful text

struct freedv {
  int mode;

  // states for various modules we support
  struct CODEC2 *codec2;
  struct FDMDV *fdmdv;
  struct COHPSK *cohpsk;
  struct OFDM *ofdm;
  struct LDPC *ldpc;
  struct MODEM_STATS stats;  // working memory for when we call xxx_stats
                             // function for each demod

  struct quisk_cfFilter *ptFilter7500to8000;  // Filters to change to/from 7500
                                              // and 8000 sps for 700 .... 700C
  struct quisk_cfFilter *ptFilter8000to7500;

  int n_speech_samples;     // number of speech samples we need for each
                            // freedv_tx() call num of speech samples output by
                            // freedv_rx() call
  int n_nom_modem_samples;  // size of tx modem sample buffers
  int n_max_modem_samples;  // make your rx modem sample buffers this big
  int n_nat_modem_samples;  // tx modem sample block length as used by the modem
                            // before interpolation to output usually the same
                            // as n_nom_modem_samples, except for 700C
  int modem_sample_rate;    // Caller is responsible for meeting this
  int modem_symbol_rate;
  int speech_sample_rate;  // 8 kHz or 16 kHz (high fidelity)

  int bits_per_codec_frame;
  int bits_per_modem_frame;  // number of modem payload bits in each modem frame
                             // (usually compressed speech)
  int n_codec_frames;        // number of codec frames in each modem frame
  uint8_t *tx_payload_bits;  // payload bits (usually compressed speech) for a
                             // modem frame ...
  uint8_t *rx_payload_bits;  // ... one bit per char for some modes, packed for
                             // others

  /* FDMDV buffers for FreeDV 1600
   * -------------------------------------------------------------*/

  int *fdmdv_bits;
  int *fdmdv_tx_bits;
  int *fdmdv_rx_bits;

  /* test frame states
   * -------------------------------------------------------------------------*/

  int *ptest_bits_coh;
  int *ptest_bits_coh_end;

  int test_frames;  // set this baby for 1 to tx/rx test frames to look at bit
                    // error stats
  int test_frames_diversity;  // 1 -> used combined carriers for error counting
                              // on 700 waveforms
  int test_frame_sync_state;
  int test_frame_sync_state_upper;  // when test_frames_diveristy==0 we need
                                    // extra states for upper carriers
  int test_frame_count;
  int total_bits;
  int total_bit_errors;
  int total_bits_coded;
  int total_bit_errors_coded;
  int total_packets;
  int total_packet_errors;
  int sz_error_pattern;

  /* optional user defined function to pass error pattern when a test frame is
   * received */

  void *error_pattern_callback_state;
  void (*freedv_put_error_pattern)(void *error_pattern_callback_state,
                                   short error_pattern[], int sz_error_pattern);

  /* Misc
   * ---------------------------------------------------------------------------------------------*/

  int *tx_bits;
  int tx_sync_bit;
  int frames;
  bool clip_en; /* non-zero for modem Tx clipping to lower PAPR */
  int sync;     /* we set this when a mode is in sync */
  int evenframe;
  float snr_est; /* we set this each time the modes's demod estimates SNR */
  float snr_squelch_thresh;
  bool squelch_en;
  int nin, nin_prev;
  int verbose;
  float passthrough_gain;

  /* useful constants for OFDM modes
   * ------------------------------------------------------------------*/

  int ofdm_bitsperpacket;
  int ofdm_bitsperframe;
  int ofdm_nuwbits;
  int ofdm_ntxtbits;
  int rx_status;

  /* Varicode txt channel states
   * ----------------------------------------------------------------------*/

  struct VARICODE_DEC varicode_dec_states;
  short tx_varicode_bits[VARICODE_MAX_BITS];
  int nvaricode_bits;
  int varicode_bit_index;

  /* interleaved LDPC OFDM states
   * ---------------------------------------------------------------------*/

  COMP *codeword_symbols;
  float *codeword_amps;
  COMP *rx_syms;
  float *rx_amps;
  COMP *mod_out;  // output buffer of interleaved frames

  /* user defined function ptrs to produce and consume ASCII
    characters using aux txt channel */

  char (*freedv_get_next_tx_char)(void *callback_state);
  void (*freedv_put_next_rx_char)(void *callback_state, char c);
  void (*freedv_put_next_rx_symbol)(void *callback_state, _Complex float sym,
                                    float amp);
  void *callback_state;
  void *callback_state_sym;
};

// open function for each mode

void freedv_1600_open(struct freedv *f);
void freedv_700c_open(struct freedv *f);
void freedv_ofdm_voice_open(struct freedv *f, char *mode);
void freedv_ofdm_data_open(struct freedv *f, struct freedv_advanced *adv);

// each mode has tx and rx functions in various flavours for real and complex
// valued samples

void freedv_comptx_fdmdv_1600(struct freedv *f, COMP mod_out[]);
int freedv_comprx_fdmdv_1600(struct freedv *f, COMP demod_in[]);

void freedv_comptx_700c(struct freedv *f, COMP mod_out[]);
int freedv_comprx_700c(struct freedv *f, COMP demod_in_8kHz[]);

void freedv_comptx_ofdm(struct freedv *f, COMP mod_out[]);
int freedv_comp_short_rx_ofdm(struct freedv *f, void *demod_in_8kHz,
                              int demod_in_is_short, float gain);

int freedv_bits_to_speech(struct freedv *f, short speech_out[],
                          short demod_in[], int rx_status);

// for the reliable text protocol we need to pass symbols back rather than text
typedef void (*freedv_callback_rx_sym)(void *, _Complex float, float);
void freedv_set_callback_txt_sym(struct freedv *freedv,
                                 freedv_callback_rx_sym rx,
                                 void *callback_state);

#ifdef __cplusplus
}
#endif

#endif
