// ポリゴン描画( DrawPolygon 系 )：頂点ごとの座標・UV・色を指定して、三角形を描く
//   頂点は、CPU で PolyVertex に変換して、バッチに積む。発行は graphic.cpp の Graphic_FlushBatchNoMask( BatchKind::Poly )。
//   画像なし( DX_NONE_GRAPH )は、白い 1x1 の画像を使う。
#include <cmath>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>
#include "image.h"
#include "../3d/3d.h"
#include "../3d/3d_internal.h"
#include "image_internal.h"
#include "polygon_vs.h"
#include "polygon_ps.h"
#include "polygon_ps_1.h"
#include "polygon_ps_2.h"
#include "polygon_ps_3.h"
#include "polygon_ps_4.h"
#include "polygon_ps_5.h"
#include "polygon_ps_6.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"

Microsoft::WRL::ComPtr<ID3D12Resource> g_pPolyVB;
UINT g_PolyVBUsed = 0;
std::vector<PolyVertex> g_PolyVertices;
D3D12_GPU_DESCRIPTOR_HANDLE g_BatchPolySrv = {};

// 今のバッチの画像のテクスチャ( 同じテクスチャなら、SRV が別のハンドルでもバッチをまとめるための判定用 )
static ID3D12Resource* g_BatchPolyTexture = nullptr;

// ------------------------------------------------------------------------------------------------
// 描画設定(PSO)：画像描画と同じルートシグネチャを使う。頂点の入力だけが違う
// ------------------------------------------------------------------------------------------------
// [ブレンドの種類][形式][サンプル数]
static Microsoft::WRL::ComPtr<ID3D12PipelineState> g_PolyPsoCache[RenderBlend_Count][ScreenFormat_Count][GraphicSampleIndexCount];
// Zバッファを使う PSO
static std::map<std::tuple<int, int, int, unsigned long long, int, int>, Microsoft::WRL::ComPtr<ID3D12PipelineState>> g_PolyZPsoCache;

static const D3D12_INPUT_ELEMENT_DESC g_PolyInputLayout[] = {
	{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 20, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT,       0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
};
static_assert(sizeof(PolyVertex) == 44, "PolyVertex の大きさが、入力レイアウトと合わない");

// 描画の種類( 本家の RENDER_BLEND_TYPE )に合った、ピクセルシェーダーを返す
static inline D3D12_SHADER_BYTECODE GraphicPoly_SelectPS(int Blend)
{
	switch (Graphic_GetBlendRenderType(Blend))
	{
	case 1: return { g_PolyPS1, sizeof(g_PolyPS1) };
	case 2: return { g_PolyPS2, sizeof(g_PolyPS2) };
	case 3: return { g_PolyPS3, sizeof(g_PolyPS3) };
	case 4: return { g_PolyPS4, sizeof(g_PolyPS4) };
	case 5: return { g_PolyPS5, sizeof(g_PolyPS5) };
	case 6: return { g_PolyPS6, sizeof(g_PolyPS6) };
	default: return { g_PolyPS, sizeof(g_PolyPS) };
	}
}

ID3D12PipelineState* GraphicPoly_GetPSO(int Blend, ScreenFormat Format, int Samples, unsigned long long ZKey, int DepthFormat, int Cull)
{
	const int sampleIndex = Graphic_SampleIndex(Samples);
	if ((int)Format < 0 || Format >= ScreenFormat_Count || sampleIndex < 0 || Blend < 0 || Blend >= RenderBlend_Count + Graphic_GetCustomBlendCount()) return nullptr;
	if (DepthFormat < 0 || DepthFormat > 2) return nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState>& slot = (ZKey == 0 && Cull == 0 && Blend < RenderBlend_Count)
		? g_PolyPsoCache[Blend][Format][sampleIndex]
		: g_PolyZPsoCache[std::make_tuple(Blend, (int)Format, sampleIndex, ZKey, DepthFormat, Cull)];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_pImageRootSignature.Get();
	psoDesc.VS = { g_PolyVS, sizeof(g_PolyVS) };
	psoDesc.PS = GraphicPoly_SelectPS(Blend);
	psoDesc.InputLayout = { g_PolyInputLayout, _countof(g_PolyInputLayout) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = Samples;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	// FrontCounterClockwise は FALSE( 右回りが表 )。1 は裏( 左回り )、2 は表( 右回り )を消す( 本家と同じ )
	psoDesc.RasterizerState.CullMode = Cull == 1 ? D3D12_CULL_MODE_BACK : Cull == 2 ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	if (ZKey != 0)
	{
		// Zバッファを使う( 画像、図形と同じ )
		bool write = false;
		int cmpType = DX_CMP_LESSEQUAL;
		int bias = 0;
		DrawSetting_DecodeZKey(ZKey, &write, &cmpType, &bias);
		psoDesc.DSVFormat = Screen_DepthFormatOf(DepthFormat);
		psoDesc.DepthStencilState.DepthEnable = TRUE;
		psoDesc.DepthStencilState.DepthWriteMask = write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		psoDesc.DepthStencilState.DepthFunc = (D3D12_COMPARISON_FUNC)cmpType;
		psoDesc.RasterizerState.DepthBias = bias;
		psoDesc.RasterizerState.DepthBiasClamp = 0.0f;
		psoDesc.RasterizerState.SlopeScaledDepthBias = 0.0f;
	}
	psoDesc.BlendState.RenderTarget[0] = Graphic_MakeBlendDesc(Blend);

	const HRESULT hr = g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot));
	if (FAILED(hr))
	{
		MessageBoxA(nullptr, "ポリゴン描画用PSOの作成に失敗", "PSOエラー", MB_OK);
		return nullptr;
	}
	return slot.Get();
}

