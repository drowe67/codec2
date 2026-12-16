/*---------------------------------------------------------------------------*\

  FILE........: freedv_api.c
  AUTHOR......: David Rowe
  DATE CREATED: August 2014

  Library of API functions that implement the FreeDV API, useful for
  embedding FreeDV in other programs.  Please see:

  1. README_freedv.md
  2. Notes on function use in this file
  3. Simple demo programs in the "demo" directory
  4. The full featured command line freedv_tx.c and freedv_rx.c programs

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

#include "freedv_api.h"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codec2_ofdm.h"
#include "comp_prim.h"
#include "debug_alloc.h"
#include "freedv_api_internal.h"
#include "gp_interleaver.h"
#include "interldpc.h"
#include "mpdecode_core.h"
#include "ofdm_internal.h"

/* The API version number.  The first version is 10.  Increment if the API
   changes in a way that would require changes by the API user. */

#define VERSION 17

/*
  Version 10   Initial version August 2, 2015.

  Version 11   September 2015
               Added: freedv_zero_total_bit_errors(), freedv_get_sync()
               Changed all input and output sample rates to 8000 sps.  Rates
               for FREEDV_MODE_700 and 700B were 7500.

  Version 12   August 2018 Added OFDM configuration switch structure

  Version 13   November 2019 Removed 700 and 700B modes

  Version 14   May 2020 Number of returned speech samples can vary,  use
               freedv_get_n_max_speech_samples() to allocate buffers.

  Version 15   December 2022 Removing rarely used DPSK support which is not
               needed given fast fading modes

  Version 16   April 2024, added field to struct freedv_advanced to support
               FREEDV_MODE_DATA_CUSTOM

  Version 17   December 2026, codec2 2.0.0: removed the voice modes, VHF modes,
               FSK_LDPC and the voice API; struct freedv_advanced now has
               only the DATA_CUSTOM config field
 */

char *ofdm_statemode[] = {"search", "trial", "synced"};

char *rx_sync_flags_to_text[] = {"----", "---T", "--S-", "--ST", "-B--", "-B-T",
                                 "-BS-", "-BST", "E---", "E--T", "E-S-", "E-ST",
                                 "EB--", "EB-T", "EBS-", "EBST"};

/*---------------------------------------------------------------------------* \

  FUNCTION....: freedv_open
  AUTHOR......: David Rowe
  DATE CREATED: 3 August 2014

  Call this first to initialise.  Returns NULL if initialisation
  fails. If a malloc() or calloc() fails in general asserts() will
  fire.

\*---------------------------------------------------------------------------*/

struct freedv *freedv_open(int mode) {
  struct freedv_advanced adv = {NULL};
  return freedv_open_advanced(mode, &adv);
}

struct freedv *freedv_open_advanced(int mode, struct freedv_advanced *adv) {
  struct freedv *f;

  assert(FREEDV_PEAK == OFDM_PEAK);

  if ((FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, mode) ||
       FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, mode)) == false)
    return NULL;

  /* set everything to zero just in case */
  f = (struct freedv *)CALLOC(1, sizeof(struct freedv));
  if (f == NULL) return NULL;

  f->mode = mode;

  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, mode)) freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, mode)) freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, mode)) freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, mode)) freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, mode))
    freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, mode))
    freedv_ofdm_data_open(f, NULL);
  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, mode))
    freedv_ofdm_data_open(f, adv);

  return f;
}

/*---------------------------------------------------------------------------*\

  FUNCTION....: freedv_close
  AUTHOR......: David Rowe
  DATE CREATED: 3 August 2014

  Call to shut down a freedv instance and free memory.

\*---------------------------------------------------------------------------*/

void freedv_close(struct freedv *freedv) {
  assert(freedv != NULL);

  FREE(freedv->tx_payload_bits);
  FREE(freedv->rx_payload_bits);

  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, freedv->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, freedv->mode)) {
    FREE(freedv->rx_syms);
    FREE(freedv->rx_amps);
    FREE(freedv->ldpc);
    ofdm_destroy(freedv->ofdm);
  }

  FREE(freedv);
}

