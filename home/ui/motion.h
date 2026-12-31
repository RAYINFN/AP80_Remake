#pragma once
/* Quantize once, using exactly the values consumed by the compositor.
 * A repeated key must imply identical pixels, including parallax and shade. */
static inline int sheet_key(float t,int low){
    int offset=(int)(480*(1-t)+.5f);
    int shade=low?0:(int)(t*5+.5f);
    return offset | (shade<<9);
}
static inline int push_key(float t){
    int x=(int)(360*(1-t)+.5f);
    int shift=(int)(100*t);
    int shade=(int)(t*5+.5f);
    return x | (shift<<9) | (shade<<16);
}
