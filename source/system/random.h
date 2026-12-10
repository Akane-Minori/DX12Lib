#pragma once

#include <stdint.h>   // uintptr_t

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

// メルセンヌ・ツイスタで生成された乱数値を、無加工で取得する
unsigned int GetMersenneTwisterRand(void);

// ------------------------------------------------------------------------------------------------
// 乱数ハンドル（ハンドルごとに、独立した乱数の状態を持つ）
// 本家と同じく、ハンドルは確保したメモリのアドレス。削除したハンドルは使えない
// ------------------------------------------------------------------------------------------------
// 作成する（Seed が負の値なら、グローバルの乱数から初期値を作る。戻り値は 0:失敗）
uintptr_t CreateRandHandle(int Seed = -1);
// 削除する（0 を渡しても 0 を返す）
int DeleteRandHandle(uintptr_t RandHandle);
// 初期値を設定し直す（RandHandle が 0 なら -1）
int SRandHandle(uintptr_t RandHandle, int Seed);
// 乱数を取得する（0 〜 RandMax。RandHandle が 0 なら -1）
int GetRandHandle(uintptr_t RandHandle, int RandMax);
// 無加工の値を取得する（本家と同じく、RandHandle は確認しない。0 を渡さないこと）
unsigned int GetMersenneTwisterRandHandle(uintptr_t RandHandle);
