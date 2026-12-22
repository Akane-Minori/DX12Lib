#pragma once

// size_t
#include <stddef.h>

#include "clock.h"
#include "random.h"
#include "ini.h"
#include "types.h"
#include "math/math.h"
#include "handle/handle.h"
#include "log/log.h"
#include "charcode/charcode.h"

// TRUE/FALSEが未定義の場合のみ定義
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif


// デフォルトの画面の幅
#define DEFAULT_SCREEN_SIZE_X 640
// デフォルトの画面の高さ
#define DEFAULT_SCREEN_SIZE_Y 480
// デフォルトの色ビット深度
#define DEFAULT_COLOR_BITDEPTH 16
// デフォルトのＺバッファビット深度
#define DEFAULT_ZBUFFER_BITDEPTH 16



// 初期化・終了
int DX12Lib_Init();
int DX12Lib_End();

// ＤＸライブラリの初期化が完了しているかどうかを取得する( TRUE:完了している  FALSE:完了していない )
int DxLib_IsInit(void);


// ウィンドウサイズの事前設定（DX12Lib_Initより前に呼ぶ）
int SetGraphMode(int ScreenSizeX, int ScreenSizeY, int ColorBitDepth, int RefreshRate = 60);

// 画面の色ビット深度を取得する( SetGraphMode で指定された値。指定が無ければ DEFAULT_COLOR_BITDEPTH )
int GetColorBitDepth(void);

// 320x240 の画面でエミュレーションするか( 初期化の前だけ有効。後は -1。TRUE なら画面を 320x240 にする )
int SetEmulation320x240(int Flag);

// メッセージ処理（ウィンドウのイベント、ハンドルの削除、非同期読み込み、サウンドの周期的な処理）
// ウィンドウが閉じられたら -1 を返す
int ProcessMessage(void);

// 指定の時間（ミリ秒）だけ処理をとめる（待っている間もメッセージ処理を行う。ウィンドウが閉じられたら、すぐに戻る）
int WaitTimer(int WaitTime);

// 指定の時間（ミリ秒）だけスレッドを眠らせる（メッセージ処理はしない。負の値は 0）
int SleepThread(int WaitTime);

// ディスプレイの垂直同期信号を、指定の回数だけ待つ( 本家の D3D11 と同じく、常に 0 )
int WaitVSync(int SyncNum);

// データの CRC32 のハッシュ値を計算する（一般的な CRC-32。SrcData が NULL のときは 0）
unsigned int HashCRC32(const void* SrcData, size_t SrcDataSize);

// 矩形のクリッピング( 本家 RectClipping。Rect を ClippuRect の中に収める。Rect か ClippuRect が NULL のときは -1 )
int RectClipping(RECT* Rect, const RECT* ClippuRect);

// 矩形の left が right より値が大きい場合などの誤りを補正する( 本家 RectAdjust。Rect が NULL のときは -1 )
int RectAdjust(RECT* Rect);

// 矩形の幅と高さを求める( 本家 GetRectSize。Width、Height が NULL のときはその値を書かない。Rect が NULL のときは -1 )
int GetRectSize(const RECT* Rect, int* Width, int* Height);

// 描画先画面の切り替え

int GetUseASyncLoadFlag(void);
// 非同期読み込みを行うかどうかを取得する( TRUE:非同期読み込みを行う   FALSE:非同期読み込みを行わない )
int GetASyncLoadFlag(void);
// ＤＸライブラリのウインドウ関連の機能を使用しないフラグ
int SetNotWinFlag(int Flag);
// 描画機能を使うかどうかのフラグをセットする
int SetNotDrawFlag(int Flag);
// 描画機能を使うかどうかのフラグを取得する
int GetNotDrawFlag(void);
// サウンド機能を使うかどうかのフラグをセットする
int SetNotSoundFlag(int Flag);
// 入力状態取得機能を使うかどうかのフラグをセットする
int SetNotInputFlag(int Flag);


