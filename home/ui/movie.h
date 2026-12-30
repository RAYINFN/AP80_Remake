#pragma once
#include "gfx.h"
enum{ MV_ZOOM,MV_SHEET,MV_PUSH,MV_FADE,MV_MELT };
int mv_start(int kind,void(*a)(void),void(*b)(void),const float*from);      /* a, b: draw the picture below / above; from: place of the icon (zoom). 0: no memory */
int mv_frame(float t); void mv_stop(int end); int mv_on(void);