static int is_ofdm_data_mode(struct freedv *f) {
  return FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, f->mode) ||
         FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, f->mode);
}

/* pack bits */
void freedv_pack(uint8_t *bytes, uint8_t *bits, int nbits) {
  memset(bytes, 0, (nbits + 7) / 8);
  int bit = 7, byte = 0;
  for (int i = 0; i < nbits; i++) {
    bytes[byte] |= bits[i] << bit;
    bit--;
    if (bit < 0) {
      bit = 7;
      byte++;
    }
  }
}

/* unpack bits, MSB first */
void freedv_unpack(uint8_t *bits, uint8_t *bytes, int nbits) {
  int bit = 7, byte = 0;
  for (int i = 0; i < nbits; i++) {
    bits[i] = (bytes[byte] >> bit) & 0x1;
    bit--;
    if (bit < 0) {
      bit = 7;
      byte++;
    }
  }
}

/* compute the CRC16 of a frame of unpacked bits */
unsigned short freedv_crc16_unpacked(unsigned char unpacked_bits[], int nbits) {
  assert((nbits % 8) == 0);
  int nbytes = nbits / 8;
  uint8_t packed_bytes[nbytes];
  freedv_pack(packed_bytes, unpacked_bits, nbits);
  return freedv_gen_crc16(packed_bytes, nbytes);
}

/* Return non-zero if CRC16 of a frame of unpacked bits is correct */
int freedv_check_crc16_unpacked(unsigned char unpacked_bits[], int nbits) {
  assert((nbits % 8) == 0);
  int nbytes = nbits / 8;
  uint8_t packed_bytes[nbytes];
  freedv_pack(packed_bytes, unpacked_bits, nbits);
  uint16_t tx_crc16 =
      (packed_bytes[nbytes - 2] << 8) | packed_bytes[nbytes - 1];
  uint16_t rx_crc16 = freedv_crc16_unpacked(unpacked_bits, nbits - 16);
  return tx_crc16 == rx_crc16;
}

/* send raw frames of bytes, complex float output */
void freedv_rawdatacomptx(struct freedv *f, COMP mod_out[],
                          unsigned char *packed_payload_bits) {
  assert(f != NULL);

  freedv_unpack(f->tx_payload_bits, packed_payload_bits,
                f->bits_per_modem_frame);

  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, f->mode))
    freedv_comptx_ofdm(f, mod_out);
}

/* send raw frames of bytes, real short output */
void freedv_rawdatatx(struct freedv *f, short mod_out[],
                      unsigned char *packed_payload_bits) {
  assert(f != NULL);
  COMP mod_out_comp[f->n_nat_modem_samples];

  freedv_rawdatacomptx(f, mod_out_comp, packed_payload_bits);

  /* convert complex to real */
  for (int i = 0; i < f->n_nat_modem_samples; i++)
    mod_out[i] = mod_out_comp[i].real;
}

int freedv_rawdatapreamblecomptx(struct freedv *f, COMP mod_out[]) {
  assert(f != NULL);
  int npreamble_samples = 0;

  if (is_ofdm_data_mode(f)) {
    struct OFDM *ofdm = f->ofdm;
    complex float *tx_preamble = (complex float *)mod_out;
    memcpy(tx_preamble, ofdm->tx_preamble,
           sizeof(COMP) * ofdm->samplesperframe);
    ofdm_hilbert_clipper(ofdm, tx_preamble, ofdm->samplesperframe);
    npreamble_samples = ofdm->samplesperframe;
  }

  return npreamble_samples;
}

