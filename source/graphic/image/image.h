#pragma once

// TRUE/FALSEが未定義の場合のみ定義
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

int LoadGraph(const char* FileName);

int DrawGraph(int x, int y, int GrHandle, int TransFlag);
int DrawExtendGraph(int x1, int y1, int x2, int y2, int GrHandle, int TransFlag);
int DrawTurnGraph(int x, int y, int GrHandle, int TransFlag);
int DrawReverseGraph(int x, int y, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph(int x, int y, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph2(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);

// 読み込んだハンドルを解放する
int DeleteGraph(int GrHandle);

// 描画対象にできるグラフィックハンドル(画面)を作成する
// ( UseAlphaChannel: TRUE:アルファチャンネル付きで作成する  FALSE:作成しない )
int MakeScreen(int SizeX, int SizeY, int UseAlphaChannel);
