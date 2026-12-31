#pragma once
#include "gfx.h"
enum{ MV_ZOOM,MV_SHEET,MV_PUSH,MV_FADE,MV_MELT,MV_CARD };
int mv_start(int kind,void(*a)(void),void(*b)(void),const float*from);      /* a, b: draw the picture below / above; from: place of the icon (zoom). 0: no memory */
int mv_frame(float t); void mv_stop(int end); int mv_on(void);
/* kind MV_CARD: the second picture lies as a card at x, y, w, h over the first one, which is darkened to dk/256; ca (0..256) mixes in what the first picture shows at the place "from" */
int mv_card(float x,float y,float w,float h,int r,int ca,int dk,int own);      /* own: mixes in the ground behind the card instead, it dissolves where it is */
int mv_scene(void(*draw)(void),int dk); void mv_level(int a);      /* another ground, into which the first one (at brightness dk) turns: 0..256 */ void mv_from(const float*f); const struct pic*mv_pic(int i);
/* What stays where it is while the pages move: status bar and the bar at the lower edge. draw: only these; to be set before every mv_start, which forgets it */
void mv_fixed(void(*draw)(void)); void mv_shift(int dy);      /* what lies in the rows 384 to 465 of it (the music card) can be moved up and down */
