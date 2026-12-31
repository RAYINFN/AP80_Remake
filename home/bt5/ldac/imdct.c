#include <math.h>
#include <stdint.h>

#include "ldacdec.h"
#include "utility.h"

scalar MdctWindow[3][256];
scalar ImdctWindow[3][256];
scalar SinTables[9][256];
scalar CosTables[9][256];
int ShuffleTables[9][256];

static void GenerateTrigTables(int sizeBits)
{
	const int size = 1 << sizeBits;
	scalar* sinTab = SinTables[sizeBits];
	scalar* cosTab = CosTables[sizeBits];

	for (int i = 0; i < size; i++)
	{
		const scalar value = M_PI * (4 * i + 1) / (4 * size);
		sinTab[i] = sin(value);
		cosTab[i] = cos(value);
	}
}

static void GenerateShuffleTable(int sizeBits)
{
	const int size = 1 << sizeBits;
	int* table = ShuffleTables[sizeBits];

	for (int i = 0; i < size; i++)
	{
		table[i] = BitReverse32(i ^ (i / 2), sizeBits);
	}
}

static void GenerateMdctWindow(int frameSizePower)
{
	const int frameSize = 1 << frameSizePower;
	scalar* mdct = MdctWindow[frameSizePower - 6];

	for (int i = 0; i < frameSize; i++)
	{
		mdct[i] = (sin(((i + 0.5) / frameSize - 0.5) * M_PI) + 1.0) * 0.5;
	}
}

static void GenerateImdctWindow(int frameSizePower)
{
	const int frameSize = 1 << frameSizePower;
	scalar* imdct = ImdctWindow[frameSizePower - 6];
	scalar* mdct = MdctWindow[frameSizePower - 6];

	for (int i = 0; i < frameSize; i++)
	{
		imdct[i] = mdct[i] / (mdct[frameSize - 1 - i] * mdct[frameSize - 1 - i] + mdct[i] * mdct[i]);
	}
}

void InitMdct()
{
	for (int i = 0; i < 9; i++)
	{
		GenerateTrigTables(i);
		GenerateShuffleTable(i);
	}		
    GenerateMdctWindow(7);
    GenerateImdctWindow(7);

    GenerateMdctWindow(8);
	GenerateImdctWindow(8);
}


static void Dct4(Mdct* mdct, float* input, float* output);

void RunImdct(Mdct* mdct, float* input, float* output)
{
	const int size = 1 << mdct->Bits;
	const int half = size / 2;
	float dctOut[MAX_FRAME_SAMPLES] = { 0.f };
	const scalar* window = ImdctWindow[mdct->Bits - 6];
	scalar* previous = mdct->ImdctPrevious;

    Dct4(mdct, input, dctOut);
	
    for (int i = 0; i < half; i++)
	{
		output[i] = window[i] * dctOut[i + half] + previous[i];
		output[i + half] = window[i + half] * -dctOut[size - 1 - i] - previous[i + half];
		previous[i] = window[size - 1 - i] * -dctOut[half - i - 1];
		previous[i + half] = window[half - i - 1] * dctOut[i];
    }
}

