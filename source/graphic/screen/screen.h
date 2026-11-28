#pragma once
#include <windows.h>

// 描画先画面指定用定義
#define DX_SCREEN_FRONT 0xfffffffc // フロントバッファ(未対応、指定するとエラーになります)
#define DX_SCREEN_BACK 0xfffffffe // バックバッファ(通常はこれを指定します)
#define DX_SCREEN_WORK 0xfffffffd // ワークバッファ(未対応、指定するとエラーになります)
#define DX_SCREEN_TEMPFRONT 0xfffffff0
#define DX_SCREEN_OTHER 0xfffffffa

int ClearDrawScreen(void);
int ScreenFlip(void);


// 描画先画面を設定する
// ( DX_SCREEN_BACK、またはMakeScreenで作成したグラフィックハンドルを渡せます )
int SetDrawScreen(int DrawScreen);
// 描画先画面を取得する
int GetDrawScreen(void);

// SetDrawScreen実行時にカメラや描画範囲の設定をリセットするかを設定する
// ( UseFlag  TRUE:リセットする(デフォルト)  FALSE:リセットしない )
int SetUseSetDrawScreenSettingReset(int UseFlag);
// SetDrawScreen実行時にカメラや描画範囲の設定をリセットするかを取得する
int GetUseSetDrawScreenSettingReset(void);

// 描画先(現在SetDrawScreenで指定している画面)のサイズを取得する
int GetDrawScreenSize(int* XBuf, int* YBuf);

// 同時に描画を行うことができる画面の数を取得する
int GetMultiDrawScreenNum(void);

// 現在の画面の大きさとカラービット数を得る( 色ビット数は常に 32 )
int GetScreenState(int* SizeX, int* SizeY, int* ColorBitDepth);

// 深度バッファをクリアする( 今は深度バッファがないので、何もしない )
int ClearDrawScreenZBuffer(const RECT* ClearRect = nullptr);

// 描画先の画面から、指定領域(x2、y2 は含まない)をグラフィックハンドルへコピーする
// ( 画像の大きさは、領域の大きさと同じであること。UseClientFlag は使わない )
int GetDrawScreenGraph(int x1, int y1, int x2, int y2, int GrHandle, int UseClientFlag = 1);

// MakeScreen で作った画面から、指定領域を別のグラフィックハンドルの (DestX, DestY) へコピーする
int BltDrawValidGraph(int TargetDrawValidGrHandle, int x1, int y1, int x2, int y2, int DestX, int DestY, int DestGrHandle);
