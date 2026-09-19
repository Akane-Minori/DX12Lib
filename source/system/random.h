#pragma once

// メルセンヌ・ツイスタの状態データ構造体（互換性維持用）
typedef struct tagMERSENNE_TWISTER_DATA
{
    int mti;
    unsigned int mt[MT_N + 1];
    unsigned int mtr[MT_N];
} MERSENNE_TWISTER_DATA;

// グローバル乱数用の関数
void          srandMT(unsigned int seed);
unsigned int  randMT(void);

// 構造体ごとに独立して乱数を管理する関数
void          initMTData(MERSENNE_TWISTER_DATA* MTData, unsigned int seed);
unsigned int  randMTData(MERSENNE_TWISTER_DATA* MTData);