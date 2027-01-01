/*---------------------------------------------------------------------------*\

  FILE........: freedv_700.c
  AUTHOR......: David Rowe
  DATE CREATED: May 2020

  Functions that implement the FreeDV OFDM data modes.

\*---------------------------------------------------------------------------*/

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
#include "filter.h"
#include "freedv_api.h"
#include "freedv_api_internal.h"
#include "gp_interleaver.h"
#include "interldpc.h"
#include "ldpc_codes.h"
#include "mpdecode_core.h"
#include "ofdm_internal.h"

extern char *ofdm_statemode[];

// open function for OFDM data modes
void freedv_ofdm_data_open(struct freedv *f, struct freedv_advanced *adv) {
  struct OFDM_CONFIG ofdm_config;
  char mode[32];
  if (f->mode == FREEDV_MODE_DATAC0) strcpy(mode, "datac0");
  if (f->mode == FREEDV_MODE_DATAC1) strcpy(mode, "datac1");
  if (f->mode == FREEDV_MODE_DATAC3) strcpy(mode, "datac3");
  if (f->mode == FREEDV_MODE_DATAC4) strcpy(mode, "datac4");
  if (f->mode == FREEDV_MODE_DATAC13) strcpy(mode, "datac13");
  if (f->mode == FREEDV_MODE_DATAC14) strcpy(mode, "datac14");
  if (f->mode == FREEDV_MODE_DATA_CUSTOM) {
    assert(adv != NULL);
    assert(adv->config != NULL);
    memcpy(&ofdm_config, (struct OFDM_CONFIG *)adv->config,
           sizeof(struct OFDM_CONFIG));
  } else {
    ofdm_init_mode(mode, &ofdm_config);
  }
  f->ofdm = ofdm_create(&ofdm_config);
  assert(f->ofdm != NULL);

  // LDPC set up
  f->ldpc = (struct LDPC *)MALLOC(sizeof(struct LDPC));
  assert(f->ldpc != NULL);
  ldpc_codes_setup(f->ldpc, f->ofdm->codename);
  ldpc_mode_specific_setup(f->ofdm, f->ldpc);
#ifdef __EMBEDDED__
  f->ldpc->max_iter = 10; /* limit LDPC decoder iterations to limit CPU load */
#endif

  // useful constants
  f->ofdm_bitsperpacket = ofdm_get_bits_per_packet(f->ofdm);
  f->ofdm_bitsperframe = ofdm_get_bits_per_frame(f->ofdm);
  f->ofdm_nuwbits = ofdm_config.nuwbits;
  f->ofdm_ntxtbits = ofdm_config.txtbits;

  /* payload bits per FreeDV API "frame".  In OFDM modem nomenclature this is
     the number of payload data bits per packet, or the number of data bits in
     a LDPC codeword */
  f->bits_per_modem_frame = f->ldpc->data_bits_per_frame;

  // buffers for received symbols for one packet/LDPC codeword - may span many
  // OFDM modem frames
  int Nsymsperpacket = ofdm_get_bits_per_packet(f->ofdm) / f->ofdm->bps;
  f->rx_syms = (COMP *)MALLOC(sizeof(COMP) * Nsymsperpacket);
  assert(f->rx_syms != NULL);
  f->rx_amps = (float *)MALLOC(sizeof(float) * Nsymsperpacket);
  assert(f->rx_amps != NULL);
  for (int i = 0; i < Nsymsperpacket; i++) {
    f->rx_syms[i].real = f->rx_syms[i].imag = 0.0;
    f->rx_amps[i] = 0.0;
  }

  f->nin = f->nin_prev = ofdm_get_nin(f->ofdm);
  f->n_nat_modem_samples = ofdm_get_samples_per_packet(f->ofdm);
  f->n_nom_modem_samples = ofdm_get_samples_per_frame(f->ofdm);
  /* in burst mode we might jump a preamble frame */
  f->n_max_modem_samples = 2 * ofdm_get_max_samples_per_frame(f->ofdm);
  f->modem_sample_rate = f->ofdm->config.fs;

  // Note inconsistency: freedv API modem "frame" is a OFDM modem packet
  f->tx_payload_bits = (unsigned char *)MALLOC(f->bits_per_modem_frame);
  assert(f->tx_payload_bits != NULL);
  f->rx_payload_bits = (unsigned char *)MALLOC(f->bits_per_modem_frame);
  assert(f->rx_payload_bits != NULL);
}

/* raw data, complex OFDM modulation out */
void freedv_comptx_ofdm(struct freedv *f, COMP mod_out[]) {
  int i;

  /* data modes don't use the txt bits, send zeros if a config has any */
  uint8_t txt_bits[f->ofdm_ntxtbits > 0 ? f->ofdm_ntxtbits : 1];
  if (f->ofdm_ntxtbits > 0) memset(txt_bits, 0, f->ofdm_ntxtbits);

  /* optionally replace payload bits with test frames known to rx */
  if (f->test_frames) {
    uint8_t payload_data_bits[f->bits_per_modem_frame];
    ofdm_generate_payload_data_bits(payload_data_bits, f->bits_per_modem_frame);

    for (i = 0; i < f->bits_per_modem_frame; i++) {
      f->tx_payload_bits[i] = payload_data_bits[i];
    }
  }

  /* OK now ready to LDPC encode, interleave, and OFDM modulate */
  ofdm_ldpc_interleave_tx(f->ofdm, f->ldpc, (complex float *)mod_out,
                          f->tx_payload_bits, txt_bits);
}

