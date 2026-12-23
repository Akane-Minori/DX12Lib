// 3D の図形の頂点を溜めて描く

#include "../../graphic_internal.h"
#include "../../screen/screen.h"
#include "../../screen/screen_internal.h"
#include "../../draw_setting/draw_setting.h"
#include "../../draw_setting/draw_setting_internal.h"
#include "../../../system/math/math.h"
#include "../../../system/log/log.h"
#include "../camera/camera.h"
#include "../camera/camera_internal.h"
#include "../3d_internal.h"
#include "../light/light_internal.h"
#include "polygon.h"

#include <cmath>
#include <cstring>
#include <vector>

UINT g_Polygon3DVBUsed = 0;

// 行列の定数( シェーダーの Matrix3DConstants と同じ並び )
struct Matrix3DConstants
{
	float World[3][4];
	float View[3][4];
	float Projection[4][4];
};

// 溜めているバッチの状態( 行列と描画可能領域は、バッチを始めたときのものを持つ )
static UINT g_BatchVertexCount = 0;
static int g_BatchType = Polygon3DType_Triangle;
static unsigned int g_BatchMatrixSerial = 0;
static Matrix3DConstants g_BatchMatrix;
static RECT g_BatchArea;

static UINT g_FrameEnd = MaxFramePolygon3DVertexCount;
static bool g_OverflowLogged = false;

// ライティング用のバッファの、書き込み位置と終わり
static UINT g_LightUsed = 0;
static UINT g_LightEnd = Polygon3DLightBytesPerFrame;

void Polygon3D_ResetFrameBuffer(UINT FrameSlot)
{
	g_Polygon3DVBUsed = FrameSlot * MaxFramePolygon3DVertexCount;
	g_FrameEnd = g_Polygon3DVBUsed + MaxFramePolygon3DVertexCount;
	g_OverflowLogged = false;
	g_LightUsed = FrameSlot * Polygon3DLightBytesPerFrame;
	g_LightEnd = g_LightUsed + Polygon3DLightBytesPerFrame;
}

// 今の描画可能領域と行列を、バッチに取り込む( 本家と同じく、射影行列に、ビューポート行列と、API のビューポート行列の逆行列を掛ける )
static void CaptureBatchMatrix()
{
	if (!DrawSetting_GetDrawArea(&g_BatchArea))
	{
		g_BatchArea.left = 0;
		g_BatchArea.top = 0;
		g_BatchArea.right = g_CurrentTargetWidth;
		g_BatchArea.bottom = g_CurrentTargetHeight;
	}

	MATRIX world, view, projection, viewport, antiF;
	GetTransformToWorldMatrix(&world);
	GetTransformToViewMatrix(&view);
	GetTransformToProjectionMatrix(&projection);
	GetTransformToViewportMatrix(&viewport);

	MATRIX_D apiViewport, anti;
	GetTransformToAPIViewportMatrixD(&apiViewport);
	CreateInverseMatrixD(&anti, &apiViewport);
	ConvertMatrixDtoF(&antiF, &anti);

	CreateMultiplyMatrix(&projection, &projection, &viewport);
	CreateMultiplyMatrix(&projection, &projection, &antiF);

	for (int r = 0; r < 4; r++)
	{
		for (int c = 0; c < 4; c++)
		{
			if (r < 3)
			{
				g_BatchMatrix.World[r][c] = world.m[c][r];
				g_BatchMatrix.View[r][c] = view.m[c][r];
			}
			g_BatchMatrix.Projection[r][c] = projection.m[c][r];
		}
	}
}

