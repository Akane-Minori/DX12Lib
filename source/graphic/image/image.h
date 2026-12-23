#pragma once

#include <cstddef>
#include "../../system/types.h"

// TRUE/FALSEが未定義の場合のみ定義
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

int LoadGraph(const char* FileName);
// 実行ファイルのリソースから画像を読み込む( ResourceID：ビットマップリソース( RT_BITMAP )の番号。
// ResourceName、ResourceType：画像ファイルのデータを入れたリソースの名前と種類( MAKEINTRESOURCE の整数も使える )。読めなければ -1 )
int LoadGraphToResource(int ResourceID);
int LoadGraphToResource(const char* ResourceName, const char* ResourceType);
// 実行ファイルのリソースから画像を読み込んで、分割する( 整数版は、リソースがあれば、分割の結果によらず 0 を返す。本家と同じ )
int LoadDivGraphToResource(int ResourceID, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray);
int LoadDivGraphToResource(const char* ResourceName, const char* ResourceType, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray);
// ウィンドウが非アクティブのとき、代わりに表示する画像を、ファイルから読み込む( 本家と同じ：NULL は何もせず 0。初期化前も何もせず 0。読めなければ -1。
// 画像があるとき、非アクティブになった時と、非アクティブの間に再描画が必要になった時( SetAlwaysRunFlag が FALSE で、最小化されていないとき )に、この画像をウィンドウ全体に出す。
// 非アクティブの間は、ScreenFlip は取りやめる。アクティブに戻ると、また ScreenFlip が効く )
int LoadPauseGraph(const char* FileName);
int LoadGraphWithStrLen(const char* FileName, size_t FileNameLength, int NotUse3DFlag = 0);
int LoadGraphScreenWithStrLen(int x, int y, const char* GraphName, size_t GraphNameLength, int TransFlag);

// 画像を左右反転して読み込む( ReverseFlag が TRUE のときだけ反転。TextureFlag、SurfaceMode、NotUse3DFlag は使わない )
int LoadBmpToGraph(const char* FileName, int TextureFlag, int ReverseFlag, int SurfaceMode = 0);
int LoadBmpToGraphWithStrLen(const char* FileName, size_t FileNameLength, int TextureFlag, int ReverseFlag, int SurfaceMode = 0);
int LoadReverseGraph(const char* FileName, int NotUse3DFlag = 0);
int LoadReverseGraphWithStrLen(const char* FileName, size_t FileNameLength, int NotUse3DFlag = 0);

// 分割読み込み( 反転する版は、各コマが鏡像になる。番号の順は変わらない )
int LoadDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag = 0, int XStride = 0, int YStride = 0);
int LoadDivBmpToGraph(const char* FileName, int AllNum, int XNum, int YNum, int SizeX, int SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, int XStride = 0, int YStride = 0);
int LoadDivBmpToGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int SizeX, int SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, int XStride = 0, int YStride = 0);
int LoadReverseDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag = 0, int XStride = 0, int YStride = 0);
int LoadReverseDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag = 0, int XStride = 0, int YStride = 0);
// 分割の大きさと間隔を float で指定する版( 切り出し位置を、小数のまま持つ )
int LoadDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag = 0, float XStride = 0.0f, float YStride = 0.0f);
int LoadDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag = 0, float XStride = 0.0f, float YStride = 0.0f);
int LoadDivBmpToGraphF(const char* FileName, int AllNum, int XNum, int YNum, float SizeX, float SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, float XStride = 0.0f, float YStride = 0.0f);
int LoadDivBmpToGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float SizeX, float SizeY, int* HandleArray, int TextureFlag, int ReverseFlag, float XStride = 0.0f, float YStride = 0.0f);
int LoadReverseDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag = 0, float XStride = 0.0f, float YStride = 0.0f);
int LoadReverseDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, int* HandleArray, int NotUse3DFlag = 0, float XStride = 0.0f, float YStride = 0.0f);

