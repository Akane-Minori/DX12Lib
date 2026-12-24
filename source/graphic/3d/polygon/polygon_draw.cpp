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
#include "../../image/image.h"
#include "../../image/image_internal.h"
#include "polygon.h"
#include "vertex_buffer_internal.h"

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
	PolygonShader_ReleaseRetired(FrameSlot);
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

// ユーザーシェーダーの描画の準備( polygon_shader.cpp から )。定数と頂点の場所( 256 バイト単位 )を確保し、行列と描画可能領域を返す
bool Polygon3D_AllocDirectDraw(unsigned int Bytes, Polygon3DDirectDraw *Out)
{
	FlushCurrentBatch();
	CaptureBatchMatrix();
	if (g_BatchArea.right <= g_BatchArea.left || g_BatchArea.bottom <= g_BatchArea.top) return false;

	const UINT size = (Bytes + 255) & ~255u;
	if (g_LightUsed + size > g_LightEnd)
	{
		if (!g_OverflowLogged)
		{
			g_OverflowLogged = true;
			LogFileAdd_Internal(1, "Draw dropped: per-frame 3D light buffer is full\n");
		}
		return false;
	}
	Out->Offset = g_LightUsed;
	g_LightUsed += size;
	Out->Left = g_BatchArea.left;
	Out->Top = g_BatchArea.top;
	Out->Right = g_BatchArea.right;
	Out->Bottom = g_BatchArea.bottom;
	memcpy(Out->World, g_BatchMatrix.World, sizeof(Out->World));
	memcpy(Out->View, g_BatchMatrix.View, sizeof(Out->View));
	memcpy(Out->Projection, g_BatchMatrix.Projection, sizeof(Out->Projection));
	return true;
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
	int Lighting, LightNum;
	// 画像を貼るとき：x は、画像の α を無視するなら 1。y は、描画モード
	float TexInfo[2];
	LightShaderParam Light[LIGHT_SHADER_NUM];
};

// 頂点が画面の座標のときの行列( SetTransformTo2D の行列を掛けてから、描画可能領域の座標にする )
static void SetScreenSpaceMatrix()
{
	const float width = (float)(g_BatchArea.right - g_BatchArea.left);
	const float height = (float)(g_BatchArea.bottom - g_BatchArea.top);

	MATRIX toClip = {};
	toClip.m[0][0] = 2.0f / width;
	toClip.m[1][1] = -2.0f / height;
	toClip.m[2][2] = 1.0f;
	toClip.m[3][0] = -1.0f - 2.0f * g_BatchArea.left / width;
	toClip.m[3][1] = 1.0f + 2.0f * g_BatchArea.top / height;
	toClip.m[3][3] = 1.0f;

	MATRIX matrix2D;
	Camera_Get2DMatrix(&matrix2D);
	CreateMultiplyMatrix(&toClip, &matrix2D, &toClip);

	for (int r = 0; r < 4; r++)
	{
		for (int c = 0; c < 4; c++)
		{
			if (r < 3)
			{
				g_BatchMatrix.World[r][c] = r == c ? 1.0f : 0.0f;
				g_BatchMatrix.View[r][c] = r == c ? 1.0f : 0.0f;
			}
			g_BatchMatrix.Projection[r][c] = toClip.m[c][r];
		}
	}
}