Polygon3DVertex *Polygon3D_Reserve(int Type, size_t VertexCount, int Blend)
{
	const int alphaTest = DrawSetting_GetAlphaTestKey();
	const int cull = Type == Polygon3DType_Triangle ? Culling_GetDrawMode() : 0;
	const unsigned int serial = Camera_GetMatrixSerial();

	if (g_BatchKind != BatchKind::Polygon3D || g_BatchType != Type || g_BatchBlend != Blend || g_BatchAlphaTest != alphaTest
		|| g_BatchCull != cull || g_BatchMatrixSerial != serial || g_BatchVertexCount + VertexCount > MaxPolygon3DBatchVertexCount)
	{
		FlushCurrentBatch();

		g_BatchKind = BatchKind::Polygon3D;
		g_BatchType = Type;
		g_BatchBlend = Blend;
		g_BatchAlphaTest = alphaTest;
		g_BatchCull = cull;
		g_BatchMatrixSerial = serial;
		CaptureBatchMatrix();
	}

	const size_t index = (size_t)g_Polygon3DVBUsed + g_BatchVertexCount;
	if (index + VertexCount > g_FrameEnd)
	{
		if (!g_OverflowLogged)
		{
			g_OverflowLogged = true;
			LogFileAdd_Internal(1, "Draw dropped: per-frame 3D polygon buffer is full\n");
		}
		return nullptr;
	}
	g_BatchVertexCount += (UINT)VertexCount;
	return g_pPolygon3DVBMapped + index;
}

// 3D の Zバッファの状態を、1 つの値にまとめる( 並びは DrawSetting_GetZKey2D と同じ )
static unsigned long long GetZKey3D()
{
	if (!g_ZEnable3D) return 0;
	return 1ULL | (g_ZWrite3D ? 2ULL : 0ULL) | ((unsigned long long)(g_ZCmpType3D & 15) << 2) | ((unsigned long long)(unsigned int)g_ZBias3D << 8);
}

