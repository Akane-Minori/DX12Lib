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
    // 補助テクスチャ座標( 値を持つだけ )
    float su, sv;
};

// 旧バージョン用の頂点
struct VERTEX_3D
{
    // 座標
    VECTOR pos;
    // 色( 青、緑、赤、α の順 )
    unsigned char b, g, r, a;
    // テクスチャ座標
    float u, v;
};
typedef VERTEX_3D *LPVERTEX_3D;

// DrawCubeSet3D に渡す立方体 1 個分
struct CUBEDATA
{
    // 対角の座標
    VECTOR Pos1;
    VECTOR Pos2;
    // ディフューズカラー
    COLOR_U8 DifColor;
    // スペキュラカラー
    COLOR_U8 SpcColor;
};
typedef CUBEDATA *LPCUBEDATA;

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
int DrawCubeSet3D(CUBEDATA *CubeDataArray, int Num, int FillFlag);
int DrawCapsule3D(VECTOR Pos1, VECTOR Pos2, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCapsule3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCylinder3D(VECTOR Pos1, VECTOR Pos2, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCylinder3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawTube3D(VECTOR Pos1, VECTOR Pos2, float r1, float r2, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawTube3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r1, double r2, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCone3D(VECTOR TopPos, VECTOR BottomPos, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);
int DrawCone3DD(VECTOR_D TopPos, VECTOR_D BottomPos, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag);

// ---- 画像を貼れる 3D の描画 ----
// GrHandle に DX_NONE_GRAPH を指定すると、画像なし。インデックスが範囲外なら -1
int DrawPolygon3D(const VERTEX3D *Vertex, int PolygonNum, int GrHandle, int TransFlag);
int DrawPolygonIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned short *Indices, int PolygonNum, int GrHandle, int TransFlag);
int DrawPolygon32bitIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned int *Indices, int PolygonNum, int GrHandle, int TransFlag);
int DrawPrimitive3D(const VERTEX3D *Vertex, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPrimitiveIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned short *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPrimitive32bitIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned int *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag);

// ---- 旧バージョン用( VERTEX_3D )。ライティングはしない ----
int DrawPolygon3DBase(const VERTEX_3D *Vertex, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPolygonIndexed3DBase(const VERTEX_3D *Vertex, int VertexNum, const unsigned short *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPolygon32bitIndexed3DBase(const VERTEX_3D *Vertex, int VertexNum, const unsigned int *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPolygon3D(const VERTEX_3D *Vertex, int PolygonNum, int GrHandle, int TransFlag);
int DrawPolygon3D2(const VERTEX_3D *Vertex, int PolygonNum, int GrHandle, int TransFlag);

// ---- ビルボード( 常にカメラの方を向く画像 )。ライティングはしない ----
// cx、cy は画像内の中心( 0.0～1.0。cy は下が 0.0 )、Size は横幅、Angle はラジアン
int DrawBillboard3D(VECTOR Pos, float cx, float cy, float Size, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = 0, int ReverseYFlag = 0);
// 画像の一部を使う。幅か高さが 0 以下なら -1。それ以外は、本家と同じく常に 0
int DrawRectBillboard3D(VECTOR Pos, int SrcX, int SrcY, int SrcWidth, int SrcHeight, float cx, float cy, float Size, float Angle, int GrHandle, int TransFlag, int ReverseXFlag = 0, int ReverseYFlag = 0);
// 4 点は、Pos からの相対( 左上、右上、右下、左下の順 )
int DrawModiBillboard3D(VECTOR Pos, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag);

// ---- 画像の 3D 描画( 常にカメラの方を向く。画像の 1 画素が、拡大率 1 のときワールドの 1 )----
int DrawGraph3D(float x, float y, float z, int GrHandle, int TransFlag);
int DrawExtendGraph3D(float x, float y, float z, double ExRateX, double ExRateY, int GrHandle, int TransFlag);
int DrawRotaGraph3D(float x, float y, float z, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = 0, int ReverseYFlag = 0);
// cx、cy は回転の中心( 画素。cy は下が 0 )
int DrawRota2Graph3D(float x, float y, float z, float cx, float cy, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int TransFlag, int ReverseXFlag = 0, int ReverseYFlag = 0);

// ---- 頂点バッファ、インデックスバッファ ----
#define DX_VERTEX_TYPE_NORMAL_3D	(0)		// VERTEX3D
#define DX_VERTEX_TYPE_SHADER_3D	(1)		// VERTEX3DSHADER( 未対応 )
#define DX_INDEX_TYPE_16BIT			(0)
#define DX_INDEX_TYPE_32BIT			(1)

int CreateVertexBuffer(int VertexNum, int VertexType);
int DeleteVertexBuffer(int VertexBufHandle);
int InitVertexBuffer(void);
int SetVertexBufferData(int SetIndex, const void *VertexData, int VertexNum, int VertexBufHandle);
void *GetBufferVertexBuffer(int VertexBufHandle);
// GetBufferVertexBuffer で書き換えたあとに呼ぶ
int UpdateVertexBuffer(int VertexBufHandle, int UpdateStartIndex, int UpdateVertexNum);
int CreateIndexBuffer(int IndexNum, int IndexType);
int DeleteIndexBuffer(int IndexBufHandle);
int InitIndexBuffer(void);
int SetIndexBufferData(int SetIndex, const void *IndexData, int IndexNum, int IndexBufHandle);
void *GetBufferIndexBuffer(int IndexBufHandle);
int UpdateIndexBuffer(int IndexBufHandle, int UpdateStartIndex, int UpdateIndexNum);

// 頂点バッファの描画。本家と同じく、SetDrawBright と BlendParam は頂点の色に掛からない
int DrawPolygon3D_UseVertexBuffer(int VertexBufHandle, int GrHandle, int TransFlag);
int DrawPrimitive3D_UseVertexBuffer(int VertexBufHandle, int PrimitiveType, int GrHandle, int TransFlag);
int DrawPrimitive3D_UseVertexBuffer2(int VertexBufHandle, int PrimitiveType, int StartVertex, int UseVertexNum, int GrHandle, int TransFlag);
int DrawPolygonIndexed3D_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle, int GrHandle, int TransFlag);
int DrawPrimitiveIndexed3D_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle, int PrimitiveType, int GrHandle, int TransFlag);
// StartVertex と UseVertexNum は、本家と同じく使わない
int DrawPrimitiveIndexed3D_UseVertexBuffer2(int VertexBufHandle, int IndexBufHandle, int PrimitiveType, int BaseVertex, int StartVertex, int UseVertexNum, int StartIndex, int UseIndexNum, int GrHandle, int TransFlag);


// ---- ユーザーシェーダーを使う 3D の描画 ----
// VS か PS が未指定なら、何も描かずに 0( 本家と違う )
int DrawPrimitive3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, int PrimitiveType);
int DrawPolygon3DToShader(const VERTEX3DSHADER* VertexArray, int PolygonNum);