// Image が nullptr なら、頂点は Polygon3DLightVertex。指定があれば、Polygon3DTexVertex
static void DrawVertices(int Type, const void *Vertex, int Count, const MATRIX &LightView, const GraphicHandleData *Image, int TransFlag, bool Unlit = false, bool ScreenSpace = false, bool NoCull = false)
{
	const UINT stride = (UINT)(Image != nullptr ? sizeof(Polygon3DTexVertex) : sizeof(Polygon3DLightVertex));
	FlushCurrentBatch();
	CaptureBatchMatrix();
	if (g_BatchArea.right <= g_BatchArea.left || g_BatchArea.bottom <= g_BatchArea.top) return;
	if (ScreenSpace) SetScreenSpaceMatrix();

	// 定数バッファは 256 バイト単位
	const UINT constantSize = (UINT)(sizeof(Light3DConstants) + 255) & ~255u;
	const UINT vertexSize = (UINT)(stride * Count + 255) & ~255u;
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
	constants.Lighting = (Unlit || g_Light.ProcessDisable) ? 0 : 1;
	constants.LightNum = Light_BuildShaderParam(constants.Light, LightView);
	if (Image != nullptr)
	{
		constants.TexInfo[0] = TransFlag ? 0.0f : 1.0f;
		constants.TexInfo[1] = (float)DrawSetting_GetDrawMode();
	}

	const UINT constantOffset = g_LightUsed;
	const UINT vertexOffset = constantOffset + constantSize;
	memcpy(g_pPolygon3DLightMapped + constantOffset, &constants, sizeof(constants));
	memcpy(g_pPolygon3DLightMapped + vertexOffset, Vertex, (size_t)stride * Count);
	g_LightUsed = vertexOffset + vertexSize;

	const int blend = DrawSetting_GetRenderBlend(Image != nullptr && TransFlag != 0);
	const unsigned long long zKey = GetZKey3D();
	const bool useDepth = zKey != 0 && Screen_BindTargetWithDepth();
	ID3D12PipelineState *pso = Polygon3D_GetPSO(Type, blend, g_CurrentTargetFormat, g_CurrentTargetSamples,
		useDepth ? zKey : 0, useDepth ? Screen_GetBoundDepthFormat() : 0, Type == Polygon3DType_Triangle && !NoCull ? Culling_GetDrawMode() : 0, Image != nullptr ? 2 : 1);
	if (pso != nullptr)
	{
		const D3D12_GPU_VIRTUAL_ADDRESS base = Polygon3D_GetLightBuffer()->GetGPUVirtualAddress();
		D3D12_VERTEX_BUFFER_VIEW vbv = {};
		vbv.BufferLocation = base + vertexOffset;
		vbv.SizeInBytes = stride * (UINT)Count;
		vbv.StrideInBytes = stride;

		g_pCmdList->SetGraphicsRootSignature(Image != nullptr ? Polygon3D_GetTexRootSignature() : Polygon3D_GetLightRootSignature());
		g_pCmdList->SetPipelineState(pso);
		Graphic_SetAlphaTestConstants(0, Image != nullptr ? DrawSetting_GetTextureKey(blend) : DrawSetting_GetAlphaTestKey());
		g_pCmdList->SetGraphicsRootConstantBufferView(1, base + constantOffset);
		if (Image != nullptr)
		{
			ID3D12DescriptorHeap *heaps[] = { GraphicImage_GetSrvHeap() };
			g_pCmdList->SetDescriptorHeaps(1, heaps);
			g_pCmdList->SetGraphicsRootDescriptorTable(2, Image->SrvGpuHandle);
		}

		const D3D12_VIEWPORT viewport = { (float)g_BatchArea.left, (float)g_BatchArea.top,
			(float)(g_BatchArea.right - g_BatchArea.left), (float)(g_BatchArea.bottom - g_BatchArea.top), 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &viewport);

		g_pCmdList->IASetPrimitiveTopology(Type == Polygon3DType_Point ? D3D_PRIMITIVE_TOPOLOGY_POINTLIST
			: Type == Polygon3DType_Line ? D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		g_pCmdList->IASetVertexBuffers(0, 1, &vbv);
		g_pCmdList->DrawInstanced((UINT)Count, 1, 0, 0);

		const D3D12_VIEWPORT full = { 0.0f, 0.0f, (float)g_CurrentTargetWidth, (float)g_CurrentTargetHeight, 0.0f, 1.0f };
		g_pCmdList->RSSetViewports(1, &full);
	}
	if (useDepth) Screen_RestoreBoundTarget();
}

static void DrawLightVertices(int Type, const Polygon3DLightVertex *Vertex, int Count, const MATRIX &LightView)
{
	DrawVertices(Type, Vertex, Count, LightView, nullptr, FALSE);
}

// 本家と同じ頂点と順番で、立方体を作る
// out( 36 個分 )に頂点を作り、作った数を返す
static int BuildCube(VECTOR p1, VECTOR p2, COLOR_U8 dif, COLOR_U8 spc, int FillFlag, Polygon3DLightVertex *out)
{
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
		return 36;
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
	return count;
}

// 図形の頂点色( アルファは、今のブレンド設定から )
static COLOR_U8 ShapeDif(unsigned int Color)
{
	return GetColorU8((Color >> 16) & 0xff, (Color >> 8) & 0xff, Color & 0xff,
		DrawSetting_GetBlendMode() == DX_BLENDMODE_NOBLEND ? 255 : DrawSetting_GetBlendParam());
}

static COLOR_U8 ShapeSpc(unsigned int Color)
{
	return GetColorU8((Color >> 16) & 0xff, (Color >> 8) & 0xff, Color & 0xff, 0);
}

static void PushCube(VECTOR p1, VECTOR p2, unsigned int DifColor, unsigned int SpcColor, int FillFlag, const MATRIX &LightView)
{
	Polygon3DLightVertex out[36];
	const int count = BuildCube(p1, p2, ShapeDif(DifColor), ShapeSpc(SpcColor), FillFlag, out);
	const bool triangle = FillFlag == TRUE;
	DrawLightVertices(triangle ? Polygon3DType_Triangle : Polygon3DType_Line, out, count, LightView);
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

// ------------------------------------------------------------------------------------------------
// 立方体の集まり( 頂点は DrawCube3D と同じ。本家と同じ個数ごとに分けて描く )
// ------------------------------------------------------------------------------------------------
int DrawCubeSet3D(CUBEDATA *CubeDataArray, int Num, int FillFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	if (CubeDataArray == nullptr || Num <= 0) return 0;

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);

	const int limit = (g_Light.ProcessDisable == FALSE && FillFlag == TRUE) ? 2730 : 8191;
	const int type = FillFlag == TRUE ? Polygon3DType_Triangle : Polygon3DType_Line;
	std::vector<Polygon3DLightVertex> out;
	Polygon3DLightVertex cube[36];
	for (int i = 0, n = 0; i < Num; i++)
	{
		const CUBEDATA &c = CubeDataArray[i];
		const int count = BuildCube(c.Pos1, c.Pos2, c.DifColor, c.SpcColor, FillFlag, cube);
		out.insert(out.end(), cube, cube + count);
		if (++n >= limit || i == Num - 1)
		{
			DrawLightVertices(type, out.data(), (int)out.size(), lightView);
			out.clear();
			n = 0;
		}
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// カプセル、円柱、筒、円錐( 頂点の作り方と順番は、本家と同じ )
// ------------------------------------------------------------------------------------------------
// 頂点と、本家と同じ順のインデックスを溜めて描く
struct ShapeMesh
{
	std::vector<Polygon3DLightVertex> vertex;
	std::vector<unsigned short> index;
	COLOR_U8 dif, spc;

	void Add(VECTOR Pos, VECTOR Norm) { vertex.push_back({ Pos, Norm, dif, spc }); }
	void Line(int a, int b)
	{
		index.push_back((unsigned short)a);
		index.push_back((unsigned short)b);
	}
	void Tri(int a, int b, int c)
	{
		Line(a, b);
		index.push_back((unsigned short)c);
	}
};

static void DrawShapeMesh(const ShapeMesh &Mesh, int FillFlag, const MATRIX &LightView)
{
	std::vector<Polygon3DLightVertex> out;
	out.reserve(Mesh.index.size());
	for (unsigned short i : Mesh.index) out.push_back(Mesh.vertex[i]);
	DrawLightVertices(FillFlag ? Polygon3DType_Triangle : Polygon3DType_Line, out.data(), (int)out.size(), LightView);
}

// Large3D の差し替えをして、形を作る関数を呼ぶ( Origin は、座標から引く値 )
template <class Func>
static int DrawShape(VECTOR_D Base, unsigned int DifColor, unsigned int SpcColor, int FillFlag, Func Build)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;

	// ライトは、行列を差し替える前のビュー行列で変換する
	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);

	Large3DBackup backup;
	const int large = g_Large3DPositionSupport;
	VECTOR_D origin = Sub3DD(Base, Base);
	if (large)
	{
		BeginLarge3D(&backup, Base);
		origin = Base;
	}
	ShapeMesh mesh;
	mesh.dif = ShapeDif(DifColor);
	mesh.spc = ShapeSpc(SpcColor);
	Build(mesh, origin);
	if (!mesh.index.empty()) DrawShapeMesh(mesh, FillFlag, lightView);
	if (large) EndLarge3D(&backup);
	return 0;
}

// 帯 1 周分の三角形( a の輪と、その次の輪 b )
static void ShapeBand(ShapeMesh &m, int a, int b, int n)
{
	for (int j = 0; j < n; j++)
	{
		const int j1 = (j + 1) % n;
		m.Tri(a + j, a + j1, b + j);
		m.Tri(b + j, a + j1, b + j1);
	}
}

// 1 周の線
static void ShapeRing(ShapeMesh &m, int a, int n)
{
	for (int j = 0; j < n; j++) m.Line(a + j, a + (j + 1) % n);
}

int DrawCapsule3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawShape(Pos1, DifColor, SpcColor, FillFlag, [&](ShapeMesh &m, VECTOR_D origin)
	{
		const int numH = DivNum + 4, numV = DivNum + 2;
		if (numH < 3 || numV < 1) return;
		const float rf = (float)r;
		const VECTOR base = ToF(Sub3DD(Pos1, origin));
		const VECTOR_D sub = Sub3DD(Sub3DD(Pos2, origin), Sub3DD(Pos1, origin));
		VECTOR xf = VGet(1.0f, 0.0f, 0.0f), yf = VGet(0.0f, 1.0f, 0.0f), zf = VGet(0.0f, 0.0f, 1.0f);
		double length = VectorInnerProductD(&sub, &sub);
		if (!(length < 0.00000000001))
		{
			length = sqrt(length);
			VECTOR_D x = sub, y = sub, z = sub;
			y.x = sub.x / length;
			y.y = sub.y / length;
			y.z = sub.z / length;
			x.x = 1.0; x.y = 0.0; x.z = 0.0;
			VectorOuterProductD(&z, &x, &y);
			if (VectorInnerProductD(&z, &z) < 0.0000000001f)
			{
				x.x = 0.0; x.z = 1.0;
				VectorOuterProductD(&z, &x, &y);
			}
			VectorOuterProductD(&x, &y, &z);
			VectorNormalizeD(&x, &x);
			VectorNormalizeD(&z, &z);
			xf = ToF(x);
			yf = ToF(y);
			zf = ToF(z);
		}
		const float lengthF = (float)length;

		std::vector<float> sinH(numH), cosH(numH);
		for (int j = 0; j < numH; j++)
		{
			const float angle = 2 * (float)Polygon3DPi / numH * j;
			sinH[j] = (float)sin(angle);
			cosH[j] = (float)cos(angle);
		}

		// 上の半球( 上から )、下の半球( 赤道から )の順
		const int half = numV * numH;
		std::vector<VECTOR> pos(half * 2 + 2), norm(half * 2 + 2);
		for (int i = 0; i < numV; i++)
		{
			const float angle = (float)Polygon3DPi / 2.0f - (float)(Polygon3DPi / 2.0f) / numV * (i + 1);
			const float s = (float)sin(angle), c = (float)cos(angle);
			for (int j = 0; j < numH; j++)
			{
				const int up = i * numH + j;
				const int down = half + (numV - 1 - i) * numH + j;
				pos[up] = VGet(cosH[j] * c * rf, s * rf + lengthF, sinH[j] * c * rf);
				norm[up] = VGet(cosH[j] * c, s, sinH[j] * c);
				pos[down] = VGet(pos[up].x, -(pos[up].y - lengthF), pos[up].z);
				norm[down] = VGet(norm[up].x, -norm[up].y, norm[up].z);
			}
		}
		const int top = half * 2, bottom = top + 1;
		pos[top] = VGet(0.0f, rf + lengthF, 0.0f);
		norm[top] = VGet(0.0f, 1.0f, 0.0f);
		pos[bottom] = VGet(0.0f, -rf, 0.0f);
		norm[bottom] = VGet(0.0f, -1.0f, 0.0f);

		auto rotate = [&](VECTOR v)
		{
			return VGet(v.x * xf.x + v.y * yf.x + v.z * zf.x,
				v.x * xf.y + v.y * yf.y + v.z * zf.y,
				v.x * xf.z + v.y * yf.z + v.z * zf.z);
		};
		for (int i = 0; i < half * 2 + 2; i++)
		{
			const VECTOR p = rotate(pos[i]);
			m.Add(VGet(p.x + base.x, p.y + base.y, p.z + base.z), rotate(norm[i]));
		}

		if (FillFlag)
		{
			for (int j = 0; j < numH; j++) m.Tri(j, top, (j + 1) % numH);
			// 上の半球、胴、下の半球
			for (int i = 0; i < numV * 2 - 1; i++) ShapeBand(m, i * numH, (i + 1) * numH, numH);
			const int k = (numV * 2 - 1) * numH;
			for (int j = 0; j < numH - 1; j++) m.Tri(j + 1 + k, bottom, j + k);
			m.Tri(k, bottom, numH - 1 + k);
		}
		else
		{
			for (int i = 0; i < numH; i++)
			{
				m.Line(top, i);
				int k = i;
				for (int j = 0; j < numV * 2 - 1; j++, k += numH) m.Line(k, k + numH);
				m.Line(k, bottom);
			}
			for (int i = 0; i < numV * 2; i++) ShapeRing(m, i * numH, numH);
		}
	});
}