// 画像ファイルから、既存のグラフィックハンドルへ画像を読み直す( 大きさが違えば -1、成功は 0。分割版は、配列の各ハンドルに読み直す )
int ReloadGraph(const char* FileName, int GrHandle, int ReverseFlag = 0);

// グラフィック復元関数を登録する( NULL でデフォルトに戻す )、実行する
int SetRestoreGraphCallback(void (*Callback)(void));
int SetRestoreShredPoint(void (*ShredPoint)(void));
int RunRestoreShred(void);
int ReloadGraphWithStrLen(const char* FileName, size_t FileNameLength, int GrHandle, int ReverseFlag = 0);
int ReloadReverseGraph(const char* FileName, int GrHandle);
int ReloadReverseGraphWithStrLen(const char* FileName, size_t FileNameLength, int GrHandle);
int ReloadDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray, int ReverseFlag = 0);
int ReloadDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray, int ReverseFlag = 0);
int ReloadDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray, int ReverseFlag = 0);
int ReloadDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray, int ReverseFlag = 0);
int ReloadReverseDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray);
int ReloadReverseDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray);
int ReloadReverseDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray);
int ReloadReverseDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray);

// 画像ファイルを読みこんで画面に描画する( 描画したあと、画像は削除される )
int LoadGraphScreen(int x, int y, const char* GraphName, int TransFlag);

