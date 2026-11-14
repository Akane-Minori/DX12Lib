#pragma once

// 状態配列の要素数（本家 DxLib の MT_N と同じ）
#define MT_N 624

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

// 乱数の初期値を設定する
int SRand(int Seed);

// 乱数を取得する( RandMax : 返って来る値の最大値。0 〜 RandMax の値が返る )
int GetRand(int RandMax);