int DrawCapsule3D(VECTOR Pos1, VECTOR Pos2, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawCapsule3DD(ToD(Pos1), ToD(Pos2), r, DivNum, DifColor, SpcColor, FillFlag);
}

// ---- 円柱、筒、円錐の共通部分( 本家の VSizeD、VNormD と同じしきい値 ) ----
static double ShapeSize(VECTOR_D v)
{
	const double square = v.x * v.x + v.y * v.y + v.z * v.z;
	return square < 0.0000001 ? 0.0 : sqrt(square);
}

static VECTOR_D ShapeNormalize(VECTOR_D v)
{
	const double square = v.x * v.x + v.y * v.y + v.z * v.z;
	if (square < 0.000000001)
	{
		v.x = v.y = v.z = -1.0;
		return v;
	}
	const double size = sqrt(square);
	v.x /= size;
	v.y /= size;
	v.z /= size;
	return v;
}

// From から To へ向かう軸を z にした行列( 原点は From )
static MATRIX ShapeAxis(VECTOR_D From, VECTOR_D To, double *Length)
{
	const VECTOR_D sub = Sub3DD(To, From);
	*Length = ShapeSize(sub);
	VECTOR_D z = sub, x = sub, y = sub;
	const double scale = 1.0 / *Length;
	z.x = sub.x * scale;
	z.y = sub.y * scale;
	z.z = sub.z * scale;
	x.x = 1.0; x.y = 0.0; x.z = 0.0;
	VectorOuterProductD(&y, &x, &z);
	if (VectorInnerProductD(&y, &y) < 0.000000001)
	{
		x.x = 0.0; x.z = 1.0;
		VectorOuterProductD(&y, &x, &z);
	}
	VectorOuterProductD(&x, &y, &z);
	return MGetAxis1(ToF(ShapeNormalize(x)), ToF(ShapeNormalize(y)), ToF(z), ToF(From));
}

// 側面の法線( x が半径方向、y が軸方向 )
static VECTOR ShapeSideNormal(double r, double Length)
{
	// ( 0, 0, 1 ) と ( r, -Length, 0 ) の外積
	const VECTOR_D a = { 0.0, 0.0, 1.0 }, b = { r, 0.0 - Length, 0.0 };
	VECTOR_D n = a;
	VectorOuterProductD(&n, &a, &b);
	return ToF(ShapeNormalize(n));
}

static void ShapeCircle(int n, std::vector<float> &s, std::vector<float> &c)
{
	s.resize(n);
	c.resize(n);
	for (int i = 0; i < n; i++)
	{
		const float angle = 2 * (float)Polygon3DPi / n * i;
		s[i] = (float)sin(angle);
		c[i] = (float)cos(angle);
	}
}

// ふた( a から n 個の輪 )。Reverse は、逆向き
static void ShapeCap(ShapeMesh &m, int a, int n, bool Reverse)
{
	auto tri = [&](int p, int q, int r)
	{
		if (Reverse) m.Tri(r, q, p);
		else m.Tri(p, q, r);
	};
	int i = a, j = a + n - 1;
	tri(i, i + 1, j);
	const int num = n - 2;
	for (int k = 1; k < num;)
	{
		// 逆向きのときも、本家と同じ並びになるように、引数を入れ替える
		if (Reverse) m.Tri(i + 2, i + 1, j);
		else m.Tri(j, i + 1, i + 2);
		k++;
		i++;
		if (k >= num) break;
		if (Reverse) m.Tri(j - 1, i + 1, j);
		else m.Tri(j, i + 1, j - 1);
		j--;
		k++;
	}
}

