/*---------------------------------------------------------------------------*\

  FILE........: thash.c
  AUTHOR......: David Rowe
  DATE CREATED: 2020-07

  Simple test program for codec2_get_hash()

\*---------------------------------------------------------------------------*/

#include <stdio.h>

#include "codec2.h"

int main(void) {
  printf("%s\n", codec2_get_hash());
  return 0;
}
