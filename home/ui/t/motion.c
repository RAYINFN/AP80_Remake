#include "../motion.h"
#include <assert.h>
#include <stdio.h>

/* Compare the compositor's inputs against the old per-frame formulas,
 * including thresholds, both endpoints and the low-cost sheet mode. */
int main(void){
    int previous=-1, push=-1, sheet=-1;
    int old_count=0, pushes=0, sheets=0;
    for(int i=0;i<=65536;i++){
        float t=i/65536.f;
        int k=push_key(t);
        assert((k&511)==(int)(360*(1-t)+.5f));
        assert(((k>>9)&127)==(int)(100*t));
        assert((k>>16)==(int)(t*5+.5f));
        for(int low=0;low<2;low++){
            int s=sheet_key(t,low);
            assert((s&511)==(int)(480*(1-t)+.5f));
            assert((s>>9)==(low?0:(int)(t*5+.5f)));
        }
        int old=(int)(t*4096), normal=sheet_key(t,0);
        old_count+=old!=previous;
        pushes+=k!=push;
        sheets+=normal!=sheet;
        previous=old;
        push=k;
        sheet=normal;
    }
    assert(pushes<old_count && sheets<old_count);
    printf("OK: 65537 positions, distinct steps: old %d, push %d, sheet %d\n",
           old_count,pushes,sheets);
}
