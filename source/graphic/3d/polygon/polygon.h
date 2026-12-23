#pragma once

#include "../../../system/types.h"

struct VERTEX3D
{
    // 座標
    VECTOR pos;
    // 法線
    VECTOR norm;
    // ディフューズカラー
    COLOR_U8 dif;
    // スペキュラカラー
    COLOR_U8 spc;
    // テクスチャ座標
    float u, v;
};

// ---- Zバッファ ----
// 3D描画だけに反映する版
int SetUseZBuffer3D(int Flag);
int SetWriteZBuffer3D(int Flag);
int SetZBufferCmpType3D(int CmpType);
int SetZBias3D(int Bias);
// Z値を反転した方式( リバースZ )にするか( 初期化前のみ有効。初期化後は -1。既定 FALSE )
int SetUseReversedZ(int Flag);

// 値の大きい座標の描画の崩れを抑える処理を使うか( 初期化前のみ有効。初期化後は -1。既定 FALSE。描画への反映は、3D の点、線、三角形だけ )
int SetUseLarge3DPositionSupport(int UseFlag);

// ---- Zバッファの画像と大きさ ----
// 描画先が使うZバッファを、指定した画像( 専用のZバッファを持つ MakeScreen の画面 )のものにする( DX_SCREEN_BACK で、元に戻す )
// 描画先が画像のとき：指定した画像が、描画先以上の大きさのときだけ、そのZバッファを使う。そうでなければ、描画先の専用のZバッファを使う
// 描画先が裏画面のとき：指定した画像が、裏画面と同じ大きさのときだけ、そのZバッファを使う
// 指定した画像を DeleteGraph すると、DX_SCREEN_BACK に戻る。SetDrawScreen では戻らない。DX12Lib_Init の前は -1
int SetDrawZBuffer(int DrawScreen);

// 画面用のZバッファの大きさ。本家( D3D11 )と同じく、何もしない( 常に 0 )
int SetZBufferSize(int ZBufferSizeX, int ZBufferSizeY);

// 画面用のZバッファのビット深度( 16、24、32 )。DX12Lib_Init の前だけ有効( 後は、何もせず 0 )。0 より大きく、16、24、32 以外なら -1
int SetZBufferBitDepth(int BitDepth);

// ---- ポリゴンカリング ----
#define DX_CULLING_NONE		(0)		// カリングなし
#define DX_CULLING_LEFT		(1)		// 背面を左回りでカリング
#define DX_CULLING_RIGHT	(2)		// 背面を右回りでカリング
#define DX_CULLING_NUM		(3)		// カリングモードの数

// 2D では、DrawPolygon、DrawPolygon2D 系、DrawPrimitive2D 系、DrawBoxSet に効く( DrawBox、DrawGraph などには効かない )
int SetUseBackCulling(int Flag);
// SetUseBackCulling の旧名称
int SetUseCullingFlag(int Flag);
int GetUseBackCulling(void);

// ---- テクスチャ座標変換( 3D の描画で使う ) ----
// 移動、拡大、回転( 回転の中心は RotCenterU、RotCenterV )を指定する
int SetTextureAddressTransform(float TransU, float TransV, float ScaleU, float ScaleV, float RotCenterU, float RotCenterV, float Rotate);
// 行列で指定する
int SetTextureAddressTransformMatrix(MATRIX Matrix);
// 変換をしない状態に戻す
int ResetTextureAddressTransform(void);

// ---- 3D の図形の描画 ----
// ( フォグは未対応 )
int DrawPixel3D(VECTOR Pos, unsigned int Color);
int DrawPixel3DD(VECTOR_D Pos, unsigned int Color);
int DrawLine3D(VECTOR Pos1, VECTOR Pos2, unsigned int Color);
int DrawLine3DD(VECTOR_D Pos1, VECTOR_D Pos2, unsigned int Color);
int DrawTriangle3D(VECTOR Pos1, VECTOR Pos2, VECTOR Pos3, unsigned int Color, int FillFlag);
int DrawTriangle3DD(VECTOR_D Pos1, VECTOR_D Pos2, VECTOR_D Pos3, unsigned int Color, int FillFlag);
int DrawCube3D(VECTOR Pos1, VECTOR Pos2, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCube3DD(VECTOR_D Pos1, VECTOR_D Pos2, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawSphere3D(VECTOR CenterPos, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawSphere3DD(VECTOR_D CenterPos, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);

