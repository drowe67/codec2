/*---------------------------------------------------------------------------*\

  FILE........: declick.h
  AUTHOR......: David Rowe
  DATE CREATED: 2009-09-13

  Background noise declicker header file.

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

#ifndef __DECLICK__
#define __DECLICK__

#include <stdint.h>

#include "defines.h"

void background_noise_declick(MODEL *model, float *bg_est,
                              uint32_t *rand_state);

#endif