/*
  OFDM demod function that can support complex (float) or real (short)
  samples.  The real short samples are useful for low memory platforms such as
  microcontrollers.
*/

int freedv_comp_short_rx_ofdm(struct freedv *f, void *demod_in_8kHz,
                              int demod_in_is_short, float gain) {
  int i;
  struct OFDM *ofdm = f->ofdm;
  struct LDPC *ldpc = f->ldpc;

  /* useful constants */
  int Nbitsperframe = ofdm_get_bits_per_frame(ofdm);
  int Nbitsperpacket = ofdm_get_bits_per_packet(ofdm);
  int Nsymsperframe = Nbitsperframe / ofdm->bps;
  int Nsymsperpacket = Nbitsperpacket / ofdm->bps;
  int Npayloadbitsperpacket = Nbitsperpacket - ofdm->nuwbits - ofdm->ntxtbits;
  int Npayloadsymsperpacket = Npayloadbitsperpacket / ofdm->bps;
  int Ndatabitsperpacket = ldpc->data_bits_per_frame;

  complex float *rx_syms = (complex float *)f->rx_syms;
  float *rx_amps = f->rx_amps;

  int rx_bits[Nbitsperframe];
  short txt_bits[f->ofdm_ntxtbits > 0 ? f->ofdm_ntxtbits : 1];
  COMP payload_syms[Npayloadsymsperpacket];
  float payload_amps[Npayloadsymsperpacket];

  int Nerrs_raw = 0;
  int Nerrs_coded = 0;
  int iter = 0;
  int parityCheckCount = 0;
  uint8_t rx_uw[f->ofdm_nuwbits];

  float new_gain = gain / f->ofdm->amp_scale;

  assert((demod_in_is_short == 0) || (demod_in_is_short == 1));

  int rx_status = 0;
  float EsNo = 3.0; /* further work: estimate this properly from signal */
  f->sync = 0;

  /* looking for OFDM modem sync */
  if (ofdm->sync_state == search) {
    if (demod_in_is_short)
      ofdm_sync_search_shorts(f->ofdm, (short *)demod_in_8kHz, new_gain);
    else
      ofdm_sync_search(f->ofdm, (COMP *)demod_in_8kHz);
    f->snr_est = -5.0;
  }

  if ((ofdm->sync_state == synced) || (ofdm->sync_state == trial)) {
    /* OK we have OFDM modem sync */
    rx_status |= FREEDV_RX_SYNC;
    if (ofdm->sync_state == trial) rx_status |= FREEDV_RX_TRIAL_SYNC;
    if (demod_in_is_short)
      ofdm_demod_shorts(ofdm, rx_bits, (short *)demod_in_8kHz, new_gain);
    else
      ofdm_demod(ofdm, rx_bits, (COMP *)demod_in_8kHz);

    /* accumulate a buffer of data symbols for this packet */
    for (i = 0; i < Nsymsperpacket - Nsymsperframe; i++) {
      rx_syms[i] = rx_syms[i + Nsymsperframe];
      rx_amps[i] = rx_amps[i + Nsymsperframe];
    }
    memcpy(&rx_syms[Nsymsperpacket - Nsymsperframe], ofdm->rx_np,
           sizeof(complex float) * Nsymsperframe);
    memcpy(&rx_amps[Nsymsperpacket - Nsymsperframe], ofdm->rx_amp,
           sizeof(float) * Nsymsperframe);

    /* look for UW as frames enter packet buffer, note UW may span several
     * modem frames */
    int st_uw = Nsymsperpacket - ofdm->nuwframes * Nsymsperframe;
    ofdm_extract_uw(ofdm, &rx_syms[st_uw], &rx_amps[st_uw], rx_uw);

    // update some FreeDV API level stats
    f->sync = 1;

    if (ofdm->modem_frame == (ofdm->np - 1)) {
      /* we have received enough modem frames to complete packet and run LDPC
       * decoder */
      int txt_sym_index = 0;
      ofdm_disassemble_qpsk_modem_packet_with_text_amps(
          ofdm, rx_syms, rx_amps, payload_syms, payload_amps, txt_bits,
          &txt_sym_index);

      COMP payload_syms_de[Npayloadsymsperpacket];
      float payload_amps_de[Npayloadsymsperpacket];
      gp_deinterleave_comp(payload_syms_de, payload_syms,
                           Npayloadsymsperpacket);
      gp_deinterleave_float(payload_amps_de, payload_amps,
                            Npayloadsymsperpacket);

      float llr[Npayloadbitsperpacket];
      uint8_t decoded_codeword[ldpc->ldpc_coded_bits_per_frame];
      symbols_to_llrs(llr, payload_syms_de, payload_amps_de, EsNo,
                      ofdm->mean_amp, Npayloadsymsperpacket);
      ldpc_decode_frame(ldpc, &parityCheckCount, &iter, decoded_codeword, llr);
      // iter = run_ldpc_decoder(ldpc, decoded_codeword, llr,
      // &parityCheckCount);
      memcpy(f->rx_payload_bits, decoded_codeword, Ndatabitsperpacket);

      if (strlen(ofdm->data_mode)) {
        // we need a valid CRC to declare a data packet valid
        if (freedv_check_crc16_unpacked(f->rx_payload_bits, Ndatabitsperpacket))
          rx_status |= FREEDV_RX_BITS;
        else
          rx_status |= FREEDV_RX_BIT_ERRORS;
      } else {
        // configs without a data_mode pass every packet through, but flag
        // packets with possible errors
        rx_status |= FREEDV_RX_BITS;
        if (parityCheckCount != ldpc->NumberParityBits)
          rx_status |= FREEDV_RX_BIT_ERRORS;
      }

      if (f->test_frames) {
        /* est uncoded BER from payload bits */
        Nerrs_raw = count_uncoded_errors(
            ldpc, &f->ofdm->config, payload_syms_de, strlen(ofdm->data_mode));
        f->total_bit_errors += Nerrs_raw;
        f->total_bits += Npayloadbitsperpacket;

        /* coded errors from decoded bits */
        uint8_t payload_data_bits[Ndatabitsperpacket];
        ofdm_generate_payload_data_bits(payload_data_bits, Ndatabitsperpacket);
        if (strlen(ofdm->data_mode)) {
          uint16_t tx_crc16 =
              freedv_crc16_unpacked(payload_data_bits, Ndatabitsperpacket - 16);
          uint8_t tx_crc16_bytes[] = {tx_crc16 >> 8, tx_crc16 & 0xff};
          freedv_unpack(payload_data_bits + Ndatabitsperpacket - 16,
                        tx_crc16_bytes, 16);
        }
        Nerrs_coded = count_errors(payload_data_bits, f->rx_payload_bits,
                                   Ndatabitsperpacket);
        f->total_bit_errors_coded += Nerrs_coded;
        f->total_bits_coded += Ndatabitsperpacket;
        if (Nerrs_coded) f->total_packet_errors++;
        f->total_packets++;
      }

      ofdm_get_demod_stats(ofdm, &f->stats, rx_syms, Nsymsperpacket);
      f->snr_est = f->stats.snr_est;
    } /* complete packet */

    if ((ofdm->np == 1) && (ofdm->modem_frame == 0)) {
      /* add in UW bit errors, useful in non-testframe,
         single modem frame per packet modes */
      for (i = 0; i < f->ofdm_nuwbits; i++) {
        if (rx_uw[i] != ofdm->tx_uw[i]) {
          f->total_bit_errors++;
        }
      }
      f->total_bits += f->ofdm_nuwbits;
    }
  }

  /* iterate state machine and update nin for next call */

  f->nin = ofdm_get_nin(ofdm);
  ofdm_sync_state_machine(ofdm, rx_uw);

  int print_full = 0;
  int print_truncated = 0;
  if (f->verbose &&
      ((rx_status & FREEDV_RX_BITS) || (rx_status & FREEDV_RX_BIT_ERRORS)))
    print_full = 1;
  if ((f->verbose == 2) &&
      !((rx_status & FREEDV_RX_BITS) || (rx_status & FREEDV_RX_BIT_ERRORS)))
    print_truncated = 1;
  if (print_full) {
    fprintf(stderr,
            "%3d nin: %4d st: %-6s euw: %2d %2d mf: %2d f: %5.1f pbw: %d snr: "
            "%4.1f eraw: %4d ecdd: %4d iter: %3d "
            "pcc: %4d rxst: %s\n",
            f->frames++, ofdm->nin, ofdm_statemode[ofdm->last_sync_state],
            ofdm->uw_errors, ofdm->sync_counter, ofdm->modem_frame,
            (double)ofdm->foff_est_hz, ofdm->phase_est_bandwidth,
            (double)f->snr_est, Nerrs_raw, Nerrs_coded, iter, parityCheckCount,
            rx_sync_flags_to_text[rx_status]);
  }
  if (print_truncated) {
    fprintf(stderr,
            "%3d nin: %4d st: %-6s euw: %2d %2d mf: %2d f: %5.1f pbw: %d       "
            "                                 "
            "             rxst: %s\n",
            f->frames++, ofdm->nin, ofdm_statemode[ofdm->last_sync_state],
            ofdm->uw_errors, ofdm->sync_counter, ofdm->modem_frame,
            (double)ofdm->foff_est_hz, ofdm->phase_est_bandwidth,
            rx_sync_flags_to_text[rx_status]);
  }

  return rx_status;
}