// 頂点バッファ( 1フレーム分 )を、初めて使うときに作る
static bool PolyEnsureVertexBuffer()
{
	if (g_pPolyVB) return true;
	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
	D3D12_RESOURCE_DESC bufDesc = {};
	bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	bufDesc.Width = sizeof(PolyVertex) * (UINT64)MaxFramePolyVertexCount * FrameSlotCount;
	bufDesc.Height = 1;
	bufDesc.DepthOrArraySize = 1;
	bufDesc.MipLevels = 1;
	bufDesc.SampleDesc.Count = 1;
	bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
	return SUCCEEDED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_pPolyVB)));
}

// ------------------------------------------------------------------------------------------------
// 描く画像の用意
// ------------------------------------------------------------------------------------------------
static int g_PolyWhiteHandle = -1;

bool GraphicPoly_HasWhiteImage()
{
	// 画像なし( DX_NONE_GRAPH )は、白い 1x1 の画像( 最初に使うときに作る。InitGraph などで消えたら、作り直す )
	return GraphicImage_Find(g_PolyWhiteHandle) != nullptr;
}

static GraphicHandleData* PolyFindImage(int GrHandle)
{
	if ((unsigned int)GrHandle != (unsigned int)DX_NONE_GRAPH) return GraphicImage_Find(GrHandle);

	GraphicHandleData* pWhite = GraphicImage_Find(g_PolyWhiteHandle);
	if (pWhite != nullptr) return pWhite;
	const int handle = MakeGraph(1, 1);
	if (handle < 0) return nullptr;
	const unsigned char white[4] = { 255, 255, 255, 255 };
	if (GraphicImage_UpdateRegion(handle, 0, 0, 1, 1, white, 4) != 0) return nullptr;
	g_PolyWhiteHandle = handle;
	return GraphicImage_Find(g_PolyWhiteHandle);
}

// ------------------------------------------------------------------------------------------------
// 三角形のリスト( 頂点 count 個。3 の倍数 )を、バッチに積む
// ------------------------------------------------------------------------------------------------
static void PolyPush(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, const PolyVertex* verts, size_t count, int cull)
{
	const int blend = DrawSetting_GetRenderBlend(transFlag);
	// アルファテスト + 画像の RGB を無視するか
	const int alphaTest = DrawSetting_GetTextureKey(blend);
	// 3 の倍数。1回に積む数( バッチの途中で、三角形が切れないようにする )
	const size_t Chunk = 30000;

	for (size_t i = 0; i < count; i += Chunk)
	{
		const size_t n = (count - i) < Chunk ? (count - i) : Chunk;
		const bool sameState = (g_BatchKind == BatchKind::Poly) && (g_BatchPolyTexture == pTexture) && (g_BatchBlend == blend) && (g_BatchAlphaTest == alphaTest) && (g_BatchCull == cull);
		const bool needFlush = !sameState || (g_PolyVertices.size() + n > MaxPolyBatchVertexCount);
		if (needFlush) FlushCurrentBatch();

		g_BatchKind = BatchKind::Poly;
		g_BatchBlend = blend;
		g_BatchAlphaTest = alphaTest;
		g_BatchCull = cull;
		if (needFlush || g_PolyVertices.empty())
		{
			g_BatchPolySrv = srvHandle;
			g_BatchPolyTexture = pTexture;
		}
		g_PolyVertices.insert(g_PolyVertices.end(), verts + i, verts + i + n);
	}
}