void Polygon3D_FlushBatch()
{
	const UINT count = g_BatchVertexCount;
	g_BatchVertexCount = 0;
	if (count == 0) return;

	// 描画可能領域が空のときは、描かない
	if (g_BatchArea.right <= g_BatchArea.left || g_BatchArea.bottom <= g_BatchArea.top) return;

	const unsigned long long zKey = GetZKey3D();
	const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
	ID3D12PipelineState *pso = Polygon3D_GetPSO(g_BatchType, g_BatchBlend, g_CurrentTargetFormat, g_CurrentTargetSamples,
		useDepth ? zKey : 0, useDepth ? Screen_GetBoundDepthFormat() : 0, g_BatchCull);
	if (pso != nullptr)
	{
		D3D12_VERTEX_BUFFER_VIEW vbv = {};
		vbv.BufferLocation = Polygon3D_GetVertexBuffer()->GetGPUVirtualAddress() + sizeof(Polygon3DVertex) * (UINT64)g_Polygon3DVBUsed;
		vbv.SizeInBytes = (UINT)(sizeof(Polygon3DVertex) * count);
		vbv.StrideInBytes = sizeof(Polygon3DVertex);

		g_pCmdList->SetGraphicsRootSignature(Polygon3D_GetRootSignature());
		g_pCmdList->SetPipelineState(pso);
		Graphic_SetAlphaTestConstants(0, g_BatchAlphaTest);
		g_pCmdList->SetGraphicsRoot32BitConstants(1, 40, &g_BatchMatrix, 0);

		// 本家と同じく、ビューポートは描画可能領域にする
		const D3D12_VIEWPORT viewport = { (float)g_BatchArea.left, (float)g_BatchArea.top,
			(float)(g_BatchArea.right - g_BatchArea.left), (float)(g_BatchArea.bottom - g_BatchArea.top), 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &viewport);

		g_pCmdList->IASetPrimitiveTopology(g_BatchType == Polygon3DType_Point ? D3D_PRIMITIVE_TOPOLOGY_POINTLIST
			: g_BatchType == Polygon3DType_Line ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
		g_pCmdList->DrawInstanced(count, 1, 0, 0);

		// 2D の描画は描画先全体のビューポートを使うので、戻す
		const D3D12_VIEWPORT full = { 0.0f, 0.0f, (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight, 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &full);
	}
	if (useDepth) Screen_RestoreBoundTarget();
	g_Polygon3DVBUsed += count;
}

// ------------------------------------------------------------------------------------------------
// 3D の図形を描く関数
// ------------------------------------------------------------------------------------------------

// 描けるか調べる。1：描く、0：何もせず 0 を返す、-1：失敗( 本家と同じ順番 )
static int CheckDraw3D()
{
	if (g_pDevice == nullptr) return -1;

	RECT area;
	if (DrawSetting_GetDrawArea(&area) && (area.left == area.right || area.top == area.bottom)) return 0;

	// ブレンド画像は使えない
	BlendGraphSetting blendGraph;
	DrawSetting_GetBlendGraphRaw(&blendGraph);
	if (blendGraph.Handle > 0) return -1;

	return g_CmdListOpen ? 1 : 0;
}

// 頂点の色( 本家と同じ整数の計算。明るさを掛けて、α はブレンドのパラメータ )
static COLOR_U8 MakeColor3D(unsigned int Color)
{
	int red = 255, green = 255, blue = 255;
	DrawSetting_GetBright(&red, &green, &blue);

	COLOR_U8 c;
	c.r = (BYTE)(red * (int)((Color >> 16) & 0xff) / 255);
	c.g = (BYTE)(green * (int)((Color >> 8) & 0xff) / 255);
	c.b = (BYTE)(blue * (int)(Color & 0xff) / 255);
	c.a = (BYTE)(DrawSetting_GetBlendMode() != DX_BLENDMODE_NOBLEND ? DrawSetting_GetBlendParam() : 255);
	return c;
}

// 頂点を積む( Count は図形の区切りの数 )
static void PushVertices(int Type, const VECTOR *Pos, int Count, unsigned int Color)
{
	Polygon3DVertex *v = Polygon3D_Reserve(Type, (size_t)Count, DrawSetting_GetRenderBlend(false));
	if (v == nullptr) return;
	const COLOR_U8 color = MakeColor3D(Color);
	for (int i = 0; i < Count; i++)
	{
		v[i].pos = Pos[i];
		v[i].color = color;
	}
}

static void PushTriangle(VECTOR Pos1, VECTOR Pos2, VECTOR Pos3, unsigned int Color, int FillFlag)
{
	if (FillFlag)
	{
		const VECTOR pos[3] = { Pos1, Pos2, Pos3 };
		PushVertices(Polygon3DType_Triangle, pos, 3, Color);
	}
	else
	{
		const VECTOR pos[6] = { Pos1, Pos2, Pos2, Pos3, Pos3, Pos1 };
		PushVertices(Polygon3DType_Line, pos, 6, Color);
	}
}

// SetUseLarge3DPositionSupport：基準の座標を行列に移して、頂点の値を小さくする( 本家と同じ )
struct Large3DBackup
{
	MATRIX_D World, View;
};

static void BeginLarge3D(Large3DBackup *Backup, VECTOR_D Base)
{
	GetTransformToWorldMatrixD(&Backup->World);
	GetTransformToViewMatrixD(&Backup->View);

	MATRIX_D worldView, translate, world, identity;
	CreateMultiplyMatrixD(&worldView, &Backup->World, &Backup->View);
	CreateTranslationMatrixD(&translate, Base.x, Base.y, Base.z);
	CreateMultiplyMatrixD(&world, &translate, &worldView);
	CreateIdentityMatrixD(&identity);
	SetTransformToWorldD(&world);
	SetTransformToViewD(&identity);
}

static void EndLarge3D(const Large3DBackup *Backup)
{
	SetTransformToWorldD(&Backup->World);
	SetTransformToViewD(&Backup->View);
}

static VECTOR_D ToD(VECTOR v) { VECTOR_D r = { v.x, v.y, v.z }; return r; }
static VECTOR ToF(VECTOR_D v) { return VGet((float)v.x, (float)v.y, (float)v.z); }
static VECTOR Sub3D(VECTOR a, VECTOR b) { return VGet(a.x - b.x, a.y - b.y, a.z - b.z); }
static VECTOR_D Sub3DD(VECTOR_D a, VECTOR_D b) { VECTOR_D r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }

int DrawPixel3D(VECTOR Pos, unsigned int Color)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large) { BeginLarge3D(&backup, ToD(Pos)); Pos = VGet(0.0f, 0.0f, 0.0f); }
	PushVertices(Polygon3DType_Point, &Pos, 1, Color);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawPixel3DD(VECTOR_D Pos, unsigned int Color)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large) { BeginLarge3D(&backup, Pos); Pos = Sub3DD(Pos, Pos); }
	const VECTOR pos = ToF(Pos);
	PushVertices(Polygon3DType_Point, &pos, 1, Color);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawLine3D(VECTOR Pos1, VECTOR Pos2, unsigned int Color)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, ToD(Pos1));
		Pos2 = Sub3D(Pos2, Pos1);
		Pos1 = VGet(0.0f, 0.0f, 0.0f);
	}
	const VECTOR pos[2] = { Pos1, Pos2 };
	PushVertices(Polygon3DType_Line, pos, 2, Color);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawLine3DD(VECTOR_D Pos1, VECTOR_D Pos2, unsigned int Color)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, Pos1);
		Pos2 = Sub3DD(Pos2, Pos1);
		Pos1 = Sub3DD(Pos1, Pos1);
	}
	const VECTOR pos[2] = { ToF(Pos1), ToF(Pos2) };
	PushVertices(Polygon3DType_Line, pos, 2, Color);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawTriangle3D(VECTOR Pos1, VECTOR Pos2, VECTOR Pos3, unsigned int Color, int FillFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, ToD(Pos1));
		Pos2 = Sub3D(Pos2, Pos1);
		Pos3 = Sub3D(Pos3, Pos1);
		Pos1 = VGet(0.0f, 0.0f, 0.0f);
	}
	PushTriangle(Pos1, Pos2, Pos3, Color, FillFlag);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawTriangle3DD(VECTOR_D Pos1, VECTOR_D Pos2, VECTOR_D Pos3, unsigned int Color, int FillFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, Pos1);
		Pos2 = Sub3DD(Pos2, Pos1);
		Pos3 = Sub3DD(Pos3, Pos1);
		Pos1 = Sub3DD(Pos1, Pos1);
	}
	PushTriangle(ToF(Pos1), ToF(Pos2), ToF(Pos3), Color, FillFlag);
	if (large) EndLarge3D(&backup);
	return 0;
}