int freedv_rawdatapreambletx(struct freedv *f, short mod_out[]) {
  assert(f != NULL);
  COMP mod_out_comp[f->n_nat_modem_samples];

  int npreamble_samples = freedv_rawdatapreamblecomptx(f, mod_out_comp);
  assert(npreamble_samples <= f->n_nat_modem_samples);

  /* convert complex to real */
  for (int i = 0; i < npreamble_samples; i++) mod_out[i] = mod_out_comp[i].real;

  return npreamble_samples;
}

int freedv_rawdatapostamblecomptx(struct freedv *f, COMP mod_out[]) {
  assert(f != NULL);
  int npostamble_samples = 0;

  if (is_ofdm_data_mode(f)) {
    struct OFDM *ofdm = f->ofdm;
    complex float *tx_postamble = (complex float *)mod_out;
    memcpy(tx_postamble, ofdm->tx_postamble,
           sizeof(COMP) * ofdm->samplesperframe);
    ofdm_hilbert_clipper(ofdm, tx_postamble, ofdm->samplesperframe);
    npostamble_samples = ofdm->samplesperframe;
  }

  return npostamble_samples;
}

int freedv_rawdatapostambletx(struct freedv *f, short mod_out[]) {
  assert(f != NULL);
  COMP mod_out_comp[f->n_nat_modem_samples];

  int npostamble_samples = freedv_rawdatapostamblecomptx(f, mod_out_comp);
  assert(npostamble_samples <= f->n_nat_modem_samples);

  /* convert complex to real */
  for (int i = 0; i < npostamble_samples; i++)
    mod_out[i] = mod_out_comp[i].real;

  return npostamble_samples;
}

int freedv_nin(struct freedv *f) { return f->nin; }

/* a way to receive raw frames of bytes */
int freedv_rawdatarx(struct freedv *f, unsigned char *packed_payload_bits,
                     short demod_in[]) {
  assert(f != NULL);
  int nin = freedv_nin(f);
  assert(nin <= f->n_max_modem_samples);
  COMP demod_in_comp[f->n_max_modem_samples];

  for (int i = 0; i < nin; i++) {
    demod_in_comp[i].real = (float)demod_in[i];
    demod_in_comp[i].imag = 0.0;
  }

  return freedv_rawdatacomprx(f, packed_payload_bits, demod_in_comp);
}

/* a way to receive raw frames of bytes */
int freedv_rawdatacomprx(struct freedv *f, unsigned char *packed_payload_bits,
                         COMP demod_in[]) {
  assert(f != NULL);
  int ret = 0;
  int rx_status = 0;

  if (FDV_MODE_ACTIVE(FREEDV_MODE_DATAC0, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC1, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC3, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC4, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC13, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATAC14, f->mode) ||
      FDV_MODE_ACTIVE(FREEDV_MODE_DATA_CUSTOM, f->mode))
    rx_status = freedv_comp_short_rx_ofdm(f, (void *)demod_in, 0, 1.0f);

  if (rx_status & FREEDV_RX_BITS) {
    ret = (f->bits_per_modem_frame + 7) / 8;
    freedv_pack(packed_payload_bits, f->rx_payload_bits,
                f->bits_per_modem_frame);
  }

  /* might want to check this for errors, e.g. if reliable data is important */
  f->rx_status = rx_status;

  return ret;
}

/*---------------------------------------------------------------------------* \

  FUNCTION....: freedv_get_version
  AUTHOR......: Jim Ahlstrom
  DATE CREATED: 28 July 2015

  Return the version of the FreeDV API.  This is meant to help API
  users determine when incompatible changes have occurred.

\*---------------------------------------------------------------------------*/

int freedv_get_version(void) { return VERSION; }

/*---------------------------------------------------------------------------* \

  FUNCTION....: freedv_get_hash
  AUTHOR......: David Rowe
  DATE CREATED: July 2020

  Return the a string with the Git hash of the repo used to build this code.

\*---------------------------------------------------------------------------*/

static char git_hash[] = GIT_HASH;
char *freedv_get_hash(void) { return git_hash; }