int DrawCylinder3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawShape(Pos1, DifColor, SpcColor, FillFlag, [&](ShapeMesh &m, VECTOR_D origin)
	{
		const int n = DivNum + 4;
		if (n < 3) return;
		const float rf = (float)r;
		double length;
		const MATRIX axis = ShapeAxis(Sub3DD(Pos2, origin), Sub3DD(Pos1, origin), &length);
		const float lengthF = (float)length;
		const VECTOR norm = ShapeSideNormal(r, length);
		const VECTOR bottomVec = VTransformSR(VGet(0.0f, 0.0f, -1.0f), axis);
		const VECTOR topVec = VScale(bottomVec, -1.0f);
		std::vector<float> s, c;
		ShapeCircle(n, s, c);

		// 上のふた、上の側面、下の側面、下のふた
		for (int ring = 0; ring < 4; ring++)
		{
			for (int i = 0; i < n; i++)
			{
				const VECTOR pos = VTransform(VGet(c[i] * rf, s[i] * rf, ring < 2 ? lengthF : 0.0f), axis);
				const VECTOR side = VTransformSR(VGet(c[i] * norm.x, s[i] * norm.x, norm.y), axis);
				m.Add(pos, ring == 0 ? topVec : ring == 3 ? bottomVec : side);
			}
		}

		if (FillFlag)
		{
			for (int i = 0; i < n; i++)
			{
				const int i1 = (i + 1) % n;
				m.Tri(n * 2 + i, n + i, n * 2 + i1);
				m.Tri(n + i1, n * 2 + i1, n + i);
			}
			ShapeCap(m, n * 3, n, false);
			ShapeCap(m, 0, n, true);
		}
		else
		{
			for (int i = 0; i < n; i++) m.Line(n + i, n * 2 + i);
			ShapeRing(m, n * 3, n);
			ShapeRing(m, 0, n);
		}
	});
}

int DrawCylinder3D(VECTOR Pos1, VECTOR Pos2, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawCylinder3DD(ToD(Pos1), ToD(Pos2), r, DivNum, DifColor, SpcColor, FillFlag);
}

int DrawTube3DD(VECTOR_D Pos1, VECTOR_D Pos2, double r1, double r2, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	// r1 が内側、r2 が外側
	if (r1 > r2)
	{
		const double temp = r1;
		r1 = r2;
		r2 = temp;
	}
	return DrawShape(Pos1, DifColor, SpcColor, FillFlag, [&](ShapeMesh &m, VECTOR_D origin)
	{
		const int n = DivNum + 4;
		if (n < 3) return;
		const float r1f = (float)r1, r2f = (float)r2;
		double length;
		const MATRIX axis = ShapeAxis(Sub3DD(Pos2, origin), Sub3DD(Pos1, origin), &length);
		const float lengthF = (float)length;
		const VECTOR norm = ShapeSideNormal(r1, length);
		const VECTOR rnorm = VScale(norm, -1.0f);
		const VECTOR bottomVec = VTransformSR(VGet(0.0f, 0.0f, -1.0f), axis);
		const VECTOR topVec = VScale(bottomVec, -1.0f);
		std::vector<float> s, c;
		ShapeCircle(n, s, c);

		// 輪 0～3 が外側、4～7 が内側( 上のふた、上の側面、下の側面、下のふた )
		for (int ring = 0; ring < 8; ring++)
		{
			const int kind = ring % 4;
			const float radius = ring < 4 ? r2f : r1f;
			const VECTOR sn = ring < 4 ? norm : rnorm;
			for (int i = 0; i < n; i++)
			{
				const VECTOR pos = VTransform(VGet(c[i] * radius, s[i] * radius, kind < 2 ? lengthF : 0.0f), axis);
				const VECTOR side = VTransformSR(VGet(c[i] * sn.x, s[i] * sn.x, sn.y), axis);
				m.Add(pos, kind == 0 ? topVec : kind == 3 ? bottomVec : side);
			}
		}

		if (FillFlag)
		{
			// 外側
			for (int i = 0; i < n; i++)
			{
				const int i1 = (i + 1) % n;
				m.Tri(n * 2 + i, n + i, n * 2 + i1);
				m.Tri(n + i1, n * 2 + i1, n + i);
			}
			// 内側( 最後の 1 枚は、本家の並びが違う )
			for (int i = 0; i < n - 1; i++)
			{
				const int j = n * 5 + i, k = n * 6 + i;
				m.Tri(j + 1, k + 1, j);
				m.Tri(k, j, k + 1);
			}
			m.Tri(n * 5, n * 6, n * 6 - 1);
			m.Tri(n * 7 - 1, n * 6 - 1, n * 6);
			// 上のふた
			for (int i = 0; i < n; i++)
			{
				const int i1 = (i + 1) % n;
				m.Tri(i, i1, n * 4 + i);
				m.Tri(n * 4 + i1, n * 4 + i, i1);
			}
			// 下のふた( 最後の 1 枚は、本家の並びが違う )
			for (int i = 0; i < n - 1; i++)
			{
				const int j = n * 3 + i, k = n * 7 + i;
				m.Tri(j + 1, j, k + 1);
				m.Tri(k, k + 1, j);
			}
			m.Tri(n * 3, n * 4 - 1, n * 7);
			m.Tri(n * 8 - 1, n * 7, n * 4 - 1);
		}
		else
		{
			for (int i = 0; i < n; i++) m.Line(n + i, n * 2 + i);
			for (int i = 0; i < n; i++) m.Line(n * 5 + i, n * 6 + i);
			for (int i = 0; i < n; i++) m.Line(i, n * 4 + i);
			for (int i = 0; i < n; i++) m.Line(n * 3 + i, n * 7 + i);
			ShapeRing(m, 0, n);
			ShapeRing(m, n * 3, n);
			ShapeRing(m, n * 4, n);
			ShapeRing(m, n * 7, n);
		}
	});
}

int DrawTube3D(VECTOR Pos1, VECTOR Pos2, float r1, float r2, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawTube3DD(ToD(Pos1), ToD(Pos2), r1, r2, DivNum, DifColor, SpcColor, FillFlag);
}

int DrawCone3DD(VECTOR_D TopPos, VECTOR_D BottomPos, double r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawShape(TopPos, DifColor, SpcColor, FillFlag, [&](ShapeMesh &m, VECTOR_D origin)
	{
		const int n = DivNum + 4;
		if (n < 3) return;
		const float rf = (float)r;
		const VECTOR top = ToF(Sub3DD(TopPos, origin));
		double length;
		const MATRIX axis = ShapeAxis(Sub3DD(BottomPos, origin), Sub3DD(TopPos, origin), &length);
		const VECTOR norm = ShapeSideNormal(r, length);
		const VECTOR bottomVec = VTransformSR(VGet(0.0f, 0.0f, -1.0f), axis);
		std::vector<float> s, c;
		ShapeCircle(n, s, c);

		// 側面の下、頂点、底のふた
		for (int ring = 0; ring < 3; ring++)
		{
			for (int i = 0; i < n; i++)
			{
				const VECTOR pos = ring == 1 ? top : VTransform(VGet(c[i] * rf, s[i] * rf, 0.0f), axis);
				const VECTOR side = VTransformSR(VGet(c[i] * norm.x, s[i] * norm.x, norm.y), axis);
				m.Add(pos, ring == 2 ? bottomVec : side);
			}
		}

		if (FillFlag)
		{
			for (int i = 0; i < n; i++) m.Tri(i, n + i, (i + 1) % n);
			ShapeCap(m, n * 2, n, false);
		}
		else
		{
			for (int i = 0; i < n; i++) m.Line(i, n + i);
			ShapeRing(m, n * 2, n);
		}
	});
}