// ------------------------------------------------------------------------------------------------
// 立方体( ライティングするので、溜めずに 1 個ずつ描く )
// ------------------------------------------------------------------------------------------------

// 定数バッファ( polygon_3d.hlsl の Light3DConstants と同じ並び )
struct Light3DConstants
{
	Matrix3DConstants Matrix;
	COLOR_F MatDiffuse, MatSpecular, MatAmbientEmissive;
	float MatPower, MulSpecularColor, DiffuseSource, SpecularSource;
	int Lighting, LightNum, Pad[2];
	LightShaderParam Light[LIGHT_SHADER_NUM];
};

static void DrawLightVertices(int Type, const Polygon3DLightVertex *Vertex, int Count, const MATRIX &LightView)
{
	FlushCurrentBatch();
	CaptureBatchMatrix();
	if (g_BatchArea.right <= g_BatchArea.left || g_BatchArea.bottom <= g_BatchArea.top) return;

	// 定数バッファは 256 バイト単位
	const UINT constantSize = (UINT)(sizeof(Light3DConstants) + 255) & ~255u;
	const UINT vertexSize = (UINT)(sizeof(Polygon3DLightVertex) * Count + 255) & ~255u;
	if (g_LightUsed + constantSize + vertexSize > g_LightEnd)
	{
		if (!g_OverflowLogged)
		{
			g_OverflowLogged = true;
			LogFileAdd_Internal(1, "Draw dropped: per-frame 3D light buffer is full\n");
		}
		return;
	}

	Light3DConstants constants = {};
	constants.Matrix = g_BatchMatrix;
	constants.MatDiffuse = g_Light.Material.Diffuse;
	constants.MatSpecular = g_Light.Material.Specular;
	const COLOR_F &amb = g_Light.Material.Ambient, &emi = g_Light.Material.Emissive, &global = g_Light.GlobalAmbient;
	constants.MatAmbientEmissive = { global.r * amb.r + emi.r, global.g * amb.g + emi.g, global.b * amb.b + emi.b, global.a * amb.a + emi.a };
	constants.MatPower = g_Light.Material.Power < 0.00000000001f ? 0.00000000001f : g_Light.Material.Power;
	constants.MulSpecularColor = g_Light.NotUseSpecular ? 0.0f : 1.0f;
	constants.DiffuseSource = g_Light.MaterialNotUseVertexDiffuseColor ? 0.0f : 1.0f;
	constants.SpecularSource = g_Light.MaterialNotUseVertexSpecularColor ? 0.0f : 1.0f;
	constants.Lighting = g_Light.ProcessDisable ? 0 : 1;
	constants.LightNum = Light_BuildShaderParam(constants.Light, LightView);

	const UINT constantOffset = g_LightUsed;
	const UINT vertexOffset = constantOffset + constantSize;
	memcpy(g_pPolygon3DLightMapped + constantOffset, &constants, sizeof(constants));
	memcpy(g_pPolygon3DLightMapped + vertexOffset, Vertex, sizeof(Polygon3DLightVertex) * Count);
	g_LightUsed = vertexOffset + vertexSize;

	const unsigned long long zKey = GetZKey3D();
	const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
	ID3D12PipelineState *pso = Polygon3D_GetPSO(Type, DrawSetting_GetRenderBlend(false), g_CurrentTargetFormat, g_CurrentTargetSamples,
		useDepth ? zKey : 0, useDepth ? Screen_GetBoundDepthFormat() : 0, Type == Polygon3DType_Triangle ? Culling_GetDrawMode() : 0, 1);
	if (pso != nullptr)
	{
		const D3D12_GPU_VIRTUAL_ADDRESS base = Polygon3D_GetLightBuffer()->GetGPUVirtualAddress();
		D3D12_VERTEX_BUFFER_VIEW vbv = {};
		vbv.BufferLocation = base + vertexOffset;
		vbv.SizeInBytes = (UINT)(sizeof(Polygon3DLightVertex) * Count);
		vbv.StrideInBytes = sizeof(Polygon3DLightVertex);

		g_pCmdList->SetGraphicsRootSignature(Polygon3D_GetLightRootSignature());
		g_pCmdList->SetPipelineState(pso);
		Graphic_SetAlphaTestConstants(0, DrawSetting_GetAlphaTestKey());
		g_pCmdList->SetGraphicsRootConstantBufferView(1, base + constantOffset);

		const D3D12_VIEWPORT viewport = { (float)g_BatchArea.left, (float)g_BatchArea.top,
			(float)(g_BatchArea.right - g_BatchArea.left), (float)(g_BatchArea.bottom - g_BatchArea.top), 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &viewport);

		g_pCmdList->IASetPrimitiveTopology(Type == Polygon3DType_Line ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
		g_pCmdList->DrawInstanced((UINT)Count, 1, 0, 0);

		const D3D12_VIEWPORT full = { 0.0f, 0.0f, (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight, 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &full);
	}
	if (useDepth) Screen_RestoreBoundTarget();
}

// 本家と同じ頂点と順番で、立方体を作って描く
static void PushCube(VECTOR p1, VECTOR p2, unsigned int DifColor, unsigned int SpcColor, int FillFlag, const MATRIX &LightView)
{
	const COLOR_U8 dif = GetColorU8((DifColor >> 16) & 0xff, (DifColor >> 8) & 0xff, DifColor & 0xff,
		DrawSetting_GetBlendMode() == DX_BLENDMODE_NOBLEND ? 255 : DrawSetting_GetBlendParam());
	const COLOR_U8 spc = GetColorU8((SpcColor >> 16) & 0xff, (SpcColor >> 8) & 0xff, SpcColor & 0xff, 0);
	Polygon3DLightVertex out[36];

	if (g_Light.ProcessDisable == FALSE && FillFlag == TRUE)
	{
		// 面ごとに法線を持つ 4 頂点。corner の各ビットは x、y、z( 1 なら p2 側 )
		static const int corner[6][4] = { { 2, 3, 0, 1 }, { 7, 6, 5, 4 }, { 6, 2, 4, 0 }, { 3, 7, 1, 5 }, { 6, 7, 2, 3 }, { 0, 1, 4, 5 } };
		static const float normal[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 } };
		static const int order[6] = { 0, 1, 2, 3, 2, 1 };
		for (int f = 0; f < 6; f++)
		{
			for (int i = 0; i < 6; i++)
			{
				const int c = corner[f][order[i]];
				out[f * 6 + i] = { VGet((c & 1) ? p2.x : p1.x, (c & 2) ? p2.y : p1.y, (c & 4) ? p2.z : p1.z),
					VGet(normal[f][0], normal[f][1], normal[f][2]), dif, spc };
			}
		}
		DrawLightVertices(Polygon3DType_Triangle, out, 36, LightView);
		return;
	}

	static const int fillIndex[36] = { 0,1,3, 3,1,2, 3,2,7, 7,2,6, 2,1,6, 6,1,5, 1,0,5, 5,0,4, 0,3,4, 4,3,7, 7,6,4, 4,6,5 };
	static const int lineIndex[24] = { 0,1, 1,2, 2,3, 3,0, 0,4, 1,5, 2,6, 3,7, 4,5, 5,6, 6,7, 7,4 };
	// 8 頂点の位置( x、y、z。1 なら p2 側 )
	static const int side[8][3] = { { 0,1,1 }, { 1,1,1 }, { 1,1,0 }, { 0,1,0 }, { 0,0,1 }, { 1,0,1 }, { 1,0,0 }, { 0,0,0 } };
	const float n = 0.57735027f;
	const int *index = FillFlag == TRUE ? fillIndex : lineIndex;
	const int count = FillFlag == TRUE ? 36 : 24;
	for (int i = 0; i < count; i++)
	{
		const int *s = side[index[i]];
		out[i] = { VGet(s[0] ? p2.x : p1.x, s[1] ? p2.y : p1.y, s[2] ? p2.z : p1.z),
			VGet(s[0] ? n : -n, s[1] ? n : -n, s[2] ? n : -n), dif, spc };
	}
	DrawLightVertices(FillFlag == TRUE ? Polygon3DType_Triangle : Polygon3DType_Line, out, count, LightView);
}

int DrawCube3DD(VECTOR_D Pos1, VECTOR_D Pos2, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	// ライトは、行列を差し替える前のビュー行列で変換する
	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, Pos1);
		Pos2 = Sub3DD(Pos2, Pos1);
		Pos1 = Sub3DD(Pos1, Pos1);
	}
	PushCube(ToF(Pos1), ToF(Pos2), DifColor, SpcColor, FillFlag, lightView);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawCube3D(VECTOR Pos1, VECTOR Pos2, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawCube3DD(ToD(Pos1), ToD(Pos2), DifColor, SpcColor, FillFlag);
}

