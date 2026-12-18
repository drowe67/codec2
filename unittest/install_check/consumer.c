/*
  Minimal program built against an installed libcodec2 (see
  check_install.sh): encodes and decodes a frame with the Codec 2 API and,
  if built with -DHF_DATA, modulates a frame with the FreeDV raw data API.
*/

#include <codec2/codec2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef HF_DATA
#include <codec2/freedv_api.h>
#endif

int main(void) {
  struct CODEC2 *c2 = codec2_create(CODEC2_MODE_3200);
  if (c2 == NULL) return 1;
  int nsam = codec2_samples_per_frame(c2);
  short speech[nsam];
  unsigned char bits[codec2_bytes_per_frame(c2)];
  memset(speech, 0, sizeof(speech));
  codec2_encode(c2, bits, speech);
  codec2_decode(c2, speech, bits);
  codec2_destroy(c2);
  printf("codec2 %s OK\n", codec2_get_hash());

#ifdef HF_DATA
  struct freedv *f = freedv_open(FREEDV_MODE_DATAC1);
  if (f == NULL) return 1;
  int nbytes = freedv_get_bits_per_modem_frame(f) / 8;
  unsigned char payload[nbytes];
  memset(payload, 0, nbytes);
  short *mod_out = malloc(sizeof(short) * freedv_get_n_tx_modem_samples(f));
  freedv_rawdatatx(f, mod_out, payload);
  free(mod_out);
  freedv_close(f);
  printf("freedv raw data OK\n");
#endif
  return 0;
}