static void Dct4(Mdct* mdct, float* input, float* output)
{
	int MdctBits = mdct->Bits;
	int MdctSize = 1 << MdctBits;
	const int* shuffleTable = ShuffleTables[MdctBits];
	const scalar* sinTable = SinTables[MdctBits];
	const scalar* cosTable = CosTables[MdctBits];
	scalar dctTemp[MAX_FRAME_SAMPLES];

	int size = MdctSize;
	int lastIndex = size - 1;
	int halfSize = size / 2;

	for (int i = 0; i < halfSize; i++)
	{
		int i2 = i * 2;
		scalar a = input[i2];
		scalar b = input[lastIndex - i2];
		scalar sin = sinTable[i];
		scalar cos = cosTable[i];
		dctTemp[i2] = a * cos + b * sin;
		dctTemp[i2 + 1] = a * sin - b * cos;
	}
	int stageCount = MdctBits - 1;

	for (int stage = 0; stage < stageCount; stage++)
	{
		int blockCount = 1 << stage;
		int blockSizeBits = stageCount - stage;
		int blockHalfSizeBits = blockSizeBits - 1;
		int blockSize = 1 << blockSizeBits;
		int blockHalfSize = 1 << blockHalfSizeBits;
		sinTable = SinTables[blockHalfSizeBits];
		cosTable = CosTables[blockHalfSizeBits];

		for (int block = 0; block < blockCount; block++)
		{
			for (int i = 0; i < blockHalfSize; i++)
			{
				int frontPos = (block * blockSize + i) * 2;
				int backPos = frontPos + blockSize;
				scalar a = dctTemp[frontPos] - dctTemp[backPos];
				scalar b = dctTemp[frontPos + 1] - dctTemp[backPos + 1];
				scalar sin = sinTable[i];
				scalar cos = cosTable[i];
				dctTemp[frontPos] += dctTemp[backPos];
				dctTemp[frontPos + 1] += dctTemp[backPos + 1];
				dctTemp[backPos] = a * cos + b * sin;
				dctTemp[backPos + 1] = a * sin - b * cos;
			}
		}
	}

	for (int i = 0; i < MdctSize; i++)
	{
		output[i] = dctTemp[shuffleTable[i]];
	}
}

/* ---- the transform by a complex FFT of half the length (split radix, FFmpeg) ---- */
#include <libavutil/tx.h>
#include <libavutil/mem.h>
static AVTXContext*fx[2]; static av_tx_fn ff[2]; static AVComplexFloat*tw[2],*wa,*wb;
int InitFast(void){ float one=1; if(wa) return 0; for(int k=0;k<2;k++){ int n=128<<k; if(av_tx_init(fx+k,ff+k,AV_TX_FLOAT_FFT,0,n/2,&one,0)<0||!(tw[k]=av_malloc(n/2*sizeof(AVComplexFloat)))) return -1; for(int i=0;i<n/2;i++){ double a=-M_PI*(8*i+1)/(8.*n); tw[k][i]=(AVComplexFloat){cos(a),sin(a)}; } } wb=av_malloc(128*sizeof*wb); wa=av_malloc(128*sizeof*wa); return wa&&wb?0:-1; }
/* bits to numbers of the transform: d[2m]=Re, d[n-1-2m]=-Im of z[m]*t[m]; each of them is used at once for the window and the overlap, at two places that belong together */
void RunImdctFast(Mdct*m,const float*restrict in,float*restrict out){ const int k=m->Bits-7,n=1<<m->Bits,h=n/2; const AVComplexFloat*restrict t=tw[k]; AVComplexFloat*restrict a=wa,*restrict z=wb; const float*e=in+n-1; for(int i=0;i<h;i++,in+=2,e-=2){ float x=*in,y=*e,c=t[i].re,s=t[i].im; a[i].re=x*c-y*s; a[i].im=x*s+y*c; } ff[k](fx[k],z,a,sizeof*a);
    float*restrict p=m->ImdctPrevious; const float*restrict w=ImdctWindow[m->Bits-6];
    for(int i=0;i<h/2;i++){ int u=h-1-2*i,v=h+2*i; float x=z[i].re,y=z[i].im,c=t[i].re,s=t[i].im,wu=w[u],wv=w[v],pu=p[u],pv=p[v],r=x*c-y*s,o=-(x*s+y*c); out[u]=wu*o+pu; out[v]=-(wv*o)-pv; p[u]=-(wv*r); p[v]=wu*r; }
    for(int i=h/2;i<h;i++){ int u=2*i-h,v=n-1-u; float x=z[i].re,y=z[i].im,c=t[i].re,s=t[i].im,wu=w[u],wv=w[v],pu=p[u],pv=p[v],r=x*c-y*s,o=-(x*s+y*c); out[u]=wu*r+pu; out[v]=-(wv*r)-pv; p[u]=-(wv*o); p[v]=wu*o; } }