// 頂点の色に掛ける、明るさ( SetDrawBright )と α( ブレンドのパラメータ。NOBLEND は 1 )
struct PolyColorScale { float r, g, b, a; };
static PolyColorScale PolyGetColorScale()
{
	int red = 255, green = 255, blue = 255;
	DrawSetting_GetBright(&red, &green, &blue);
	PolyColorScale s;
	s.r = red / 255.0f; s.g = green / 255.0f; s.b = blue / 255.0f;
	s.a = DrawSetting_GetBlendAlpha();
	return s;
}

// プリミティブの種類から、三角形の頂点番号( 3 個ずつ )を作る。三角形でない種類は false
static bool PolyBuildTriangleIndices(int PrimitiveType, int VertexNum, std::vector<unsigned int>& out)
{
	out.clear();
	if (VertexNum < 3) return true;
	if (PrimitiveType == DX_PRIMTYPE_TRIANGLELIST)
	{
		for (int i = 0; i + 2 < VertexNum; i += 3) { out.push_back(i); out.push_back(i + 1); out.push_back(i + 2); }
	}
	else if (PrimitiveType == DX_PRIMTYPE_TRIANGLESTRIP)
	{
		for (int i = 0; i + 2 < VertexNum; i++)
		{
			if (i % 2 == 0) { out.push_back(i); out.push_back(i + 1); out.push_back(i + 2); }
			// 奇数番目は、向きをそろえる
			else            { out.push_back(i + 1); out.push_back(i); out.push_back(i + 2); }
		}
	}
	else if (PrimitiveType == DX_PRIMTYPE_TRIANGLEFAN)
	{
		for (int i = 1; i + 1 < VertexNum; i++) { out.push_back(0); out.push_back(i); out.push_back(i + 1); }
	}
	else return false;
	return true;
}

// 変換済みの頂点( src。VertexNum 個 )と、三角形の頂点番号( tri。3 の倍数個 )から、三角形のリストを作って積む
static int PolySubmit(const std::vector<PolyVertex>& src, const unsigned int* tri, size_t triCount, GraphicHandleData* pImage, int GrHandle, bool transFlag)
{
	if (triCount == 0) return 0;
	if (!PolyEnsureVertexBuffer()) return -1;
	GraphicImage_TransitionScreenToShaderResource((unsigned int)GrHandle != (unsigned int)DX_NONE_GRAPH ? GrHandle : g_PolyWhiteHandle);

	std::vector<PolyVertex> list;
	list.reserve(triCount);
	for (size_t i = 0; i < triCount; i++) list.push_back(src[tri[i]]);
	PolyPush(pImage->Texture.Get(), pImage->SrvGpuHandle, transFlag, list.data(), list.size(), Culling_GetDrawMode());
	return 0;
}

