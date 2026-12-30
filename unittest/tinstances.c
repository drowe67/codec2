/*---------------------------------------------------------------------------*\

  FILE........: tinstances.c
  AUTHOR......: David Rowe
  DATE CREATED: 2026-12-30

  Checks that Codec 2 instances are independent.  A speech file is encoded
  and decoded by one instance on its own, then again while a second instance
  encodes and decodes a different signal, interleaved frame by frame.  The
  output of the first instance must be bit exact in both cases.  Shared state
  between instances (e.g. a static random number generator in the decoder)
  would make the outputs differ, and would make the codec unsafe to use from
  more than one thread.

  usage: tinstances speech.raw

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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "codec2.h"

/* encode and decode one frame of speech */
static void enc_dec(struct CODEC2 *c2, short in[], short out[],
                    unsigned char bits[]) {
  codec2_encode(c2, bits, in);
  codec2_decode(c2, out, bits);
}

/* returns the number of frames where the outputs differ */
static int run(int mode, short *speech, int nsam_total) {
  struct CODEC2 *a = codec2_create(mode);
  int nsam = codec2_samples_per_frame(a);
  int nbyte = codec2_bytes_per_frame(a);
  int nframes = nsam_total / nsam;
  short *ref = malloc(sizeof(short) * nframes * nsam);
  short *out = malloc(sizeof(short) * nsam);
  short *other_in = malloc(sizeof(short) * nsam);
  short *other_out = malloc(sizeof(short) * nsam);
  unsigned char *bits = malloc(nbyte);

  /* reference: instance a on its own */
  for (int f = 0; f < nframes; f++)
    enc_dec(a, &speech[f * nsam], &ref[f * nsam], bits);
  codec2_destroy(a);

  /* instance a again, interleaved with instance b processing the speech
     time reversed, so b has a different sequence of voiced and unvoiced
     frames */
  a = codec2_create(mode);
  struct CODEC2 *b = codec2_create(mode);
  int ndiff = 0;
  for (int f = 0; f < nframes; f++) {
    for (int i = 0; i < nsam; i++)
      other_in[i] = speech[nframes * nsam - 1 - (f * nsam + i)];
    enc_dec(b, other_in, other_out, bits);
    enc_dec(a, &speech[f * nsam], out, bits);
    if (memcmp(out, &ref[f * nsam], sizeof(short) * nsam)) ndiff++;
  }
  codec2_destroy(a);
  codec2_destroy(b);

  printf("mode: %-5s frames: %4d frames that differ: %4d %s\n",
         mode == CODEC2_MODE_3200 ? "3200" : "700C", nframes, ndiff,
         ndiff ? "FAIL" : "PASS");

  free(ref);
  free(out);
  free(other_in);
  free(other_out);
  free(bits);
  return ndiff;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s speech.raw\n", argv[0]);
    return 1;
  }
  FILE *fin = fopen(argv[1], "rb");
  if (fin == NULL) {
    fprintf(stderr, "can't open %s\n", argv[1]);
    return 1;
  }
  fseek(fin, 0, SEEK_END);
  int nsam_total = ftell(fin) / sizeof(short);
  fseek(fin, 0, SEEK_SET);
  short *speech = malloc(sizeof(short) * nsam_total);
  if (fread(speech, sizeof(short), nsam_total, fin) != (size_t)nsam_total) {
    fprintf(stderr, "error reading %s\n", argv[1]);
    return 1;
  }
  fclose(fin);

  int ndiff = 0;
  ndiff += run(CODEC2_MODE_3200, speech, nsam_total);
  ndiff += run(CODEC2_MODE_700C, speech, nsam_total);
  free(speech);

  printf("%s\n", ndiff ? "FAIL" : "PASS");
  return ndiff ? 1 : 0;
}