/*---------------------------------------------------------------------------*\

  FUNCTION....: freedv_get_modem_stats
  AUTHOR......: Jim Ahlstrom
  DATE CREATED: 28 July 2015

  Return data from the modem.  The arguments are pointers to the data
  items.  The pointers can be NULL if the data item is not wanted.

\*---------------------------------------------------------------------------*/

void freedv_get_modem_stats(struct freedv *f, int *sync, float *snr_est) {
  if (sync) *sync = f->sync;
  if (snr_est) *snr_est = f->snr_est;
}

/*---------------------------------------------------------------------------*\

  FUNCTIONS...: freedv_set_*
  AUTHOR......: Jim Ahlstrom
  DATE CREATED: 28 July 2015

  Set some parameters used by FreeDV.  It is possible to write a macro
  using ## for this, but I wasn't sure it would be 100% portable.

\*---------------------------------------------------------------------------*/

void freedv_set_test_frames(struct freedv *f, int val) { f->test_frames = val; }
void freedv_set_total_bit_errors(struct freedv *f, int val) {
  f->total_bit_errors = val;
}
void freedv_set_total_bits(struct freedv *f, int val) { f->total_bits = val; }
void freedv_set_total_bit_errors_coded(struct freedv *f, int val) {
  f->total_bit_errors_coded = val;
}
void freedv_set_total_bits_coded(struct freedv *f, int val) {
  f->total_bits_coded = val;
}
void freedv_set_total_packet_errors(struct freedv *f, int val) {
  f->total_packet_errors = val;
}
void freedv_set_total_packets(struct freedv *f, int val) {
  f->total_packets = val;
}

void freedv_set_clip(struct freedv *f, bool val) {
  f->clip_en = val;
  if (is_ofdm_data_mode(f)) {
    f->ofdm->clip_en = val;
    /* really should have BPF if we clip */
    if (val) ofdm_set_tx_bpf(f->ofdm, true);
  }
}

/* Band Pass Filter to cleanup OFDM tx waveform, only supported by some modes */

void freedv_set_tx_bpf(struct freedv *f, int val) {
  if (is_ofdm_data_mode(f)) {
    ofdm_set_tx_bpf(f->ofdm, val);
  }
}

void freedv_set_verbose(struct freedv *f, int verbosity) {
  f->verbose = verbosity;
  if (is_ofdm_data_mode(f)) {
    ofdm_set_verbose(f->ofdm, f->verbose - 1);
  }
}

/*---------------------------------------------------------------------------* \

  FUNCTIONS...: freedv_set_sync
  AUTHOR......: David Rowe
  DATE CREATED: May 2018

  Extended control of sync state machines for OFDM modes.

  Ensure this is called in the same thread as freedv_rawdatarx().

\*---------------------------------------------------------------------------*/

void freedv_set_sync(struct freedv *freedv, int sync_cmd) {
  assert(freedv != NULL);

  if (freedv->ofdm != NULL) {
    ofdm_set_sync(freedv->ofdm, sync_cmd);
  }
}

// this also selects burst mode
void freedv_set_frames_per_burst(struct freedv *freedv, int framesperburst) {
  assert(freedv != NULL);
  if (freedv->ofdm != NULL) {
    // change of nomenclature as we cross into the OFDM modem layer. In the
    // OFDM modem we have packets that contain multiple "modem frames"
    ofdm_set_packets_per_burst(freedv->ofdm, framesperburst);
  }
}

/*---------------------------------------------------------------------------*\

  FUNCTIONS...: freedv_get_*
  AUTHOR......: Jim Ahlstrom
  DATE CREATED: 28 July 2015

  Get some parameters from FreeDV.

\*---------------------------------------------------------------------------*/

