#include "random.h"
#include <string.h>

#define N 624
#define M 397
#define MATRIX_A 0x9908b0df
#define UPPER_MASK 0x80000000
#define LOWER_MASK 0x7fffffff

#define TEMPERING_MASK_B 0x9d2c5680
#define TEMPERING_MASK_C 0xefc60000
#define TEMPERING_SHIFT_U(y)  (y >> 11)
#define TEMPERING_SHIFT_S(y)  (y << 7)
#define TEMPERING_SHIFT_T(y)  (y << 15)
#define TEMPERING_SHIFT_L(y)  (y >> 18)

// グローバル用の状態変数
static int mti = N + 1;
static unsigned int mt[N + 1];
static unsigned int mtr[N];
static int bInitialized = 0;

static void generateMT_C(void)
{
    int kk;
    unsigned int y;
    static unsigned int mag01[2] = { 0x0, MATRIX_A };

    for (kk = 0; kk < N - M; kk++) {
        y = (mt[kk] & UPPER_MASK) | (mt[kk + 1] & LOWER_MASK);
        mt[kk] = mt[kk + M] ^ (y >> 1) ^ mag01[y & 0x1];
    }
    mt[N] = mt[0];
    for (; kk < N; kk++) {
        y = (mt[kk] & UPPER_MASK) | (mt[kk + 1] & LOWER_MASK);
        mt[kk] = mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1];
    }
    for (kk = 0; kk < N; kk++) {
        y = mt[kk];
        y ^= TEMPERING_SHIFT_U(y);
        y ^= TEMPERING_SHIFT_S(y) & TEMPERING_MASK_B;
        y ^= TEMPERING_SHIFT_T(y) & TEMPERING_MASK_C;
        y ^= TEMPERING_SHIFT_L(y);
        mtr[kk] = y;
    }
    mti = 0;
}

void srandMT(unsigned int seed)
{
    int i;
    for (i = 0; i < N; i++) {
        mt[i] = seed & 0xffff0000;
        seed = 69069 * seed + 1;
        mt[i] |= (seed & 0xffff0000) >> 16;
        seed = 69069 * seed + 1;
    }
    bInitialized = 1;
    generateMT_C();
}

unsigned int randMT(void)
{
    if (mti >= N) {
        if (!bInitialized) srandMT(4357);
        generateMT_C();
    }
    return mtr[mti++];
}

// --- 構造体指定版（独立乱数シード用） ---

static void generateMTData_C(MERSENNE_TWISTER_DATA* MTData)
{
    int kk;
    unsigned int y;
    static unsigned int mag01[2] = { 0x0, MATRIX_A };

    for (kk = 0; kk < N - M; kk++) {
        y = (MTData->mt[kk] & UPPER_MASK) | (MTData->mt[kk + 1] & LOWER_MASK);
        MTData->mt[kk] = MTData->mt[kk + M] ^ (y >> 1) ^ mag01[y & 0x1];
    }
    MTData->mt[N] = MTData->mt[0];
    for (; kk < N; kk++) {
        y = (MTData->mt[kk] & UPPER_MASK) | (MTData->mt[kk + 1] & LOWER_MASK);
        MTData->mt[kk] = MTData->mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1];
    }
    for (kk = 0; kk < N; kk++) {
        y = MTData->mt[kk];
        y ^= TEMPERING_SHIFT_U(y);
        y ^= TEMPERING_SHIFT_S(y) & TEMPERING_MASK_B;
        y ^= TEMPERING_SHIFT_T(y) & TEMPERING_MASK_C;
        y ^= TEMPERING_SHIFT_L(y);
        MTData->mtr[kk] = y;
    }
    MTData->mti = 0;
}

void initMTData(MERSENNE_TWISTER_DATA* MTData, unsigned int seed)
{
    int i;
    for (i = 0; i < N; i++) {
        MTData->mt[i] = seed & 0xffff0000;
        seed = 69069 * seed + 1;
        MTData->mt[i] |= (seed & 0xffff0000) >> 16;
        seed = 69069 * seed + 1;
    }
    generateMTData_C(MTData);
}

unsigned int randMTData(MERSENNE_TWISTER_DATA* MTData)
{
    if (MTData->mti >= N) {
        generateMTData_C(MTData);
    }
    return MTData->mtr[MTData->mti++];
}

// ------------------------------------------------------------------------------------------------
// 公開関数（本家の NS_SRand / NS_GetRand と同じ）
// ------------------------------------------------------------------------------------------------

// 乱数の初期値を設定する
int SRand(int Seed)
{
    srandMT((unsigned int)Seed);
    return 0;
}

// 乱数を取得する( RandMax : 返って来る値の最大値 )
int GetRand(int RandMax)
{
    long long randMaxLL = RandMax;
    randMaxLL++;
    return (int)(((long long)randMT() * randMaxLL) >> 32);
}