// 積み済みの頂点( 三角形のリスト )を、そのまま積む( アンチエイリアス付きの図形用。TransFlag は真 )
int GraphicPoly_PushTriangles(int GrHandle, const PolyVertex* Vertices, size_t VertexNum)
{
	if (VertexNum == 0) return 0;
	GraphicHandleData* pImage = PolyFindImage(GrHandle);
	if (pImage == nullptr) return -1;
	if (!PolyEnsureVertexBuffer()) return -1;
	GraphicImage_TransitionScreenToShaderResource(GrHandle);
	// アンチエイリアス付きの図形には、カリングを効かせない
	PolyPush(pImage->Texture.Get(), pImage->SrvGpuHandle, true, Vertices, VertexNum, 0);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// DrawPolygonBase( VERTEX 版 )
// ------------------------------------------------------------------------------------------------
int DrawPolygonBase(const VERTEX* VertexArray, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag, int UVScaling)
{
	// 画像の指定があるときは、無効なら -1。UVScaling が真なら、UV を「画像の中の位置」として、テクスチャ全体に対する値に直す。
	// Z 値は、SetDrawZ の値。明るさと α は、頂点の色に掛ける。点と線の種類は、まだ使えない( -1 )
	if (VertexArray == nullptr || VertexNum < 0) return -1;
	GraphicHandleData* pImage = PolyFindImage(GrHandle);
	if (pImage == nullptr) return -1;

	std::vector<unsigned int> tri;
	if (!PolyBuildTriangleIndices(PrimitiveType, VertexNum, tri)) return -1;

	// UV の変換( テクスチャ全体に対する値へ )
	float uScale = 1.0f, vScale = 1.0f, uPos = 0.0f, vPos = 0.0f;
	if (UVScaling && (unsigned int)GrHandle != (unsigned int)DX_NONE_GRAPH)
	{
		const float texW = (float)(pImage->TexWidth != 0 ? pImage->TexWidth : pImage->Width);
		const float texH = (float)(pImage->TexHeight != 0 ? pImage->TexHeight : pImage->Height);
		uScale = GraphicHandle_GetWidthF(*pImage) / texW;  uPos = GraphicHandle_GetSrcXF(*pImage) / texW;
		vScale = GraphicHandle_GetHeightF(*pImage) / texH; vPos = GraphicHandle_GetSrcYF(*pImage) / texH;
	}

	DrawSettingZBuffer zSetting;
	DrawSetting_GetZBuffer(&zSetting);
	const PolyColorScale scale = PolyGetColorScale();
	// 画像なしのときは、4 を足す( シェーダーで、画像なしの反転を、頂点の色の反転にするため )
	const float drawMode = (float)DrawSetting_GetDrawMode() + ((unsigned int)GrHandle == (unsigned int)DX_NONE_GRAPH ? 4.0f : 0.0f);
	const float ignoreAlpha = TransFlag ? 0.0f : 1.0f;

	std::vector<PolyVertex> src((size_t)VertexNum);
	for (int i = 0; i < VertexNum; i++)
	{
		const VERTEX& s = VertexArray[i];
		PolyVertex& d = src[(size_t)i];
		d.x = s.x; d.y = s.y; d.z = zSetting.DrawZ;
		d.u = s.u * uScale + uPos; d.v = s.v * vScale + vPos;
		d.r = s.r / 255.0f * scale.r; d.g = s.g / 255.0f * scale.g; d.b = s.b / 255.0f * scale.b; d.a = s.a / 255.0f * scale.a;
		d.ignoreTexAlpha = ignoreAlpha; d.drawMode = drawMode;
	}
	return PolySubmit(src, tri.data(), tri.size(), pImage, GrHandle, TransFlag != 0);
}

// 三角形の集合( VERTEX 版 )
int DrawPolygon(const VERTEX* VertexArray, int PolygonNum, int GrHandle, int TransFlag, int UVScaling)
{
	return DrawPolygonBase(VertexArray, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag, UVScaling);
}

// ------------------------------------------------------------------------------------------------
// VERTEX2D 版( DrawPrimitive2D と同じ処理 )：Z 値は pos.z、UV はテクスチャ全体に対する値のまま。明るさと α は、頂点の色に掛ける
// ------------------------------------------------------------------------------------------------
int PolyDraw2D(const VERTEX2D* VertexArray, int VertexNum, const void* IndexArray, bool Index32, int IndexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	if (VertexArray == nullptr || VertexNum < 0) return -1;
	GraphicHandleData* pImage = PolyFindImage(GrHandle);
	if (pImage == nullptr) return -1;

	std::vector<unsigned int> tri;
	if (IndexArray == nullptr)
	{
		if (!PolyBuildTriangleIndices(PrimitiveType, VertexNum, tri)) return -1;
	}
	else
	{
		// インデックス付き：IndexNum 個の番号から、種類に合わせて三角形を作る( 番号が範囲外なら -1 )
		std::vector<unsigned int> idx((size_t)(IndexNum > 0 ? IndexNum : 0));
		for (int i = 0; i < IndexNum; i++)
		{
			const unsigned int v = Index32 ? ((const unsigned int*)IndexArray)[i] : (unsigned int)((const unsigned short*)IndexArray)[i];
			if (v >= (unsigned int)VertexNum) return -1;
			idx[(size_t)i] = v;
		}
		std::vector<unsigned int> order;
		if (!PolyBuildTriangleIndices(PrimitiveType, IndexNum, order)) return -1;
		for (size_t i = 0; i < order.size(); i++) tri.push_back(idx[order[i]]);
	}

	const PolyColorScale scale = PolyGetColorScale();
	// 画像なしのときは、4 を足す( シェーダーで、画像なしの反転を、頂点の色の反転にするため )
	const float drawMode = (float)DrawSetting_GetDrawMode() + ((unsigned int)GrHandle == (unsigned int)DX_NONE_GRAPH ? 4.0f : 0.0f);
	const float ignoreAlpha = TransFlag ? 0.0f : 1.0f;

	std::vector<PolyVertex> src((size_t)VertexNum);
	for (int i = 0; i < VertexNum; i++)
	{
		const VERTEX2D& s = VertexArray[i];
		PolyVertex& d = src[(size_t)i];
		d.x = s.pos.x; d.y = s.pos.y; d.z = s.pos.z;
		d.u = s.u; d.v = s.v;
		d.r = s.dif.r / 255.0f * scale.r; d.g = s.dif.g / 255.0f * scale.g; d.b = s.dif.b / 255.0f * scale.b; d.a = s.dif.a / 255.0f * scale.a;
		d.ignoreTexAlpha = ignoreAlpha; d.drawMode = drawMode;
	}
	return PolySubmit(src, tri.data(), tri.size(), pImage, GrHandle, TransFlag != 0);
}

int DrawPolygon2D(const VERTEX2D* VertexArray, int PolygonNum, int GrHandle, int TransFlag)
{
	return PolyDraw2D(VertexArray, PolygonNum * 3, nullptr, false, 0, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPolygonIndexed2D(const VERTEX2D* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum, int GrHandle, int TransFlag)
{
	if (IndexArray == nullptr) return -1;
	return PolyDraw2D(VertexArray, VertexNum, IndexArray, false, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

int DrawPolygon32bitIndexed2D(const VERTEX2D* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum, int GrHandle, int TransFlag)
{
	if (IndexArray == nullptr) return -1;
	return PolyDraw2D(VertexArray, VertexNum, IndexArray, true, PolygonNum * 3, DX_PRIMTYPE_TRIANGLELIST, GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// 円グラフ的な描画( DrawCircleGauge )
// ------------------------------------------------------------------------------------------------
static const double kGaugePi = 3.14159265358979323846;
static const float kGaugePiF = 3.1415926535897932384626433832795f;

// 描画範囲を元に戻す( full：描画先全体のままだった )
static void GaugeRestoreDrawArea(bool full, const RECT& backup)
{
	// 画像の中心を CenterX, CenterY に置き、StartPercent から Percent までの扇形だけを描く( 0% が真上、時計回り )。
	// 90 度ごとに三角形に分けて、DrawPolygon で描く( 最大 12 個 )。描画範囲は、ゲージの四角に絞る( 元の描画範囲とは重ねる )。
	// 整数版と F 版の違いは、四角の余白だけ( 整数版：Scale が 1 なら 0、それ以外 1。F 版：2 )
	if (full)
	{
		FlushCurrentBatch();
		DrawSetting_ResetDrawArea();
		Screen_ApplyScissor();
	}
	else
	{
		SetDrawArea(backup.left, backup.top, backup.right, backup.bottom);
	}
}

// 三角形 1 つを描く( 頂点は、中心からの位置。UV は、画像全体を 0〜1 とした値 )
static void GaugeDrawTriangle(int GrHandle, float CenterX, float CenterY, const float (*pos)[2], float SizeR, int ReverseX, int ReverseY)
{
	VERTEX vert[3];
	for (int i = 0; i < 3; i++)
	{
		vert[i].x = (ReverseX ? -pos[i][0] : pos[i][0]) + CenterX;
		vert[i].y = (ReverseY ? -pos[i][1] : pos[i][1]) + CenterY;
		vert[i].u = pos[i][0] * SizeR + 0.5f;
		vert[i].v = pos[i][1] * SizeR + 0.5f;
		vert[i].b = 255; vert[i].g = 255; vert[i].r = 255; vert[i].a = 255;
	}
	DrawPolygon(vert, 1, GrHandle, TRUE, TRUE);
}

static int GaugeDraw(float CenterXF, float CenterYF, int CenterXI, int CenterYI, double Percent, int GrHandle, double StartPercent, double Scale, int ReverseX, int ReverseY, bool IsF)
{
	if (GraphicImage_Find(GrHandle) == nullptr) return -1;

	// 範囲を丸める
	if (StartPercent > 200.0) StartPercent = 200.0;
	else if (StartPercent < -100.0) StartPercent = -100.0;
	if (Percent > 200.0) Percent = 200.0;
	else if (Percent < -100.0) Percent = -100.0;
	if (Percent - StartPercent > 100.0)
	{
		StartPercent = 0.0;
		Percent = 100.0;
	}
	if (StartPercent >= Percent) return 0;

	int sizeX = 0, sizeY = 0;
	GetGraphSize(GrHandle, &sizeX, &sizeY);
	if (sizeX <= 0 || sizeY <= 0) return -1;

	const float radian = (float)(Percent * 2 * kGaugePi / 100.0);
	const float radian2 = (float)(StartPercent * 2 * kGaugePi / 100.0);
	const float length = (float)(sizeX * Scale * 0.75f);
	const float sizeR = (float)(1.0f / (sizeX * Scale));

	// 90 度ごとの位置( 上、右、下、左 )と、終わりの角度、始まりの角度の位置
	const float position[4][2] = { { 0.0f, -length }, { length, 0.0f }, { 0.0f, length }, { -length, 0.0f } };
	const float positionR2[2] = { cosf(radian2 - kGaugePiF * 0.5f) * length, sinf(radian2 - kGaugePiF * 0.5f) * length };
	const float positionR[2] = { cosf(radian - kGaugePiF * 0.5f) * length, sinf(radian - kGaugePiF * 0.5f) * length };

	// 描画範囲をゲージの四角に絞る
	RECT backup = { 0, 0, 0, 0 };
	const bool full = !DrawSetting_GetDrawArea(&backup);
	RECT rect;
	if (Scale != 1.0)
	{
		const int halfX = (int)(sizeX * Scale) / 2, halfY = (int)(sizeY * Scale) / 2;
		const int m = IsF ? 2 : 1;
		rect.left = CenterXI - halfX - m;  rect.top = CenterYI - halfY - m;
		rect.right = CenterXI + halfX + m; rect.bottom = CenterYI + halfY + m;
	}
	else
	{
		const int m = IsF ? 2 : 0;
		rect.left = CenterXI - sizeX / 2 - m;  rect.top = CenterYI - sizeY / 2 - m;
		rect.right = CenterXI + sizeX / 2 + m; rect.bottom = CenterYI + sizeY / 2 + m;
	}
	if (!full)
	{
		if (rect.left < backup.left) rect.left = backup.left;
		if (rect.top < backup.top) rect.top = backup.top;
		if (rect.right > backup.right) rect.right = backup.right;
		if (rect.bottom > backup.bottom) rect.bottom = backup.bottom;
		// 重なりが無い
		if (rect.left >= rect.right || rect.top >= rect.bottom) return 0;
	}
	SetDrawArea(rect.left, rect.top, rect.right, rect.bottom);

	// 90 度分ずつ描く
	for (int i = 0; i < 12; i++)
	{
		const float startRad = kGaugePiF * 0.5f * (float)(i - 4);
		const float endRad = kGaugePiF * 0.5f * (float)(i - 4 + 1);
		if ((radian2 >= startRad && radian2 <= endRad) || (startRad >= radian2 && startRad <= radian))
		{
			float vertex[3][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f } };
			const float* v1 = radian2 <= startRad ? position[i % 4] : positionR2;
			const float* v2 = radian >= endRad ? position[(i + 1) % 4] : positionR;
			vertex[1][0] = v1[0]; vertex[1][1] = v1[1];
			vertex[2][0] = v2[0]; vertex[2][1] = v2[1];
			GaugeDrawTriangle(GrHandle, CenterXF, CenterYF, vertex, sizeR, ReverseX, ReverseY);
		}
	}

	GaugeRestoreDrawArea(full, backup);
	return 0;
}

int DrawCircleGauge(int CenterX, int CenterY, double Percent, int GrHandle, double StartPercent, double Scale, int ReverseX, int ReverseY)
{
	return GaugeDraw((float)CenterX, (float)CenterY, CenterX, CenterY, Percent, GrHandle, StartPercent, Scale, ReverseX, ReverseY, false);
}

int DrawCircleGaugeF(float CenterX, float CenterY, double Percent, int GrHandle, double StartPercent, double Scale, int ReverseX, int ReverseY)
{
	return GaugeDraw(CenterX, CenterY, (int)CenterX, (int)CenterY, Percent, GrHandle, StartPercent, Scale, ReverseX, ReverseY, true);
}