int DrawGraph(int x, int y, int GrHandle, int TransFlag);
int DrawGraphF(float xf, float yf, int GrHandle, int TransFlag);
int DrawExtendGraph(int x1, int y1, int x2, int y2, int GrHandle, int TransFlag);
int DrawTurnGraph(int x, int y, int GrHandle, int TransFlag);
int DrawReverseGraph(int x, int y, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph(int x, int y, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph2(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph3(int x, int y, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);

// 自由変形描画( 頂点は、画像の 左上、右上、右下、左下 の順 )
int DrawModiGraph(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int GrHandle, int TransFlag);
int DrawModiGraphF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag);

// Zバッファに対して画像を描く( WriteZMode：DX_ZWRITE_MASK なら、描いた所を書き込めなくする。DX_ZWRITE_CLEAR なら、書き込めるようにする。常に 0 を返す )
// 描いた画像の、不透明な画素( α が 0 より大きい )が、Zバッファに書かれる。画面の色は変わらない。Zバッファの有効が TRUE のときだけ、書かれる
int DrawGraphToZBuffer(int X, int Y, int GrHandle, int WriteZMode);
int DrawTurnGraphToZBuffer(int x, int y, int GrHandle, int WriteZMode);
int DrawReverseGraphToZBuffer(int x, int y, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawExtendGraphToZBuffer(int x1, int y1, int x2, int y2, int GrHandle, int WriteZMode);
int DrawRotaGraphToZBuffer(int x, int y, double ExRate, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFastToZBuffer(int x, int y, float ExRate, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast2ToZBuffer(int x, int y, int cx, int cy, float ExtRate, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast3ToZBuffer(int x, int y, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph2ToZBuffer(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph3ToZBuffer(int x, int y, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawModiGraphToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int GrHandle, int WriteZMode);

// 画像の指定矩形部分(SrcX, SrcY, Width, Height)だけを自由変形描画( 頂点は、左上、右上、右下、左下の順 )。画像からはみ出す分は、頂点も合わせて切る
int DrawRectModiGraph(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag);

// チップ( 同じ大きさの画像 )を並べたマップの描画
//   1つ目：画面の (Sx, Sy) から、XNum x YNum 個。MapData は、チップ番号の配列( -1 は描かない )、MapDataPitch は、1行の個数。ChipGrHandle[ チップ番号 ] の画像を使う
//   2つ目、DrawChipMap2：マップ全体( MapWidth x MapHeight )の、( MapDrawPointX, MapDrawPointY ) から MapDrawWidth x MapDrawHeight 個を、画面の (ScreenX, ScreenY) へ描く
int DrawChipMap(int Sx, int Sy, int XNum, int YNum, const int* MapData, int ChipTypeNum, int MapDataPitch, const int* ChipGrHandle, int TransFlag);
int DrawChipMap(int MapWidth, int MapHeight, const int* MapData, int ChipTypeNum, const int* ChipGrHandle, int TransFlag, int MapDrawPointX, int MapDrawPointY, int MapDrawWidth, int MapDrawHeight, int ScreenX, int ScreenY);
int DrawChipMap2(int MapWidth, int MapHeight, const int* MapData, int ChipTypeNum, const int* ChipGrHandle, int TransFlag, int MapDrawPointX, int MapDrawPointY, int MapDrawWidth, int MapDrawHeight, int ScreenX, int ScreenY);

// 画像を、(x1,y1)-(x2,y2) の範囲に、タイル状に並べて描画する( Tx, Ty：元画像のどこから貼り始めるか。ExtRate：拡大率。Angle：回転角度( ラジアン ) )
int DrawTile(int x1, int y1, int x2, int y2, int Tx, int Ty, double ExtRate, double Angle, int GrHandle, int TransFlag);

// ---- ポリゴン描画( 頂点ごとの座標・UV・色を指定して、三角形を描く ) ----
// 2D描画に使う頂点( 公開用 )。色は b, g, r, a の順
typedef struct tagVERTEX
{
	float         x, y;
	float         u, v;
	unsigned char b, g, r, a;
} VERTEX;

// 2D描画に使う頂点( DrawPrimitive2D 用 )。pos.z が Z 値、rhw は使わない
typedef struct tagVERTEX2D
{
	VECTOR   pos;
	float    rhw;
	COLOR_U8 dif;
	float    u, v;
} VERTEX2D, *LPVERTEX2D;

#ifndef DX_PRIMTYPE_POINTLIST
#define DX_PRIMTYPE_POINTLIST     (1)
#define DX_PRIMTYPE_LINELIST      (2)
#define DX_PRIMTYPE_LINESTRIP     (3)
#define DX_PRIMTYPE_TRIANGLELIST  (4)
#define DX_PRIMTYPE_TRIANGLESTRIP (5)
#define DX_PRIMTYPE_TRIANGLEFAN   (6)
#endif

// 三角形の集合を描く( 頂点の数は PolygonNum x 3。GrHandle に DX_NONE_GRAPH を指定すると、画像なし )
//   UVScaling：TRUE なら、UV を「画像の中の位置( 0〜1 )」として扱う( 分割した画像のハンドルなどで使う )。FALSE なら、テクスチャ全体に対する値
int DrawPolygon(const VERTEX* VertexArray, int PolygonNum, int GrHandle, int TransFlag, int UVScaling = FALSE);
int DrawPolygon2D(const VERTEX2D* VertexArray, int PolygonNum, int GrHandle, int TransFlag);
// 頂点インデックス付き( IndexArray の PolygonNum x 3 個で、VertexArray の頂点を選ぶ )
int DrawPolygonIndexed2D(const VERTEX2D* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum, int GrHandle, int TransFlag);
int DrawPolygon32bitIndexed2D(const VERTEX2D* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum, int GrHandle, int TransFlag);
// プリミティブの種類( DX_PRIMTYPE_TRIANGLELIST、TRIANGLESTRIP、TRIANGLEFAN )を指定して描く。点と線の種類は、まだ使えない( -1 )
int DrawPolygonBase(const VERTEX* VertexArray, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag, int UVScaling = FALSE);
int DrawCircleGauge(int CenterX, int CenterY, double Percent, int GrHandle, double StartPercent = 0.0, double Scale = 1.0, int ReverseX = FALSE, int ReverseY = FALSE);
int DrawCircleGaugeF(float CenterX, float CenterY, double Percent, int GrHandle, double StartPercent = 0.0, double Scale = 1.0, int ReverseX = FALSE, int ReverseY = FALSE);
int DrawRectModiGraphF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag);

// 画像の指定矩形部分(SrcX, SrcY, Width, Height)だけを、(DestX, DestY) に等倍で描画する
int DrawRectGraph(int DestX, int DestY, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectGraphF(float DestX, float DestY, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);

// 画像描画の続き：float 版、高速版( Fast )、矩形指定版( Rect )
int DrawExtendGraphF(float x1f, float y1f, float x2f, float y2f, int GrHandle, int TransFlag);
int DrawTurnGraphF(float xf, float yf, int GrHandle, int TransFlag);
int DrawReverseGraphF(float xf, float yf, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphF(float xf, float yf, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph2F(float xf, float yf, float cxf, float cyf, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraph3F(float xf, float yf, float cxf, float cyf, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast(int x, int y, float ExRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast2(int x, int y, int cx, int cy, float ExtRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast3(int x, int y, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFastF(float xf, float yf, float ExRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast2F(float xf, float yf, float cxf, float cyf, float ExtRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRotaGraphFast3F(float xf, float yf, float cxf, float cyf, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectGraphF2(float DestX, float DestY, float SrcX, float SrcY, float SrcWidth, float SrcHeight, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectExtendGraph(int DestX1, int DestY1, int DestX2, int DestY2, int SrcX, int SrcY, int SrcWidth, int SrcHeight, int GraphHandle, int TransFlag);
int DrawRectExtendGraphF(float DestX1, float DestY1, float DestX2, float DestY2, int SrcX, int SrcY, int SrcWidth, int SrcHeight, int GraphHandle, int TransFlag);
int DrawRectExtendGraphF2(float DestX1, float DestY1, float DestX2, float DestY2, float SrcX, float SrcY, float SrcWidth, float SrcHeight, int GraphHandle, int TransFlag);
int DrawRectRotaGraph(int x, int y, int SrcX, int SrcY, int Width, int Height, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraph2(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraph3(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphF(float x, float y, int SrcX, int SrcY, int Width, int Height, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraph2F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraph3F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, double ExtRateX, double ExtRateY, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFast(int x, int y, int SrcX, int SrcY, int Width, int Height, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFast2(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFast3(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFastF(float x, float y, int SrcX, int SrcY, int Width, int Height, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFast2F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);
int DrawRectRotaGraphFast3F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, float ExtRateX, float ExtRateY, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag = FALSE, int ReverseYFlag = FALSE);

// 読み込んだハンドルを解放する
int DeleteGraph(int GrHandle);

// 描画対象にできるグラフィックハンドル(画面)を作成する
// ( UseAlphaChannel: TRUE:アルファチャンネル付きで作成する  FALSE:作成しない )
int MakeScreen(int SizeX, int SizeY, int UseAlphaChannel);

// グラフィックハンドルが持つ画像のサイズを得る( DX_SCREEN_BACK なら画面のサイズ )
int GetGraphSize(int GrHandle, int* SizeXBuf, int* SizeYBuf);

// すべてのグラフィックハンドルを削除する
int InitGraph(void);

// 指定の画像の指定部分だけを抜き出して、新たなグラフィックハンドルを作成する( テクスチャは元のハンドルと共有する )
int DerivationGraph(int SrcX, int SrcY, int Width, int Height, int SrcGraphHandle);

// 画像ファイルを読みこんで、AllNum 個に分割したグラフィックハンドルを HandleArray に入れる
// ( 左から右、上から下の順。XStride、YStride が 0 のときは XSize、YSize を使う。NotUse3DFlag は使わない )
int LoadDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray, int NotUse3DFlag = FALSE, int XStride = 0, int YStride = 0);

// 以降に読み込む画像の「透過色」を設定する( アルファチャンネルのない画像に効く。既定は黒 )
int SetTransColor(int Red, int Green, int Blue);
int GetTransColor(int* Red, int* Green, int* Blue);

// グラフィックハンドルの画像のサイズを float で得る
int GetGraphSizeF(int GrHandle, float* SizeXBuf, float* SizeYBuf);

// グラフィックハンドルの数を得る
int GetGraphNum(void);

// 画像ファイル読み込み時に、乗算済みアルファ画像に変換するかどうかを設定する( TRUE:変換する  FALSE:変換しない( 既定 ) )
int SetUsePremulAlphaConvertLoad(int UseFlag);

// 空のグラフィックハンドルを作成する( 中身は透明な黒。描画先にはできない。NotUse3DFlag は使わない )
// ( GetDrawScreenGraph、BltDrawValidGraph のコピー先に使う )
int MakeGraph(int SizeX, int SizeY, int NotUse3DFlag = FALSE);

// 次に MakeScreen で作る画面の設定を保存する( 値の保存のみ。本家と同じ )
int SetCreateDrawValidGraphMultiSample(int Samples, int Quality);
int SetCreateGraphColorBitDepth(int BitDepth);
int SetDrawValidFloatTypeGraphCreateFlag(int Flag);
int SetCreateDrawValidGraphChannelNum(int ChannelNum);
// 次に MakeScreen で作る画面に、専用のZバッファも作るか( 既定は TRUE )。本家と同じく、値の保存のみ
int SetDrawValidGraphCreateZBufferFlag(int Flag);
int GetDrawValidGraphCreateZBufferFlag(void);
// 次に MakeScreen で作る画面の、Zバッファのビット深度( 16、24、32。それ以外は 16 として使う )。Get は、保存値が 0 なら 16 を返す
int SetCreateDrawValidGraphZBufferBitDepth(int BitDepth);
int GetCreateDrawValidGraphZBufferBitDepth(void);

// ブレンド画像：画像ファイルを、ブレンド画像として読み込む( 画像の赤成分が、α成分になる )
int LoadBlendGraph(const char* FileName);
int LoadBlendGraphWithStrLen(const char* FileName, size_t FileNameLength);
// 通常の画像の読み込みを、ブレンド画像として読み込むか( TRUE：赤成分をα成分にする。既定は FALSE )
int SetUseBlendGraphCreateFlag(int Flag);
// 透過色機能を使うかどうか( 既定は TRUE )
int SetUseTransColor(int Flag);
// 読み込んだ画像の読み込み元を控えるか( 既定は TRUE )。控えないと、デフォルトの復元の対象にならない
int SetUseGraphBaseDataBackup(int Flag);
int GetUseGraphBaseDataBackup(void);
int GetUseBlendGraphCreateFlag(void);
// ブレンド画像( ワイプ )と合成して、画像を等倍描画する( 描いたあと、ブレンド画像の設定は元に戻る )
int DrawBlendGraph(int x, int y, int GrHandle, int TransFlag, int BlendGraph, int BorderParam, int BorderRange);
int DrawBlendGraphF(float x, float y, int GrHandle, int TransFlag, int BlendGraph, int BorderParam, int BorderRange);
// ブレンド画像の起点座標( bx, by )を指定する版
int DrawBlendGraphPos(int x, int y, int GrHandle, int TransFlag, int bx, int by, int BlendGraph, int BorderParam, int BorderRange);



// 次に MakeScreen で作る画面の設定を得る
int GetCreateDrawValidGraphMultiSample(int* Samples, int* Quality);
int GetCreateGraphColorBitDepth(void);
int GetDrawValidFloatTypeGraphCreateFlag(void);
int GetCreateDrawValidGraphChannelNum(void);

// グラフィックハンドルの画像を、指定の色( 0〜255 )で塗りつぶす
int FillGraph(int GrHandle, int Red, int Green, int Blue, int Alpha = 255);
int FillRectGraph(int GrHandle, int x, int y, int Width, int Height, int Red, int Green, int Blue, int Alpha = 255);