int freedv_get_mode(struct freedv *f) { return f->mode; }
int freedv_get_test_frames(struct freedv *f) { return f->test_frames; }
int freedv_get_modem_sample_rate(struct freedv *f) {
  return f->modem_sample_rate;
}
int freedv_get_modem_symbol_rate(struct freedv *f) {
  return f->modem_symbol_rate;
}
int freedv_get_n_max_modem_samples(struct freedv *f) {
  return f->n_max_modem_samples;
}
int freedv_get_n_nom_modem_samples(struct freedv *f) {
  return f->n_nom_modem_samples;
}
int freedv_get_n_tx_modem_samples(struct freedv *f) {
  return f->n_nat_modem_samples;
}
int freedv_get_total_bits(struct freedv *f) { return f->total_bits; }
int freedv_get_total_bit_errors(struct freedv *f) {
  return f->total_bit_errors;
}
int freedv_get_total_bits_coded(struct freedv *f) {
  return f->total_bits_coded;
}
int freedv_get_total_bit_errors_coded(struct freedv *f) {
  return f->total_bit_errors_coded;
}
int freedv_get_total_packets(struct freedv *f) { return f->total_packets; }
int freedv_get_total_packet_errors(struct freedv *f) {
  return f->total_packet_errors;
}
int freedv_get_sync(struct freedv *f) { return f->sync; }
int freedv_get_bits_per_modem_frame(struct freedv *f) {
  return f->bits_per_modem_frame;
}
int freedv_get_rx_status(struct freedv *f) { return f->rx_status; }

/*---------------------------------------------------------------------------*\

  FUNCTIONS...: freedv_set_tuning_range
  AUTHOR......: Simon Lang - DJ2LS
  DATE CREATED: 18 feb 2022
  DEFAULT.....: fmin: -50.0Hz fmax: 50.0Hz
  DESCRIPTION.:

  |<---fmin - | rx centre frequency | + fmax--->|

  Useful for handling frequency offsets,
  e.g. caused by an imprecise VFO, the trade off is more CPU power is required.

\*---------------------------------------------------------------------------*/
int freedv_set_tuning_range(struct freedv *freedv, float val_fmin,
                            float val_fmax) {
  if (is_ofdm_data_mode(freedv) &&
      (strcmp(freedv->ofdm->data_mode, "burst") == 0)) {
    freedv->ofdm->fmin = val_fmin;
    freedv->ofdm->fmax = val_fmax;
    return 1;
  } else {
    return 0;
  }
}

// Get modem status, scatter/eye diagram for plotting, other goodies
void freedv_get_modem_extended_stats(struct freedv *f,
                                     struct MODEM_STATS *stats) {
  if (is_ofdm_data_mode(f)) {
    // OFDM modem stats updated when demod runs, so copy last update
    // We need to avoid over writing the FFT states which are updated by a
    // different function
    // TODO we need a better design here: Issue #182
#ifndef __EMBEDDED__
    size_t ncopy = (void *)stats->rx_eye - (void *)stats;
    memcpy(stats, &f->stats, ncopy);
#endif
    stats->snr_est = f->snr_est;
    stats->sync = f->sync;
  }
}

int freedv_get_n_tx_preamble_modem_samples(struct freedv *f) {
  if (is_ofdm_data_mode(f)) {
    return f->ofdm->samplesperframe;
  }

  return 0;
}

int freedv_get_n_tx_postamble_modem_samples(struct freedv *f) {
  if (is_ofdm_data_mode(f)) {
    return f->ofdm->samplesperframe;
  }

  return 0;
}

// from
// http://stackoverflow.com/questions/10564491/function-to-calculate-a-crc16-checksum

unsigned short freedv_gen_crc16(unsigned char *data_p, int length) {
  unsigned char x;
  unsigned short crc = 0xFFFF;

  while (length--) {
    x = crc >> 8 ^ *data_p++;
    x ^= x >> 4;
    crc = (crc << 8) ^ ((unsigned short)(x << 12)) ^
          ((unsigned short)(x << 5)) ^ ((unsigned short)x);
  }

  return crc;
}

void freedv_ofdm_print_info(struct freedv *freedv) {
  ofdm_print_info(freedv->ofdm);
}