int DrawCone3D(VECTOR TopPos, VECTOR BottomPos, float r, int DivNum, unsigned int DifColor, unsigned int SpcColor, int FillFlag)
{
	return DrawCone3DD(ToD(TopPos), ToD(BottomPos), r, DivNum, DifColor, SpcColor, FillFlag);
}

// ------------------------------------------------------------------------------------------------
// DrawPolygon3D、DrawPrimitive3D 系
// ------------------------------------------------------------------------------------------------
// 明るさと α を掛けた色( 本家の DrawPrimitive3D と同じく、ディフューズとスペキュラの両方に掛ける )
static COLOR_U8 ScaleColor(COLOR_U8 c, int r, int g, int b, int a)
{
	return GetColorU8(c.r * r / 255, c.g * g / 255, c.b * b / 255, c.a * a / 255);
}

// インデックス( nullptr なら頂点の順 )を、点、線、三角形のリストの順に直す
static bool BuildOrder(int PrimitiveType, int Num, int *Type, std::vector<int> &Order)
{
	switch (PrimitiveType)
	{
	case DX_PRIMTYPE_POINTLIST:
		*Type = Polygon3DType_Point;
		for (int i = 0; i < Num; i++) Order.push_back(i);
		return true;
	case DX_PRIMTYPE_LINELIST:
		*Type = Polygon3DType_Line;
		for (int i = 0; i + 1 < Num; i += 2) { Order.push_back(i); Order.push_back(i + 1); }
		return true;
	case DX_PRIMTYPE_LINESTRIP:
		*Type = Polygon3DType_Line;
		for (int i = 0; i + 1 < Num; i++) { Order.push_back(i); Order.push_back(i + 1); }
		return true;
	case DX_PRIMTYPE_TRIANGLELIST:
		*Type = Polygon3DType_Triangle;
		for (int i = 0; i + 2 < Num; i += 3) { Order.push_back(i); Order.push_back(i + 1); Order.push_back(i + 2); }
		return true;
	case DX_PRIMTYPE_TRIANGLESTRIP:
		*Type = Polygon3DType_Triangle;
		for (int i = 0; i + 2 < Num; i++)
		{
			// 奇数番目は、向きをそろえる
			Order.push_back(i + (i & 1));
			Order.push_back(i + 1 - (i & 1));
			Order.push_back(i + 2);
		}
		return true;
	case DX_PRIMTYPE_TRIANGLEFAN:
		*Type = Polygon3DType_Triangle;
		for (int i = 1; i + 1 < Num; i++) { Order.push_back(0); Order.push_back(i); Order.push_back(i + 1); }
		return true;
	default:
		return false;
	}
}

template <class Index>
static int DrawPrimitive(const VERTEX3D *Vertex, int VertexNum, const Index *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag,
	bool ApplyBright = true, int BaseVertex = 0)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	if (Vertex == nullptr || VertexNum < 0 || IndexNum < 0) return -1;

	const GraphicHandleData *image = nullptr;
	if ((unsigned int)GrHandle != (unsigned int)DX_NONE_GRAPH)
	{
		image = GraphicImage_Find(GrHandle);
		if (image == nullptr) return -1;
	}

	int type = Polygon3DType_Triangle;
	std::vector<int> order;
	if (!BuildOrder(PrimitiveType, Indices != nullptr ? IndexNum : VertexNum, &type, order)) return -1;
	if (order.empty()) return 0;

	int red = 255, green = 255, blue = 255;
	if (ApplyBright) DrawSetting_GetBright(&red, &green, &blue);
	const int alpha = !ApplyBright || DrawSetting_GetBlendMode() == DX_BLENDMODE_NOBLEND ? 255 : DrawSetting_GetBlendParam();

	std::vector<Polygon3DTexVertex> tex;
	std::vector<Polygon3DLightVertex> plain;
	for (int i : order)
	{
		long long n = i;
		if (Indices != nullptr) n = (long long)Indices[i] + BaseVertex;
		if (n < 0 || n >= VertexNum) return -1;
		const VERTEX3D &s = Vertex[n];
		const Polygon3DLightVertex v = { s.pos, s.norm, ScaleColor(s.dif, red, green, blue, alpha), ScaleColor(s.spc, red, green, blue, alpha) };
		if (image == nullptr)
		{
			plain.push_back(v);
			continue;
		}
		float u = s.u, tv = s.v;
		// テクスチャ座標変換( 本家の頂点シェーダーと同じ式 )
		if (g_TextureAddressTransformUse)
		{
			const MATRIX &m = g_TextureAddressTransformMatrix;
			u = s.u * m.m[0][0] + s.v * m.m[1][0] + m.m[2][0] + m.m[3][0];
			tv = s.u * m.m[0][1] + s.v * m.m[1][1] + m.m[2][1] + m.m[3][1];
		}
		tex.push_back({ v, u, tv });
	}

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);
	if (image == nullptr)
	{
		DrawLightVertices(type, plain.data(), (int)plain.size(), lightView);
		return 0;
	}
	GraphicImage_TransitionScreenToShaderResource(GrHandle);
	DrawVertices(type, tex.data(), (int)tex.size(), lightView, image, TransFlag);
	return 0;
}

int DrawPrimitive3D(const VERTEX3D *Vertex, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	return DrawPrimitive(Vertex, VertexNum, (const unsigned short *)nullptr, 0, PrimitiveType, GrHandle, TransFlag);
}

int DrawPrimitiveIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned short *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (Indices == nullptr) return -1;
	return DrawPrimitive(Vertex, VertexNum, Indices, IndexNum, PrimitiveType, GrHandle, TransFlag);
}

int DrawPrimitive32bitIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned int *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (Indices == nullptr) return -1;
	return DrawPrimitive(Vertex, VertexNum, Indices, IndexNum, PrimitiveType, GrHandle, TransFlag);
}

