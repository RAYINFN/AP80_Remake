#pragma once
#include "utility.h"

typedef struct {
	int Bits;
	int Size;
	scalar Scale;
	scalar ImdctPrevious[MAX_FRAME_SAMPLES];
	scalar* Window;
	scalar* SinTable;
	scalar* CosTable;
} Mdct;

void InitMdct();
int InitFast(void); void RunImdctFast(Mdct*m,const float*in,float*out);
void RunImdct(Mdct* mdct, float* input, float* output);

