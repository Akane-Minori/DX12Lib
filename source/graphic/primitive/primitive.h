#pragma once

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

// 点・線・四角の集合を描くためのデータ( 本家と同じ並び。color は 0xRRGGBB、pal は 0〜255 のα )
typedef struct tagPOINTDATA
{
	int          x, y;		// 座標
	unsigned int color;		// 色
	int          pal;		// パラメータ
} POINTDATA, *LPPOINTDATA;

typedef struct tagLINEDATA
{
	int          x1, y1, x2, y2;	// 座標
	unsigned int color;				// 色
	int          pal;				// パラメータ
} LINEDATA, *LPLINEDATA;

typedef struct tagRECTDATA
{
	int          x1, y1, x2, y2;	// 座標
	unsigned int color;				// 色
	int          pal;				// パラメータ
} RECTDATA, *LPRECTDATA;

// DxLib互換の図形描画関数
int DrawPixel(int x, int y, unsigned int Color);
int DrawLine(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness = 1);
int DrawBox(int x1, int y1, int x2, int y2, unsigned int Color, int FillFlag, int LineThickness = 1);
int DrawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, unsigned int Color, int FillFlag);
int DrawCircle(int x, int y, int r, unsigned int Color, int FillFlag = TRUE, int LineThickness = 1);
int DrawOval(int x, int y, int rx, int ry, unsigned int Color, int FillFlag, int LineThickness = 1);
int DrawFillBox(int x1, int y1, int x2, int y2, unsigned int Color);
int DrawLineBox(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness = 1);
int DrawQuadrangle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FillFlag);
int DrawRoundRect(int x1, int y1, int x2, int y2, int rx, int ry, unsigned int Color, int FillFlag);
int DrawOval_Rect(int x1, int y1, int x2, int y2, unsigned int Color, int FillFlag);

// 点・線・四角の集合を描く( 色の pal がそのままαになる。SetDrawBright と SetDrawBlendMode のパラメータは使わない )
int DrawPixelSet(const POINTDATA* PointData, int Num);
int DrawLineSet(const LINEDATA* LineData, int Num);
int DrawBoxSet(const RECTDATA* RectData, int Num);

// Zバッファに対して図形を描く( WriteZMode：DX_ZWRITE_MASK なら、描いた所を書き込めなくする。DX_ZWRITE_CLEAR なら、書き込めるようにする。常に 0 を返す )
// 白で描き、画面の色は変わらない。Zバッファの有効が TRUE のときだけ、書かれる
int DrawBoxToZBuffer(int x1, int y1, int x2, int y2, int FillFlag, int WriteZMode);
int DrawCircleToZBuffer(int x, int y, int r, int FillFlag, int WriteZMode);
int DrawTriangleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int FillFlag, int WriteZMode);

// アンチエイリアス付き(縁を頂点アルファでぼかす。本家のぼかしテクスチャ方式とは絵が少し違う)
int DrawLineAA(float x1, float y1, float x2, float y2, unsigned int Color, float Thickness = 1.0f);
int DrawBoxAA(float x1, float y1, float x2, float y2, unsigned int Color, int FillFlag, float LineThickness = 1.0f);
int DrawCircleAA(float x, float y, float r, int posnum, unsigned int Color, int FillFlag = TRUE, float LineThickness = 1.0f, double Angle = 0.0);
int DrawOvalAA(float x, float y, float rx, float ry, int posnum, unsigned int Color, int FillFlag, float LineThickness = 1.0f);
int DrawTriangleAA(float x1, float y1, float x2, float y2, float x3, float y3, unsigned int Color, int FillFlag, float LineThickness = 1.0f);

// 指定座標の色を取得する( 0xff000000 | R<<16 | G<<8 | B。範囲外・失敗は 0xffffffff )
unsigned int GetPixel(int x, int y);
