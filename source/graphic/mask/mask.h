#pragma once

#include <stddef.h>

// ------------------------------------------------------------------------------------------------
// マスク
//   マスクデータ     ：8bit の画像( MakeMask / LoadMask などで作る )
//   マスク画面       ：画面と同じ大きさの 8bit のバッファ( CreateMaskScreen で作る )
//   この段階では、マスク画面の中身を作って書き換えるところまで。描画への効果は、まだ無い
// ------------------------------------------------------------------------------------------------

// マスクの透過色の指定( DrawMask などの TransMode )
#define DX_MASKTRANS_WHITE 0 // マスク画像の白い部分を透過色とする( マスク画面と AND )
#define DX_MASKTRANS_BLACK 1 // マスク画像の黒い部分を透過色とする( マスク画面と OR )
#define DX_MASKTRANS_NONE  2 // 透過色なし( そのまま書き込む )

// マスク画面を作成する( 画面と同じ大きさ。既にあれば、大きいほうに合わせて作り直す。作ったあと、マスクは有効になる )
int CreateMaskScreen(void);
// マスク画面を削除する
int DeleteMaskScreen(void);
// マスク画面として使うグラフィックの、マスクの値に使うチャンネル( SetMaskScreenGraphUseChannel )
#define DX_MASKGRAPH_CH_A (0) // アルファ( 既定 )
#define DX_MASKGRAPH_CH_R (1) // 赤
#define DX_MASKGRAPH_CH_G (2) // 緑
#define DX_MASKGRAPH_CH_B (3) // 青

// マスク画面を指定の値で塗りつぶす( Flag  TRUE:0xff  FALSE:0。描画先の高さの分だけ )
int FillMaskScreen(int Flag);
// マスク画面の有効の有無を変更する( マスク画面が無いときは -1 )
int SetUseMaskScreenFlag(int ValidFlag);
// マスクの値に対する効果を逆転させる( 0：マスク値が 0 の画素だけ描く  0 以外：マスク値が 255 の画素だけ描く )
int SetMaskReverseEffectFlag(int ReverseFlag);
// マスク画面の有効の有無を得る( SetUseMaskScreenFlag で設定した値。マスク画面があるかは見ない )
int GetUseMaskScreenFlag(void);
// マスクの値の代わりに使うグラフィックを設定する( MakeScreen で作った画面。-1 で解除 )。無効なハンドルや、画面でない画像は -1
//   使うと、マスクの値の代わりにグラフィックの 1 チャンネルが使われ、描く側の割合が 1 − 値 になる( 反転なら 値 )
int SetMaskScreenGraph(int GraphHandle);
// マスク用のグラフィックの、どのチャンネルを使うか( DX_MASKGRAPH_CH_A〜B。範囲外は -1 )
int SetMaskScreenGraphUseChannel(int UseChannel);

// 空( 全て 0 )のマスクデータを作る。マスクハンドルを返す。失敗は -1
int MakeMask(int Width, int Height);
// 画像ファイルからマスクデータを作る( 各画素の青の値が、マスクの値になる )。マスクハンドルを返す。失敗は -1
int LoadMask(const char* FileName);
// 画像ファイルを分割して、マスクデータを作る。成功で 0、失敗で -1( HandleArray は全て -1 )
int LoadDivMask(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray);
int LoadMaskWithStrLen(const char* FileName, size_t FileNameLength);
int LoadDivMaskWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray);
// メモリ上の画像ファイルイメージから、マスクデータを作る( LoadMask、LoadDivMask のメモリ版 )
int CreateMaskFromMem(const void* FileImage, int FileImageSize);
int CreateDivMaskFromMem(const void* FileImage, int FileImageSize, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray);
// マスク画面の矩形を、マスクデータに写す( 矩形とマスクデータの大きさが違うと -1 )
int GetMaskScreenData(int x1, int y1, int x2, int y2, int MaskHandle);
// マスクを使う設定かを得る( GetUseMaskScreenFlag と同じ )
int GetMaskUseFlag(void);
// マスクデータを削除する
int DeleteMask(int MaskHandle);
// マスクデータを全て削除する
int InitMask(void);
// マスクデータの大きさを得る
int GetMaskSize(int* WidthBuf, int* HeightBuf, int MaskHandle);
// メモリ上のデータ( 1 画素 1 バイト、幅 Width の詰めた並び )を、マスクデータに転送する( 大きさが違うと -1 )
int SetDataToMask(int Width, int Height, const void* MaskData, int MaskHandle);

// マスクデータを、マスク画面に描画する
int DrawMask(int x, int y, int MaskHandle, int TransMode);
// マスク画面の指定の範囲に、マスクデータをタイル状に並べて埋める
int DrawFillMask(int x1, int y1, int x2, int y2, int MaskHandle);
// メモリ上のデータを、マスク画面に描画する
int DrawMaskToDirectData(int x, int y, int Width, int Height, const void* MaskData, int TransMode);
// メモリ上のデータを、マスク画面の指定の範囲に、タイル状に並べて埋める
int DrawFillMaskToDirectData(int x1, int y1, int x2, int y2, int Width, int Height, const void* MaskData);