int DrawPolygon3D(const VERTEX3D *Vertex, int PolygonNum, int GrHandle, int TransFlag)
{
	return DrawPrimitive3D(Vertex, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPolygonIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned short *Indices, int PolygonNum, int GrHandle, int TransFlag)
{
	return DrawPrimitiveIndexed3D(Vertex, VertexNum, Indices, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPolygon32bitIndexed3D(const VERTEX3D *Vertex, int VertexNum, const unsigned int *Indices, int PolygonNum, int GrHandle, int TransFlag)
{
	return DrawPrimitive32bitIndexed3D(Vertex, VertexNum, Indices, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// 頂点バッファの描画
// ------------------------------------------------------------------------------------------------
int DrawPrimitive3D_UseVertexBuffer2(int VertexBufHandle, int PrimitiveType, int StartVertex, int UseVertexNum, int GrHandle, int TransFlag)
{
	const VertexBufferData *vb = VertexBuffer_Find(VertexBufHandle);
	// 本家は範囲を確認しない( GPU が読む )。こちらは CPU で読むので、外れていたら -1
	if (vb == nullptr || StartVertex < 0 || UseVertexNum < 0 || UseVertexNum > vb->Num - StartVertex) return -1;
	return DrawPrimitive((const VERTEX3D *)vb->Buffer + StartVertex, UseVertexNum, (const unsigned short *)nullptr, 0,
		PrimitiveType, GrHandle, TransFlag, false);
}

int DrawPrimitive3D_UseVertexBuffer(int VertexBufHandle, int PrimitiveType, int GrHandle, int TransFlag)
{
	const VertexBufferData *vb = VertexBuffer_Find(VertexBufHandle);
	if (vb == nullptr) return -1;
	return DrawPrimitive3D_UseVertexBuffer2(VertexBufHandle, PrimitiveType, 0, vb->Num, GrHandle, TransFlag);
}

int DrawPolygon3D_UseVertexBuffer(int VertexBufHandle, int GrHandle, int TransFlag)
{
	return DrawPrimitive3D_UseVertexBuffer(VertexBufHandle, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPrimitiveIndexed3D_UseVertexBuffer2(int VertexBufHandle, int IndexBufHandle, int PrimitiveType, int BaseVertex, int StartVertex, int UseVertexNum, int StartIndex, int UseIndexNum, int GrHandle, int TransFlag)
{
	(void)StartVertex;
	(void)UseVertexNum;
	const VertexBufferData *vb = VertexBuffer_Find(VertexBufHandle);
	const VertexBufferData *ib = IndexBuffer_Find(IndexBufHandle);
	if (vb == nullptr || ib == nullptr || StartIndex < 0 || UseIndexNum < 0 || UseIndexNum > ib->Num - StartIndex) return -1;
	const VERTEX3D *vertex = (const VERTEX3D *)vb->Buffer;
	if (ib->Type == DX_INDEX_TYPE_16BIT)
	{
		return DrawPrimitive(vertex, vb->Num, (const unsigned short *)ib->Buffer + StartIndex, UseIndexNum,
			PrimitiveType, GrHandle, TransFlag, false, BaseVertex);
	}
	return DrawPrimitive(vertex, vb->Num, (const unsigned int *)ib->Buffer + StartIndex, UseIndexNum,
		PrimitiveType, GrHandle, TransFlag, false, BaseVertex);
}

int DrawPrimitiveIndexed3D_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle, int PrimitiveType, int GrHandle, int TransFlag)
{
	const VertexBufferData *ib = IndexBuffer_Find(IndexBufHandle);
	if (ib == nullptr) return -1;
	return DrawPrimitiveIndexed3D_UseVertexBuffer2(VertexBufHandle, IndexBufHandle, PrimitiveType, 0, 0, 0, 0, ib->Num, GrHandle, TransFlag);
}

int DrawPolygonIndexed3D_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle, int GrHandle, int TransFlag)
{
	return DrawPrimitiveIndexed3D_UseVertexBuffer(VertexBufHandle, IndexBufHandle, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// ビルボード( ライティングはしない )
// ------------------------------------------------------------------------------------------------
// 画像の中の描く範囲( 大きさと、テクスチャ座標 )
struct BillboardSource
{
	float Width, Height;
	float u0, v0, u1, v1;
};

static BillboardSource MakeBillboardSource(const GraphicHandleData &h, float X, float Y, float Width, float Height)
{
	const float texWidth = (float)(h.TexWidth != 0 ? h.TexWidth : h.Width);
	const float texHeight = (float)(h.TexHeight != 0 ? h.TexHeight : h.Height);
	const float x = GraphicHandle_GetSrcXF(h) + X;
	const float y = GraphicHandle_GetSrcYF(h) + Y;
	return { Width, Height, x / texWidth, y / texHeight, (x + Width) / texWidth, (y + Height) / texHeight };
}

// ビルボード上の座標を、ワールド座標にする( 本家と同じ式と順番 )
static VECTOR BillboardToWorld(const MATRIX &m, VECTOR Pos, float x, float y)
{
	VECTOR r;
	r.x = x * m.m[0][0] + y * m.m[1][0] + Pos.x;
	r.y = x * m.m[0][1] + y * m.m[1][1] + Pos.y;
	r.z = x * m.m[0][2] + y * m.m[1][2] + Pos.z;
	return r;
}

// 4 頂点( 左上、右上、左下、右下の順 )を、三角形 2 枚で描く
static void DrawBillboardQuad(const VECTOR *Pos, const float *u, const float *v, int GrHandle, const GraphicHandleData *Image, int TransFlag)
{
	static const int order[6] = { 0, 1, 2, 3, 2, 1 };
	const COLOR_U8 dif = MakeColor3D(0xffffff);
	Polygon3DTexVertex out[6] = {};
	for (int i = 0; i < 6; i++)
	{
		const int c = order[i];
		out[i].base.pos = Pos[c];
		out[i].base.dif = dif;
		out[i].u = u[c];
		out[i].v = v[c];
		// テクスチャ座標変換( DrawPrimitive3D と同じ式 )
		if (g_TextureAddressTransformUse)
		{
			const MATRIX &m = g_TextureAddressTransformMatrix;
			out[i].u = u[c] * m.m[0][0] + v[c] * m.m[1][0] + m.m[2][0] + m.m[3][0];
			out[i].v = u[c] * m.m[0][1] + v[c] * m.m[1][1] + m.m[2][1] + m.m[3][1];
		}
	}

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);
	GraphicImage_TransitionScreenToShaderResource(GrHandle);
	DrawVertices(Polygon3DType_Triangle, out, 6, lightView, Image, TransFlag, true, false, true);
}

static void DrawBillboard(VECTOR Pos, float cx, float cy, float Size, float Angle, const BillboardSource &Src,
	int GrHandle, const GraphicHandleData *Image, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	const float SizeY = Size * Src.Height / Src.Width;
	const float ScaleX = Size / Src.Width;
	const float ScaleY = SizeY / Src.Height;
	cx *= Src.Width;
	cy *= Src.Height;

	const float left = (-cx + 0.0f) * ScaleX;
	const float right = (-cx + Src.Width) * ScaleX;
	const float top = (-cy + Src.Height - 0.0f) * ScaleY;
	const float bottom = (-cy + Src.Height - Src.Height) * ScaleY;

	const MATRIX m = GetCameraBillboardMatrix();
	VECTOR world[4];
	if (Angle != 0.0)
	{
		// 本家の該当行と同じ書き方( x64 の本家は (float)sin(Angle) )
		const float Sin = (float)sin(Angle);
		const float Cos = (float)cos(Angle);
		const float x[4] = { left, right, left, right };
		const float y[4] = { top, top, bottom, bottom };
		for (int i = 0; i < 4; i++)
		{
			world[i] = BillboardToWorld(m, Pos, x[i] * Cos - y[i] * Sin, x[i] * Sin + y[i] * Cos);
		}
	}
	else
	{
		// 回転しないときは、本家と同じく、横と縦を分けて足す( 丸めが変わらないように )
		for (int i = 0; i < 4; i++)
		{
			const float x = (i & 1) ? right : left;
			const float y = (i & 2) ? bottom : top;
			const float baseX = x * m.m[0][0] + Pos.x;
			const float baseY = x * m.m[0][1] + Pos.y;
			const float baseZ = x * m.m[0][2] + Pos.z;
			world[i] = VGet(baseX + y * m.m[1][0], baseY + y * m.m[1][1], baseZ + y * m.m[1][2]);
		}
	}

	const float uLeft = ReverseXFlag ? Src.u1 : Src.u0;
	const float uRight = ReverseXFlag ? Src.u0 : Src.u1;
	const float vTop = ReverseYFlag ? Src.v1 : Src.v0;
	const float vBottom = ReverseYFlag ? Src.v0 : Src.v1;
	const float u[4] = { uLeft, uRight, uLeft, uRight };
	const float v[4] = { vTop, vTop, vBottom, vBottom };
	DrawBillboardQuad(world, u, v, GrHandle, Image, TransFlag);
}

int DrawBillboard3D(VECTOR Pos, float cx, float cy, float Size, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	const BillboardSource src = MakeBillboardSource(*image, 0.0f, 0.0f, GraphicHandle_GetWidthF(*image), GraphicHandle_GetHeightF(*image));
	DrawBillboard(Pos, cx, cy, Size, Angle, src, GrHandle, image, TransFlag, ReverseXFlag, ReverseYFlag);
	return 0;
}

int DrawRectBillboard3D(VECTOR Pos, int SrcX, int SrcY, int SrcWidth, int SrcHeight, float cx, float cy, float Size, float Angle,
	int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	if (SrcWidth <= 0 || SrcHeight <= 0) return -1;

	// 本家は、この後の失敗( 無効なハンドル、範囲外 )を返さず、0 を返す
	if (CheckDraw3D() != 1) return 0;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return 0;

	// 範囲の調べ方と丸め方は、DerivationGraph と同じ
	const float imageWidth = GraphicHandle_GetWidthF(*image);
	const float imageHeight = GraphicHandle_GetHeightF(*image);
	if (SrcX < 0 || SrcY < 0 || (float)SrcX >= imageWidth || (float)SrcY >= imageHeight) return 0;
	float width = (float)SrcWidth, height = (float)SrcHeight;
	if ((float)SrcX + width > imageWidth) width = imageWidth - (float)SrcX;
	if ((float)SrcY + height > imageHeight) height = imageHeight - (float)SrcY;

	const BillboardSource src = MakeBillboardSource(*image, (float)SrcX, (float)SrcY, width, height);
	DrawBillboard(Pos, cx, cy, Size, Angle, src, GrHandle, image, TransFlag, ReverseXFlag, ReverseYFlag);
	return 0;
}

int DrawModiBillboard3D(VECTOR Pos, float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	const BillboardSource src = MakeBillboardSource(*image, 0.0f, 0.0f, GraphicHandle_GetWidthF(*image), GraphicHandle_GetHeightF(*image));
	const MATRIX m = GetCameraBillboardMatrix();
	// 引数は左上、右上、右下、左下の順。頂点は左上、右上、左下、右下の順
	const VECTOR world[4] = {
		BillboardToWorld(m, Pos, x1, y1), BillboardToWorld(m, Pos, x2, y2),
		BillboardToWorld(m, Pos, x4, y4), BillboardToWorld(m, Pos, x3, y3) };
	const float u[4] = { src.u0, src.u1, src.u0, src.u1 };
	const float v[4] = { src.v0, src.v0, src.v1, src.v1 };
	DrawBillboardQuad(world, u, v, GrHandle, image, TransFlag);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// DrawGraph3D 系( 本家と同じく、CPU で画面の座標にしてから描く。Zバッファは 3D の設定 )
// ------------------------------------------------------------------------------------------------
// Local は、左上、右上、左下、右下の順の、ビルボード上の座標
static void DrawGraph3DQuad(VECTOR Pos, const float *x, const float *y, int GrHandle, const GraphicHandleData *Image, int TransFlag)
{
	// ワールドから画面までの行列( 本家と同じく、double で作ってから float にする )
	MATRIX_D world, view, projection, viewport, blendD;
	GetTransformToWorldMatrixD(&world);
	GetTransformToViewMatrixD(&view);
	GetTransformToProjectionMatrixD(&projection);
	GetTransformToViewportMatrixD(&viewport);
	CreateMultiplyMatrixD(&view, &view, &projection);
	CreateMultiplyMatrixD(&view, &view, &viewport);
	CreateMultiplyMatrixD(&blendD, &world, &view);
	MATRIX blend;
	ConvertMatrixDtoF(&blend, &blendD);

	const MATRIX billboard = GetCameraBillboardMatrix();
	VECTOR screen[4];
	for (int i = 0; i < 4; i++)
	{
		const VECTOR in = BillboardToWorld(billboard, Pos, x[i], y[i]);
		float w = 1.0f;
		VectorTransform4(&screen[i], &w, &in, &w, &blend);
		const float rhw = 1.0f / w;
		screen[i].x *= rhw;
		screen[i].y *= rhw;
		screen[i].z *= rhw;
	}

	static const int order[6] = { 0, 1, 2, 3, 2, 1 };
	const BillboardSource src = MakeBillboardSource(*Image, 0.0f, 0.0f, GraphicHandle_GetWidthF(*Image), GraphicHandle_GetHeightF(*Image));
	const COLOR_U8 dif = MakeColor3D(0xffffff);
	Polygon3DTexVertex out[6] = {};
	for (int i = 0; i < 6; i++)
	{
		const int c = order[i];
		out[i].base.pos = screen[c];
		out[i].base.dif = dif;
		out[i].u = (c & 1) ? src.u1 : src.u0;
		out[i].v = (c & 2) ? src.v1 : src.v0;
	}

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);
	GraphicImage_TransitionScreenToShaderResource(GrHandle);
	DrawVertices(Polygon3DType_Triangle, out, 6, lightView, Image, TransFlag, true, true, true);
}

// 中心が Pos の四角を、回転して描く( HalfX、HalfY が負なら反転 )
static void DrawGraph3DCenter(VECTOR Pos, float HalfX, float HalfY, const double *Angle, int GrHandle, const GraphicHandleData *Image, int TransFlag)
{
	float x[4] = { -HalfX, HalfX, -HalfX, HalfX };
	float y[4] = { HalfY, HalfY, -HalfY, -HalfY };
	if (Angle != nullptr)
	{
		const float Sin = (float)sin((float)*Angle);
		const float Cos = (float)cos((float)*Angle);
		for (int i = 0; i < 4; i++)
		{
			const float bx = x[i], by = y[i];
			x[i] = bx * Cos - by * Sin;
			y[i] = bx * Sin + by * Cos;
		}
	}
	DrawGraph3DQuad(Pos, x, y, GrHandle, Image, TransFlag);
}

int DrawGraph3D(float x, float y, float z, int GrHandle, int TransFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	DrawGraph3DCenter(VGet(x, y, z), GraphicHandle_GetWidthF(*image) * 0.5f, GraphicHandle_GetHeightF(*image) * 0.5f,
		nullptr, GrHandle, image, TransFlag);
	return 0;
}

int DrawExtendGraph3D(float x, float y, float z, double ExRateX, double ExRateY, int GrHandle, int TransFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	DrawGraph3DCenter(VGet(x, y, z), GraphicHandle_GetWidthF(*image) * (float)ExRateX * 0.5f,
		GraphicHandle_GetHeightF(*image) * (float)ExRateY * 0.5f, nullptr, GrHandle, image, TransFlag);
	return 0;
}

int DrawRotaGraph3D(float x, float y, float z, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	const float rate = (float)ExRate;
	const float rateX = ((ReverseXFlag == TRUE) ? -1.0f : 1.0f) * rate;
	const float rateY = ((ReverseYFlag == TRUE) ? -1.0f : 1.0f) * rate;
	DrawGraph3DCenter(VGet(x, y, z), GraphicHandle_GetWidthF(*image) * 0.5f * rateX,
		GraphicHandle_GetHeightF(*image) * 0.5f * rateY, &Angle, GrHandle, image, TransFlag);
	return 0;
}

int DrawRota2Graph3D(float x, float y, float z, float cx, float cy, double ExtRateX, double ExtRateY, double Angle,
	int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	const int check = CheckDraw3D();
	if (check != 1) return check;
	const GraphicHandleData *image = GraphicImage_Find(GrHandle);
	if (image == nullptr) return -1;

	// cx、cy は画素数( cy は下が 0 )。反転は、頂点の位置を入れ替える
	const float rateX = (float)ExtRateX, rateY = (float)ExtRateY;
	const float left = -cx * rateX;
	const float right = (-cx + GraphicHandle_GetWidthF(*image)) * rateX;
	const float top = (-cy + GraphicHandle_GetHeightF(*image)) * rateY;
	const float bottom = -cy * rateY;
	const float xl = ReverseXFlag ? right : left, xr = ReverseXFlag ? left : right;
	const float yt = ReverseYFlag ? bottom : top, yb = ReverseYFlag ? top : bottom;
	const float bx[4] = { xl, xr, xl, xr };
	const float by[4] = { yt, yt, yb, yb };

	const float Sin = (float)sin((float)Angle);
	const float Cos = (float)cos((float)Angle);
	float rx[4], ry[4];
	for (int i = 0; i < 4; i++)
	{
		rx[i] = bx[i] * Cos - by[i] * Sin;
		ry[i] = bx[i] * Sin + by[i] * Cos;
	}
	DrawGraph3DQuad(VGet(x, y, z), rx, ry, GrHandle, image, TransFlag);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 旧バージョン用( VERTEX_3D )。ライティングはしない。カリングは効く
// ------------------------------------------------------------------------------------------------
template <class Index>
static int DrawPrimitiveBase(const VERTEX_3D *Vertex, int VertexNum, const Index *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (g_pDevice == nullptr) return -1;

	// 本家と同じく、画像の確認を先にする
	const GraphicHandleData *image = nullptr;
	if ((unsigned int)GrHandle != (unsigned int)DX_NONE_GRAPH)
	{
		image = GraphicImage_Find(GrHandle);
		if (image == nullptr) return -1;
	}
	const int check = CheckDraw3D();
	if (check != 1) return check;
	if (Vertex == nullptr || VertexNum < 0 || IndexNum < 0) return -1;

	int type = Polygon3DType_Triangle;
	std::vector<int> order;
	if (!BuildOrder(PrimitiveType, Indices != nullptr ? IndexNum : VertexNum, &type, order)) return -1;
	if (order.empty()) return 0;

	int red = 255, green = 255, blue = 255;
	DrawSetting_GetBright(&red, &green, &blue);
	const int alpha = DrawSetting_GetBlendMode() == DX_BLENDMODE_NOBLEND ? 255 : DrawSetting_GetBlendParam();

	std::vector<Polygon3DTexVertex> tex;
	std::vector<Polygon3DLightVertex> plain;
	for (int i : order)
	{
		size_t n = (size_t)i;
		if (Indices != nullptr) n = (size_t)Indices[i];
		if (n >= (size_t)VertexNum) return -1;
		const VERTEX_3D &s = Vertex[n];
		Polygon3DLightVertex v = {};
		v.pos = s.pos;
		v.dif = ScaleColor(GetColorU8(s.r, s.g, s.b, s.a), red, green, blue, alpha);
		if (image == nullptr)
		{
			plain.push_back(v);
			continue;
		}
		float u = s.u, tv = s.v;
		// テクスチャ座標変換( DrawPrimitive3D と同じ式 )
		if (g_TextureAddressTransformUse)
		{
			const MATRIX &m = g_TextureAddressTransformMatrix;
			u = s.u * m.m[0][0] + s.v * m.m[1][0] + m.m[2][0] + m.m[3][0];
			tv = s.u * m.m[0][1] + s.v * m.m[1][1] + m.m[2][1] + m.m[3][1];
		}
		tex.push_back({ v, u, tv });
	}

	MATRIX lightView;
	GetTransformToViewMatrix(&lightView);
	if (image == nullptr)
	{
		DrawVertices(type, plain.data(), (int)plain.size(), lightView, nullptr, FALSE, true);
		return 0;
	}
	GraphicImage_TransitionScreenToShaderResource(GrHandle);
	DrawVertices(type, tex.data(), (int)tex.size(), lightView, image, TransFlag, true);
	return 0;
}

int DrawPolygon3DBase(const VERTEX_3D *Vertex, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	return DrawPrimitiveBase(Vertex, VertexNum, (const unsigned short *)nullptr, 0, PrimitiveType, GrHandle, TransFlag);
}

int DrawPolygonIndexed3DBase(const VERTEX_3D *Vertex, int VertexNum, const unsigned short *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (Indices == nullptr) return -1;
	return DrawPrimitiveBase(Vertex, VertexNum, Indices, IndexNum, PrimitiveType, GrHandle, TransFlag);
}

int DrawPolygon32bitIndexed3DBase(const VERTEX_3D *Vertex, int VertexNum, const unsigned int *Indices, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (Indices == nullptr) return -1;
	return DrawPrimitiveBase(Vertex, VertexNum, Indices, IndexNum, PrimitiveType, GrHandle, TransFlag);
}

int DrawPolygon3D2(const VERTEX_3D *Vertex, int PolygonNum, int GrHandle, int TransFlag)
{
	return DrawPolygon3DBase(Vertex, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPolygon3D(const VERTEX_3D *Vertex, int PolygonNum, int GrHandle, int TransFlag)
{
	return DrawPolygon3D2(Vertex, PolygonNum, GrHandle, TransFlag);
}