// ------------------------------------------------------------------------------------------------
// 球( 頂点の作り方と順番は、本家の DrawSphere3DD と同じ )
// ------------------------------------------------------------------------------------------------
// 円周率( 本家の DX_PI と同じ値 )
static const double Polygon3DPi = 3.1415926535897932384626433832795;

static void PushSphere(VECTOR Center, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag, const MATRIX &LightView)
{
	const int numH = DivNum + 4;
	const int numV = DivNum + 1;
	// 頂点が 1 周も作れない値は、描かない
	if (numH <= 0 || numV <= 0) return;

	const COLOR_U8 dif = GetColorU8((DifColor >> 16) & 0xff, (DifColor >> 8) & 0xff, DifColor & 0xff,
		DrawSetting_GetBlendMode() == DX_BLENDMODE_NOBLEND ? 255 : DrawSetting_GetBlendParam());
	const COLOR_U8 spc = GetColorU8((SpcColor >> 16) & 0xff, (SpcColor >> 8) & 0xff, SpcColor & 0xff, 0);

	std::vector<float> sinH(numH), cosH(numH), sinV(numV), cosV(numV);
	for (int i = 0; i < numH; i++)
	{
		const float angle = 2 * (float)Polygon3DPi / numH * i;
		sinH[i] = (float)sin(angle);
		cosH[i] = (float)cos(angle);
	}
	for (int i = 0; i < numV; i++)
	{
		const float angle = (float)Polygon3DPi / 2.0f - (float)Polygon3DPi / (numV + 1) * (i + 1);
		sinV[i] = (float)sin(angle);
		cosV[i] = (float)cos(angle);
	}

	std::vector<Polygon3DLightVertex> vertex;
	vertex.reserve((size_t)numV * numH + 2);
	for (int i = 0; i < numV; i++)
	{
		for (int j = 0; j < numH; j++)
		{
			const VECTOR pos = VGet(cosH[j] * cosV[i] * r + Center.x, sinV[i] * r + Center.y, sinH[j] * cosV[i] * r + Center.z);
			const VECTOR norm = VGet(cosH[j] * cosV[i], sinV[i], sinH[j] * cosV[i]);
			vertex.push_back({ pos, norm, dif, spc });
		}
	}
	const int top = numV * numH, bottom = top + 1;
	vertex.push_back({ VGet(0.0f + Center.x, r + Center.y, 0.0f + Center.z), VGet(0.0f, 1.0f, 0.0f), dif, spc });
	vertex.push_back({ VGet(0.0f + Center.x, -r + Center.y, 0.0f + Center.z), VGet(0.0f, -1.0f, 0.0f), dif, spc });

	// インデックスの順に頂点を並べる( 本家と同じく、16bit に切り詰める )
	std::vector<Polygon3DLightVertex> out;
	auto add = [&](int index) { out.push_back(vertex[(unsigned short)index]); };
	auto tri = [&](int a, int b, int c) { add(a); add(b); add(c); };
	auto line = [&](int a, int b) { add(a); add(b); };

	if (FillFlag)
	{
		for (int j = 0; j < numH; j++) tri(j, top, (j + 1) % numH);
		int k = 0;
		for (int i = 0; i < numV - 1; i++, k += numH)
		{
			for (int j = 0; j < numH; j++)
			{
				const int a = j + k;
				const int b = j < numH - 1 ? a + 1 : k;
				const int c = a + numH;
				tri(a, b, c);
				tri(c, b, j < numH - 1 ? c + 1 : k + numH);
			}
		}
		for (int j = 0; j < numH - 1; j++) tri(j + 1 + k, bottom, j + k);
		tri(k, bottom, numH - 1 + k);
	}
	else
	{
		for (int i = 0; i < numH; i++)
		{
			line(top, i);
			int k = i;
			for (int j = 0; j < numV - 1; j++, k += numH) line(k, k + numH);
			line(k, bottom);
		}
		for (int i = 0, k = 0; i < numV; i++, k += numH)
		{
			for (int j = 0; j < numH; j++) line(j + k, j < numH - 1 ? j + k + 1 : k);
		}
	}
	DrawLightVertices(FillFlag ? Polygon3DType_Triangle : Polygon3DType_Line, out.data(), (int)out.size(), LightView);
}

static int DrawSphere(VECTOR_D CenterPos, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	if (large)
	{
		BeginLarge3D(&backup, CenterPos);
		CenterPos = Sub3DD(CenterPos, CenterPos);
	}
	PushSphere(ToF(CenterPos), r, DivNum, DifColor, SpcColor, FillFlag, lightView);
	if (large) EndLarge3D(&backup);
	return 0;
}

int DrawSphere3D(VECTOR CenterPos, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawSphere(ToD(CenterPos), r, DivNum, DifColor, SpcColor, FillFlag);
}

int DrawSphere3DD(VECTOR_D CenterPos, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawSphere(CenterPos, (float)r, DivNum, DifColor, SpcColor, FillFlag);
}
