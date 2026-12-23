#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "image.h"
#include "image_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include "../3d/camera/camera_internal.h"

// ------------------------------------------------------------------------------------------------
// 画像バッチにインスタンスを積む(座標計算は一切せず、パラメータをそのまま積むだけ)
// ------------------------------------------------------------------------------------------------
// 今のバッチのテクスチャ( 同じテクスチャなら、SRV が別のハンドルでもバッチをまとめるための判定用 )
static ID3D12Resource* g_BatchImageTexture = nullptr;
// 今のバッチのブレンド画像( SetBlendGraph )のテクスチャ。なしなら nullptr。違うブレンド画像の描画は、同じバッチにまとめられない
static ID3D12Resource* g_BatchBlendTexture = nullptr;

// 画像バッチにインスタンスを1つ積む( バッチの区切りの判定と、明るさ・描画モードの設定を行う )
// vertexCount は 1枚あたりの頂点数。違う頂点数の描画は、同じ DrawInstanced にまとめられないので、バッチを区切る
static void PushImageInstance(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, UINT vertexCount,
	ImageInstanceData& inst)
{
	// ブレンド画像( SetBlendGraph )
	BlendGraphSetting blendSetting = {};
	GraphicHandleData* pBlend = nullptr;
	if (DrawSetting_GetBlendGraph(&blendSetting))
	{
		pBlend = GraphicImage_Find(blendSetting.Handle);
		if (pBlend != nullptr && !pBlend->Texture) pBlend = nullptr;
	}
	// MakeScreen の画面なら、画像として読める状態にする
	if (pBlend != nullptr) GraphicImage_TransitionScreenToShaderResource(blendSetting.Handle);
	ID3D12Resource* blendTexture = pBlend != nullptr ? pBlend->Texture.Get() : nullptr;

	// 実際に使うブレンド( 本家の描画準備と同じ。NOBLEND は、αがある画像か、ワイプのブレンド画像があるときだけ ALPHA にする )
	const bool srcHasAlpha = transFlag || (pBlend != nullptr && blendSetting.Type == DX_BLENDGRAPHTYPE_WIPE);
	int blend = DrawSetting_GetRenderBlend(srcHasAlpha);
	// 境界幅が 1 以下のワイプは、αブレンドを切る( 本家と同じ )
	if (pBlend != nullptr && blendSetting.Type == DX_BLENDGRAPHTYPE_WIPE && blendSetting.Param1 <= 1) blend = Graphic_WithNoBlendState(blend);
	// アルファテスト + 画像の RGB を無視するか
	int alphaTest = DrawSetting_GetTextureKey(blend, pBlend != nullptr && (blendSetting.Type == DX_BLENDGRAPHTYPE_NORMAL || blendSetting.Type == DX_BLENDGRAPHTYPE_ALPHA));
	// 軽いシェーダーを使える描画か( 描画モードの値は 0 が最近点 )
	const bool simple = pBlend == nullptr && DrawSetting_GetImageColor()[3] == 0.0f;
	// 軽いシェーダー( ALPHA のとき )は、α が 0 の画素を自分で捨てる。「α > 0」のテストを、重ねてかけない( Zバッファを使うときは、軽いシェーダーを使わないので、テストを残す )
	if (simple && blend == RenderBlend_Alpha && alphaTest == ((DX_CMP_GREATER << 8) | 0) && DrawSetting_GetAlphaTestKey() == 0 && DrawSetting_GetZKey2D() == 0) alphaTest = 0;

	bool sameTexture = (g_BatchKind == BatchKind::Image) && (g_BatchImageTexture == pTexture) && (g_BatchBlendTexture == blendTexture);
	bool needFlush = !sameTexture || (g_BatchBlend != blend) || (g_BatchAlphaTest != alphaTest)
		|| (g_BatchImageSimple != simple)
		|| (g_ImageInstanceCount != 0 && g_BatchImageVertexCount != vertexCount)
		|| (g_ImageInstanceCount + 1 > MaxImageInstanceCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Image;
	g_BatchBlend = blend;
	g_BatchAlphaTest = alphaTest;
	// バッチの先頭で使った SRV を、まとめて描くときにバインドする( 同じテクスチャなら、どの SRV でも同じ結果になる )
	if (needFlush || g_ImageInstanceCount == 0)
	{
		g_BatchImageSrv = srvHandle;
		g_BatchImageTexture = pTexture;
		g_BatchImageVertexCount = vertexCount;
		g_BatchImageSimple = simple;
		g_BatchBlendTexture = blendTexture;
		// 使わないときも、何か入れておく必要がある
		g_BatchBlendSrv = pBlend != nullptr ? pBlend->SrvGpuHandle : srvHandle;
	}

	// ブレンド画像の情報をインスタンスに入れる
	// 本家と同じ：αのない描画( TransFlag 偽 )は、テクスチャのαを無視する
	inst.BlendType = 0.0f; inst.BlendParam0 = 0.0f; inst.BlendParam1 = 0.0f; inst.IgnoreTexAlpha = transFlag ? 0.0f : 1.0f;
	inst.BlendOriginX = 0.0f; inst.BlendOriginY = 0.0f; inst.BlendWidth = 1.0f; inst.BlendHeight = 1.0f;
	inst.BlendUvLeft = 0.0f; inst.BlendUvTop = 0.0f; inst.BlendUvWidth = 1.0f; inst.BlendUvHeight = 1.0f;
	if (pBlend != nullptr)
	{
		// 1：通常、2：ワイプ、3：α
		inst.BlendType = (float)(blendSetting.Type + 1);
		inst.BlendParam0 = (float)blendSetting.Param0;
		inst.BlendParam1 = (float)blendSetting.Param1;

		// ブレンド画像の左上の画面座標
		float originX = 0.0f, originY = 0.0f;
		if (blendSetting.PosMode == DX_BLENDGRAPH_POSMODE_DRAWGRAPH)
		{
			// 描く画像の左上( 回転しない描画での位置。自由変形は、左上の頂点 )
			if (inst.FlipX > 1.5f) { originX = inst.PosX; originY = inst.PosY; }
			else { originX = inst.PosX - inst.CenterX * inst.ExRateX; originY = inst.PosY - inst.CenterY * inst.ExRateY; }
		}
		inst.BlendOriginX = originX + (float)blendSetting.X;
		inst.BlendOriginY = originY + (float)blendSetting.Y;
		inst.BlendWidth = GraphicHandle_GetWidthF(*pBlend);
		inst.BlendHeight = GraphicHandle_GetHeightF(*pBlend);
		const float texW = (float)(pBlend->TexWidth != 0 ? pBlend->TexWidth : pBlend->Width);
		const float texH = (float)(pBlend->TexHeight != 0 ? pBlend->TexHeight : pBlend->Height);
		inst.BlendUvLeft = GraphicHandle_GetSrcXF(*pBlend) / texW; inst.BlendUvTop = GraphicHandle_GetSrcYF(*pBlend) / texH;
		inst.BlendUvWidth = GraphicHandle_GetWidthF(*pBlend) / texW; inst.BlendUvHeight = GraphicHandle_GetHeightF(*pBlend) / texH;
	}

	// 明るさ( SetDrawBright )と描画モード( SetDrawMode )
	// ( Set 側で作り置きした 4 つの値( 明るさ RGB、描画モード )を、そのまま写す )
	std::memcpy(&inst.BrightRed, DrawSetting_GetImageColor(), sizeof(float) * 4);
	// このフレームの領域を超える分は、書かない( 個数だけ数えて、発行のときに、バッチごと捨てる )
	const UINT writeIndex = g_ImageInstanceVBUsed + g_ImageInstanceCount;
	if (writeIndex < (g_FrameSlot + 1) * MaxFrameImageInstanceCount) g_pImageInstanceMapped[writeIndex] = inst;
	g_ImageInstanceCount++;
}

void Graphic_PushImageQuad(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, float globalAlpha,
	float x, float y, float width, float height,
	bool flipX, bool flipY, float centerX, float centerY, float exRateX, float exRateY, float angle,
	const float uvRect[4])
{
	ImageInstanceData inst;
	inst.PosX = x; inst.PosY = y; inst.SizeX = width; inst.SizeY = height;
	inst.CenterX = centerX; inst.CenterY = centerY; inst.ExRateX = exRateX; inst.Angle = angle;
	inst.FlipX = flipX ? 1.0f : 0.0f; inst.FlipY = flipY ? 1.0f : 0.0f; inst.Alpha = globalAlpha; inst.ExRateY = exRateY;
	inst.UvLeft = uvRect[0]; inst.UvTop = uvRect[1]; inst.UvWidth = uvRect[2]; inst.UvHeight = uvRect[3];
	PushImageInstance(pTexture, srvHandle, transFlag, 6, inst);
}

// 自由変形：頂点の座標は、同じ 80 バイトのインスタンスに詰める( FlipX = 2 が、自由変形の印 )
//   PosX..SizeY = 左上.xy, 右上.xy   CenterX..Angle = 右下.xy, 左下.xy   FlipY = 1辺のマス数
void Graphic_PushImageModi(ID3D12Resource* pTexture, D3D12_GPU_DESCRIPTOR_HANDLE srvHandle, bool transFlag, float globalAlpha,
	const float xy[8], int cells, const float uvRect[4])
{
	ImageInstanceData inst;
	inst.PosX = xy[0]; inst.PosY = xy[1]; inst.SizeX = xy[2]; inst.SizeY = xy[3];
	inst.CenterX = xy[4]; inst.CenterY = xy[5]; inst.ExRateX = xy[6]; inst.Angle = xy[7];
	inst.FlipX = 2.0f; inst.FlipY = (float)cells; inst.Alpha = globalAlpha; inst.ExRateY = 0.0f;
	inst.UvLeft = uvRect[0]; inst.UvTop = uvRect[1]; inst.UvWidth = uvRect[2]; inst.UvHeight = uvRect[3];
	PushImageInstance(pTexture, srvHandle, transFlag, (UINT)(6 * cells * cells), inst);
}

// 元の画像のうち、描く部分( 画像ハンドル内の座標、px )
struct SrcRect
{
	int X, Y, Width, Height;
};

// 画像内の矩形( float 版。DrawRectGraphF2 系が使う )
struct SrcRectF
{
	float X, Y, Width, Height;
};

// ------------------------------------------------------------------------------------------------
// 画像描画(内部共通処理): バッチに積むだけで、GPUへの発行はgraphic.cppがまとめて行う
// ------------------------------------------------------------------------------------------------
// 検索済みのハンドルデータ( pHandle )を受け取る版。ハンドルの検索は、ロックを取るので、1回の描画につき1回だけにする
static int DrawGraphInternalFH(GraphicHandleData* pHandle, float x, float y, float width, float height, int GrHandle, int TransFlag,
	bool flipX = false, bool flipY = false,
	float centerX = 0.0f, float centerY = 0.0f, float exRateX = 1.0f, float exRateY = 1.0f, float angle = 0.0f,
	const SrcRect* pSrc = nullptr, const SrcRectF* pSrcF = nullptr)
{
	// pSrc が nullptr なら、画像全体を描く

	// MakeScreenの画面をここで使う場合、まだ描画対象状態のままなら画像として読める状態に戻す
	GraphicImage_TransitionScreenToShaderResourceP(GrHandle, pHandle);

	const GraphicHandleData& handle = *pHandle;

	const float globalAlpha = DrawSetting_GetBlendAlpha();

	// テクスチャ内の矩形( 派生ハンドルは、元のテクスチャの一部だけを指している )
	const int texWidth = handle.TexWidth != 0 ? handle.TexWidth : handle.Width;
	const int texHeight = handle.TexHeight != 0 ? handle.TexHeight : handle.Height;
	// pSrcF があれば、画像内の矩形を float で指定( 本家の DrawRectGraphF2 系 )
	float srcX, srcY, srcWidth, srcHeight;
	if (pSrcF != nullptr)
	{
		srcX = GraphicHandle_GetSrcXF(handle) + pSrcF->X;
		srcY = GraphicHandle_GetSrcYF(handle) + pSrcF->Y;
		srcWidth = pSrcF->Width;
		srcHeight = pSrcF->Height;
	}
	else
	{
		srcX = GraphicHandle_GetSrcXF(handle) + (float)(pSrc ? pSrc->X : 0);
		srcY = GraphicHandle_GetSrcYF(handle) + (float)(pSrc ? pSrc->Y : 0);
		srcWidth = pSrc ? (float)pSrc->Width : GraphicHandle_GetWidthF(handle);
		srcHeight = pSrc ? (float)pSrc->Height : GraphicHandle_GetHeightF(handle);
	}
	const float uvRect[4] = { srcX / texWidth, srcY / texHeight, srcWidth / texWidth, srcHeight / texHeight };

	Graphic_PushImageQuad(handle.Texture.Get(), handle.SrvGpuHandle, TransFlag != 0, globalAlpha,
		x, y, width, height,
		flipX, flipY, centerX, centerY, exRateX, exRateY, angle, uvRect);
	return 0;
}

// ハンドルを検索してから描く版
static int DrawGraphInternalF(float x, float y, float width, float height, int GrHandle, int TransFlag,
	bool flipX = false, bool flipY = false,
	float centerX = 0.0f, float centerY = 0.0f, float exRateX = 1.0f, float exRateY = 1.0f, float angle = 0.0f,
	const SrcRect* pSrc = nullptr, const SrcRectF* pSrcF = nullptr)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	return DrawGraphInternalFH(pHandle, x, y, width, height, GrHandle, TransFlag,
		flipX, flipY, centerX, centerY, exRateX, exRateY, angle, pSrc, pSrcF);
}

// 整数座標版( 中身は float 版 )
static int DrawGraphInternal(int x, int y, int width, int height, int GrHandle, int TransFlag,
	bool flipX = false, bool flipY = false,
	float centerX = 0.0f, float centerY = 0.0f, float exRateX = 1.0f, float exRateY = 1.0f, float angle = 0.0f,
	const SrcRect* pSrc = nullptr)
{
	return DrawGraphInternalF((float)x, (float)y, (float)width, (float)height, GrHandle, TransFlag,
		flipX, flipY, centerX, centerY, exRateX, exRateY, angle, pSrc);
}

// ================================================================================================
// 拡大・回転描画の共通処理( 本家の DrawRotaGraph3F_Base などに当たる )
// ================================================================================================

// 拡大描画( 左上 (x1f,y1f)、右下 (x2f,y2f)。大小が逆なら反転 )
//   本家：座標を整数にして( 0 へ切り捨て )、横か縦が同じなら、描かずに -1
static int DrawExtendRegionF(float x1f, float y1f, float x2f, float y2f, int GrHandle, int TransFlag, const SrcRect* pSrc)
{
	// pSrc がある( Rect 系 )ときは、本家が作る「切り取った画像」に当たり、その大きさと中心で描く
	// ハンドルの検索は、1回だけにする
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	if ((int)x1f == (int)x2f || (int)y1f == (int)y2f) return -1;
	return DrawGraphInternalFH(pHandle, x1f, y1f, x2f - x1f, y2f - y1f, GrHandle, TransFlag,
		false, false, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, pSrc);
}

// 回転描画( 回転の中心 = 画像の中心 )。DrawRotaGraph、DrawRotaGraphFast 系
//   本家：拡大率が 0 なら、描かずに -1
static int DrawRotaPlainF(float xf, float yf, double ExRate, double Angle, int GrHandle, int TransFlag,
	int ReverseXFlag, int ReverseYFlag, const SrcRect* pSrc)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	if (ExRate == 0.0) return -1;
	const float w = pSrc ? (float)pSrc->Width : GraphicHandle_GetWidthF(*pHandle);
	const float h = pSrc ? (float)pSrc->Height : GraphicHandle_GetHeightF(*pHandle);
	return DrawGraphInternalFH(pHandle, xf, yf, (float)w, (float)h, GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0, w * 0.5f, h * 0.5f, (float)ExRate, (float)ExRate, (float)Angle, pSrc);
}

// 回転描画( 回転の中心 (cxf,cyf) と、縦横別の拡大率を指定 )。DrawRotaGraph2、3 と、その高速版、float 版
//   本家の分け方：角度 0 は、拡大率 1 なら反転描画、そうでなければ拡大描画( ここで、座標が同じなら -1 )
//                 角度 0 以外は、回転して描く( 拡大率が 0 でも -1 にならず、何も描かない )
static int DrawRotaBaseF(float xf, float yf, float cxf, float cyf, double exX, double exY, double angle,
	int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag, const SrcRect* pSrc)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const float w = pSrc ? (float)pSrc->Width : GraphicHandle_GetWidthF(*pHandle);
	const float h = pSrc ? (float)pSrc->Height : GraphicHandle_GetHeightF(*pHandle);
	const bool flipX = ReverseXFlag != 0, flipY = ReverseYFlag != 0;

	if (angle == 0.0)
	{
		if (exX == 1.0 && exY == 1.0)
		{
			return DrawGraphInternalFH(pHandle, xf - cxf, yf - cyf, (float)w, (float)h, GrHandle, TransFlag,
				flipX, flipY, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, pSrc);
		}
		float x1 = xf - cxf * (float)exX;
		float y1 = yf - cyf * (float)exY;
		float x2 = x1 + w * (float)exX;
		float y2 = y1 + h * (float)exY;
		if (flipX) std::swap(x1, x2);
		if (flipY) std::swap(y1, y2);
		return DrawExtendRegionF(x1, y1, x2, y2, GrHandle, TransFlag, pSrc);
	}
	return DrawGraphInternalFH(pHandle, xf, yf, (float)w, (float)h, GrHandle, TransFlag,
		flipX, flipY, cxf, cyf, (float)exX, (float)exY, (float)angle, pSrc);
}

// Rect 系の切り取り( 本家の DerivationGraph と同じ )
//   戻り値  -1：大きさが 0 以下  0：切り取れない( 描かない )  1：切り取れた( 画像からはみ出す分は、切り詰める )
static int RectRegion(int GraphHandle, int SrcX, int SrcY, int Width, int Height, SrcRect* pOut)
{
	if (Width <= 0 || Height <= 0) return -1;
	const GraphicHandleData* pHandle = GraphicImage_Find(GraphHandle);
	if (pHandle == nullptr) return 0;
	if (SrcX < 0 || SrcY < 0 || SrcX >= pHandle->Width || SrcY >= pHandle->Height) return 0;
	if (SrcX + Width > pHandle->Width) Width = pHandle->Width - SrcX;
	if (SrcY + Height > pHandle->Height) Height = pHandle->Height - SrcY;
	pOut->X = SrcX; pOut->Y = SrcY; pOut->Width = Width; pOut->Height = Height;
	return 1;
}

// Rect 系の回転描画：大きさが不正なら -1。それ以外は、描けても描けなくても 0( 本家と同じ )
static int RectRotaPlainF(float x, float y, int SrcX, int SrcY, int Width, int Height, double ExtRate, double Angle,
	int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	SrcRect r;
	const int s = RectRegion(GraphHandle, SrcX, SrcY, Width, Height, &r);
	if (s < 0) return -1;
	if (s > 0) DrawRotaPlainF(x, y, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag, &r);
	return 0;
}

static int RectRotaBaseF(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf,
	double ExtRateX, double ExtRateY, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	SrcRect r;
	const int s = RectRegion(GraphHandle, SrcX, SrcY, Width, Height, &r);
	if (s < 0) return -1;
	if (s > 0) DrawRotaBaseF(x, y, cxf, cyf, ExtRateX, ExtRateY, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag, &r);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像の等倍描画
// ------------------------------------------------------------------------------------------------
int DrawGraph(int x, int y, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternalFH(pHandle, (float)x, (float)y, GraphicHandle_GetWidthF(handle), GraphicHandle_GetHeightF(handle), GrHandle, TransFlag);
}

// 画像の等倍描画( 座標指定が float 版 )
int DrawGraphF(float xf, float yf, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternalFH(pHandle, xf, yf, GraphicHandle_GetWidthF(handle), GraphicHandle_GetHeightF(handle), GrHandle, TransFlag);
}

// ------------------------------------------------------------------------------------------------
// 画像の拡大縮小描画
// ------------------------------------------------------------------------------------------------
int DrawExtendGraph(int x1, int y1, int x2, int y2, int GrHandle, int TransFlag)
{
	// (x1,y1)-(x2,y2)の矩形に収まるように描画( 横か縦が同じなら、描かずに -1 )
	return DrawExtendRegionF((float)x1, (float)y1, (float)x2, (float)y2, GrHandle, TransFlag, nullptr);
}

// ------------------------------------------------------------------------------------------------
// 左右反転描画
// ------------------------------------------------------------------------------------------------
int DrawTurnGraph(int x, int y, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag, /*flipX=*/true, /*flipY=*/false);
}

// ------------------------------------------------------------------------------------------------
// 反転描画(左右・上下を個別指定)
// ------------------------------------------------------------------------------------------------
int DrawReverseGraph(int x, int y, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	const GraphicHandleData& handle = *pHandle;
	return DrawGraphInternal(x, y, handle.Width, handle.Height, GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0);
}

// ------------------------------------------------------------------------------------------------
// 回転描画(回転中心=画像の中心)
// ------------------------------------------------------------------------------------------------
int DrawRotaGraph(int x, int y, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaPlainF((float)x, (float)y, ExRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

// ------------------------------------------------------------------------------------------------
// 回転描画(回転中心を指定)
// ------------------------------------------------------------------------------------------------
int DrawRotaGraph2(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF((float)x, (float)y, (float)cx, (float)cy, ExtRate, ExtRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

// ------------------------------------------------------------------------------------------------
// 回転描画(回転中心を指定、縦横の拡大率を別々に指定)
// ------------------------------------------------------------------------------------------------
int DrawRotaGraph3(int x, int y, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF((float)x, (float)y, (float)cx, (float)cy, ExtRateX, ExtRateY, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

// ------------------------------------------------------------------------------------------------
// 画像の指定矩形部分のみを描画
// ------------------------------------------------------------------------------------------------
// 2D の変換行列があるときの Rect 系：本家の DerivationGraph と同じ判定と丸めで、切り出す範囲を作る( 範囲外なら false )
// MakeScreen の画面は DerivationGraph できないので、ハンドルを作らずに、範囲を指定して直接描く
static bool Rect2DRegion(const GraphicHandleData& handle, int SrcX, int SrcY, int Width, int Height, SrcRectF* pOut)
{
	const float widthF = GraphicHandle_GetWidthF(handle);
	const float heightF = GraphicHandle_GetHeightF(handle);
	if (SrcX < 0 || SrcY < 0 || SrcX >= handle.Width || SrcY >= handle.Height) return false;
	if ((float)SrcX >= widthF || (float)SrcY >= heightF) return false;
	pOut->X = (float)SrcX;
	pOut->Y = (float)SrcY;
	pOut->Width = (std::min)((float)Width, widthF - (float)SrcX);
	pOut->Height = (std::min)((float)Height, heightF - (float)SrcY);
	return true;
}

static int DrawRectGraphInternalF(float DestX, float DestY, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	if (Width <= 0 || Height <= 0) return -1;

	GraphicHandleData* pHandle = GraphicImage_Find(GraphHandle);
	if (pHandle == nullptr) return -1;
	const int imageWidth = pHandle->Width;
	const int imageHeight = pHandle->Height;

	// 画像からはみ出した部分は描かない( 4辺それぞれの、はみ出した量 )
	const int clipLeft = SrcX < 0 ? -SrcX : 0;
	const int clipTop = SrcY < 0 ? -SrcY : 0;
	const int clipRight = SrcX + Width > imageWidth ? SrcX + Width - imageWidth : 0;
	const int clipBottom = SrcY + Height > imageHeight ? SrcY + Height - imageHeight : 0;

	const int drawWidth = Width - clipLeft - clipRight;
	const int drawHeight = Height - clipTop - clipBottom;
	// 画像と重ならないので、何も描かない
	if (drawWidth <= 0 || drawHeight <= 0) return 0;

	const bool flipX = ReverseXFlag != 0;
	const bool flipY = ReverseYFlag != 0;

	const SrcRect src = { SrcX + clipLeft, SrcY + clipTop, drawWidth, drawHeight };

	// 反転する場合は、描かれない側も反転する
	const float destX = DestX + (float)(flipX ? clipRight : clipLeft);
	const float destY = DestY + (float)(flipY ? clipBottom : clipTop);

	return DrawGraphInternalF(destX, destY, (float)drawWidth, (float)drawHeight, GraphHandle, TransFlag,
		flipX, flipY, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, &src);
}

int DrawRectGraph(int DestX, int DestY, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	// 2D の変換行列があるときは、本家と同じく、切り出した範囲を 1 つの画像として描く
	MATRIX matrix2D;
	if (Camera_Get2DMatrix(&matrix2D))
	{
		const GraphicHandleData* pHandle = GraphicImage_Find(GraphHandle);
		if (Width <= 0 || Height <= 0 || pHandle == nullptr) return -1;
		SrcRectF r;
		if (Rect2DRegion(*pHandle, SrcX, SrcY, Width, Height, &r))
		{
			DrawGraphInternalF((float)DestX, (float)DestY, r.Width, r.Height, GraphHandle, TransFlag,
				ReverseXFlag != 0, ReverseYFlag != 0, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, nullptr, &r);
		}
		return 0;
	}
	return DrawRectGraphInternalF((float)DestX, (float)DestY, SrcX, SrcY, Width, Height, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

// 画像の指定矩形部分のみを描画( 座標指定が float 版 )
int DrawRectGraphF(float DestX, float DestY, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRectGraphInternalF(DestX, DestY, SrcX, SrcY, Width, Height, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}


// ------------------------------------------------------------------------------------------------
// 画像の自由変形描画( 本体は、このファイルの下の GraphicImage_DrawModi )
// ------------------------------------------------------------------------------------------------
int DrawModiGraph(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int GrHandle, int TransFlag)
{
	return GraphicImage_DrawModi((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, GrHandle, TransFlag, nullptr);
}

int DrawModiGraphF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag)
{
	return GraphicImage_DrawModi(x1, y1, x2, y2, x3, y3, x4, y4, GrHandle, TransFlag, nullptr);
}

// ブレンド画像の設定を一時的に変えて、描いたあとに元へ戻す
int DrawBlendGraph(int x, int y, int GrHandle, int TransFlag, int BlendGraph, int BorderParam, int BorderRange)
{
	BlendGraphSetting prev;
	DrawSetting_GetBlendGraphRaw(&prev);
	if (SetBlendGraph(BlendGraph, BorderParam, BorderRange) < 0) return -1;
	const int result = DrawGraph(x, y, GrHandle, TransFlag);
	DrawSetting_SetBlendGraphRaw(prev);
	return result;
}

// ブレンド画像と合成して、画像を等倍描画する( 座標指定が float 版 )
int DrawBlendGraphF(float x, float y, int GrHandle, int TransFlag, int BlendGraph, int BorderParam, int BorderRange)
{
	BlendGraphSetting prev;
	DrawSetting_GetBlendGraphRaw(&prev);
	if (SetBlendGraph(BlendGraph, BorderParam, BorderRange) < 0) return -1;
	const int result = DrawGraphF(x, y, GrHandle, TransFlag);
	DrawSetting_SetBlendGraphRaw(prev);
	return result;
}

// ブレンド画像の起点座標( bx, by )付き
int DrawBlendGraphPos(int x, int y, int GrHandle, int TransFlag, int bx, int by, int BlendGraph, int BorderParam, int BorderRange)
{
	BlendGraphSetting prev;
	DrawSetting_GetBlendGraphRaw(&prev);
	if (SetBlendGraph(BlendGraph, BorderParam, BorderRange) < 0) return -1;
	SetBlendGraphPosition(bx, by);
	const int result = DrawGraph(x, y, GrHandle, TransFlag);
	DrawSetting_SetBlendGraphRaw(prev);
	return result;
}

// ------------------------------------------------------------------------------------------------
// 画像の自由変形描画の本体( 頂点は、左上、右上、右下、左下の順 )
// ------------------------------------------------------------------------------------------------
int GraphicImage_DrawModi(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int GrHandle, int TransFlag, const int* SrcRect)
{
	// 向かい合う辺が、どちらも 1px 未満の差で平行( 平行四辺形 )なら、三角形2枚で描く。
	// それ以外は、7x7 マスの格子に分けて描く( 本家の 8x8 頂点の格子と同じ )。
	// SrcRect が NULL なら画像全体。あれば { SrcX, SrcY, Width, Height }( 画像の中の矩形 )だけを、4 つの頂点へ貼る。
	// 矩形が画像からはみ出すときは、はみ出す分を切り、頂点も、切った分に合わせて( 四角形の中で比例して )寄せる。
	// 矩形の幅か高さが 0 以下、画像と重ならない：-1
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;

	const GraphicHandleData& handle = *pHandle;

	// 画像の中の矩形( 派生ハンドルの中での位置 )
	int rectX = 0, rectY = 0, rectW = handle.Width, rectH = handle.Height;
	if (SrcRect != nullptr)
	{
		if (SrcRect[2] <= 0 || SrcRect[3] <= 0) return -1;

		const int left = SrcRect[0], top = SrcRect[1];
		const int right = SrcRect[0] + SrcRect[2], bottom = SrcRect[1] + SrcRect[3];
		const int clipLeft = (std::max)(left, 0), clipTop = (std::max)(top, 0);
		const int clipRight = (std::min)(right, handle.Width), clipBottom = (std::min)(bottom, handle.Height);
		if (clipLeft >= clipRight || clipTop >= clipBottom) return -1;

		if (clipLeft != left || clipTop != top || clipRight != right || clipBottom != bottom)
		{
			// 切った分だけ、頂点を寄せる( 四角形の中の、( u, v ) の位置。u、v は 0〜1 )
			const float ox[4] = { x1, x2, x3, x4 };
			const float oy[4] = { y1, y2, y3, y4 };
			const float u0 = (float)(clipLeft - left) / (float)SrcRect[2];
			const float u1 = (float)(clipRight - left) / (float)SrcRect[2];
			const float v0 = (float)(clipTop - top) / (float)SrcRect[3];
			const float v1 = (float)(clipBottom - top) / (float)SrcRect[3];
			auto point = [&](float u, float v, float* px, float* py)
			{
				*px = (1.0f - v) * ((1.0f - u) * ox[0] + u * ox[1]) + v * ((1.0f - u) * ox[3] + u * ox[2]);
				*py = (1.0f - v) * ((1.0f - u) * oy[0] + u * oy[1]) + v * ((1.0f - u) * oy[3] + u * oy[2]);
			};
			point(u0, v0, &x1, &y1);
			point(u1, v0, &x2, &y2);
			point(u1, v1, &x3, &y3);
			point(u0, v1, &x4, &y4);
		}
		rectX = clipLeft;
		rectY = clipTop;
		rectW = clipRight - clipLeft;
		rectH = clipBottom - clipTop;
	}

	// MakeScreenの画面をここで使う場合、まだ描画対象状態のままなら画像として読める状態に戻す
	GraphicImage_TransitionScreenToShaderResource(GrHandle);

	const float globalAlpha = DrawSetting_GetBlendAlpha();

	// テクスチャ内の矩形( 派生ハンドルは、元のテクスチャの一部だけを指している )
	const int texWidth = handle.TexWidth != 0 ? handle.TexWidth : handle.Width;
	const int texHeight = handle.TexHeight != 0 ? handle.TexHeight : handle.Height;
	// 画像全体を貼るときは、float で切り出した派生ハンドルの float の大きさを使う
	const float uvW = SrcRect == nullptr ? GraphicHandle_GetWidthF(handle) : (float)rectW;
	const float uvH = SrcRect == nullptr ? GraphicHandle_GetHeightF(handle) : (float)rectH;
	const float uvRect[4] = { (GraphicHandle_GetSrcXF(handle) + rectX) / texWidth, (GraphicHandle_GetSrcYF(handle) + rectY) / texHeight,
		uvW / texWidth, uvH / texHeight };

	// 平行四辺形か( 上辺と下辺、左辺と右辺が、それぞれ 1px 未満の差で平行 )
	const bool parallelogram =
		std::fabs((x2 - x1) - (x3 - x4)) < 1.0f && std::fabs((y2 - y1) - (y3 - y4)) < 1.0f &&
		std::fabs((x4 - x1) - (x3 - x2)) < 1.0f && std::fabs((y4 - y1) - (y3 - y2)) < 1.0f;

	const float xy[8] = { x1, y1, x2, y2, x3, y3, x4, y4 };
	Graphic_PushImageModi(handle.Texture.Get(), handle.SrvGpuHandle, TransFlag != 0, globalAlpha, xy, parallelogram ? 1 : 7, uvRect);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像の指定矩形部分のみを自由変形描画
// ------------------------------------------------------------------------------------------------
int DrawRectModiGraphF(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag)
{
	const int srcRect[4] = { SrcX, SrcY, Width, Height };
	return GraphicImage_DrawModi(x1, y1, x2, y2, x3, y3, x4, y4, GraphHandle, TransFlag, srcRect);
}

int DrawRectModiGraph(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int SrcX, int SrcY, int Width, int Height, int GraphHandle, int TransFlag)
{
	const int srcRect[4] = { SrcX, SrcY, Width, Height };
	return GraphicImage_DrawModi((float)x1, (float)y1, (float)x2, (float)y2, (float)x3, (float)y3, (float)x4, (float)y4, GraphHandle, TransFlag, srcRect);
}

// ------------------------------------------------------------------------------------------------
// チップを並べたマップの描画
// ------------------------------------------------------------------------------------------------
int DrawChipMap(int Sx, int Sy, int XNum, int YNum, const int* MapData, int ChipTypeNum, int MapDataPitch, const int* ChipGrHandle, int TransFlag)
{
	// チップの大きさは、ChipGrHandle[ 0 ] の画像の大きさ。MapData が -1 のマスは描かない。ChipTypeNum は使わない( 本家と同じ )
	// 途中のチップの画像が無効なら、そこで -1 を返す( それまでに描いた分は残る )
	(void)ChipTypeNum;
	if (ChipGrHandle == nullptr || MapData == nullptr) return -1;
	const GraphicHandleData* pFirst = GraphicImage_Find(ChipGrHandle[0]);
	if (pFirst == nullptr) return -1;
	const int width = pFirst->Width, height = pFirst->Height;

	const int* mp = MapData;
	int y = Sy;
	for (int i = 0; i < YNum; i++, y += height)
	{
		int x = Sx;
		for (int j = 0; j < XNum; j++, x += width, mp++)
		{
			if (*mp == -1) continue;
			if (GraphicImage_Find(ChipGrHandle[*mp]) == nullptr) return -1;
			DrawGraph(x, y, ChipGrHandle[*mp], TransFlag);
		}
		mp += MapDataPitch - XNum;
	}
	return 0;
}

// マップ全体の一部( MapDrawPointX, MapDrawPointY から MapDrawWidth x MapDrawHeight 個 )を、画面の ( ScreenX, ScreenY ) へ描く
//   マップからはみ出す分は削る。MapDrawPoint が負のときは、その分だけ画面の位置をずらす( 本家と同じく、ScreenX、ScreenY は上書きされる )
int DrawChipMap2(int MapWidth, int MapHeight, const int* MapData, int ChipTypeNum, const int* ChipGrHandle, int TransFlag, int MapDrawPointX, int MapDrawPointY, int MapDrawWidth, int MapDrawHeight, int ScreenX, int ScreenY)
{
	if (ChipGrHandle == nullptr) return -1;
	int width = 0, height = 0;
	GetGraphSize(ChipGrHandle[0], &width, &height);

	if (MapDrawPointX + MapDrawWidth > MapWidth)
		MapDrawWidth -= (MapDrawPointX + MapDrawWidth) - MapWidth;
	if (MapDrawPointY + MapDrawHeight > MapHeight)
		MapDrawHeight -= (MapDrawPointY + MapDrawHeight) - MapHeight;

	if (MapDrawPointX < 0)
	{
		ScreenX = -MapDrawPointX * width;
		MapDrawWidth += MapDrawPointX;
		MapDrawPointX = 0;
	}
	if (MapDrawPointY < 0)
	{
		ScreenY = -MapDrawPointY * height;
		MapDrawHeight += MapDrawPointY;
		MapDrawPointY = 0;
	}

	return DrawChipMap(ScreenX, ScreenY, MapDrawWidth, MapDrawHeight,
		MapData + MapDrawPointX + MapDrawPointY * MapWidth, ChipTypeNum, MapWidth, ChipGrHandle, TransFlag);
}

// 本家の DrawChipMap( MapWidth 版 )は、DrawChipMap2 を呼ぶだけ
int DrawChipMap(int MapWidth, int MapHeight, const int* MapData, int ChipTypeNum, const int* ChipGrHandle, int TransFlag, int MapDrawPointX, int MapDrawPointY, int MapDrawWidth, int MapDrawHeight, int ScreenX, int ScreenY)
{
	return DrawChipMap2(MapWidth, MapHeight, MapData, ChipTypeNum, ChipGrHandle, TransFlag, MapDrawPointX, MapDrawPointY, MapDrawWidth, MapDrawHeight, ScreenX, ScreenY);
}

// 描画範囲を元に戻す( full：描画先全体のままだった )
static void ImageRestoreDrawArea(bool full, const RECT& backup)
{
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

// ------------------------------------------------------------------------------------------------
// 画像をタイル状に描画
// ------------------------------------------------------------------------------------------------
int DrawTile(int x1, int y1, int x2, int y2, int Tx, int Ty, double ExtRate, double Angle, int GrHandle, int TransFlag)
{
	// 描画範囲を (x1,y1)-(x2,y2) に絞って( 元の描画範囲とは重ねない。本家と同じ )、
	// 範囲の中心を軸に回した格子( Num x Num 枚 )を、DrawModiGraphF で並べる。本家の計算をそのまま使う
	// ( 横に進む量の縦成分に、画像の高さを使うのも、ExtRate が 0 以下のとき、進む量には補正前の値を使うのも、本家のまま )
	const GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	if (x1 == x2 || y1 == y2) return 0;
	const int imgW = pHandle->Width, imgH = pHandle->Height;
	if (imgW <= 0 || imgH <= 0) return -1;

	const float fExtRate = (float)ExtRate;
	const float fAngle = (float)Angle;
	const float piF = 3.14159265358979f;

	if (ExtRate <= 0.0) ExtRate = 0.0001;
	int temp;
	if (x1 > x2) { temp = x2; x2 = x1; x1 = temp; }
	if (y1 > y2) { temp = y2; y2 = y1; y1 = temp; }
	Tx %= imgW;
	Ty %= imgH;

	// 進む値
	const float sinA = std::sin(fAngle), cosA = std::cos(fAngle);
	const float xAddX = imgW * cosA * fExtRate;
	const float xAddY = imgH * sinA * fExtRate;
	const float sinB = std::sin(fAngle + piF / 2.0f), cosB = std::cos(fAngle + piF / 2.0f);
	const float yAddX = imgW * cosB * fExtRate;
	const float yAddY = imgH * sinB * fExtRate;

	// 描画幅、最大長、描画個数( 縦横とも Num 枚。奇数にする )
	const float width = (float)(x2 - x1);
	const float height = (float)(y2 - y1);
	const double maxLength = std::sqrt(width * width + height * height);
	int num;
	{
		const int k = imgW > imgH ? imgH : imgW;
		num = (int)(maxLength / (k * ExtRate) + 2);
		if (num % 2 == 0) num++;
	}

	// 描画中心点
	const float cenX = x1 + width / 2;
	const float cenY = y1 + height / 2;

	// 描画範囲を絞る
	RECT backup = { 0, 0, 0, 0 };
	const bool full = !DrawSetting_GetDrawArea(&backup);
	SetDrawArea(x1, y1, x2, y2);

	// 描画開始座標( 中心から、回転させる )
	float baseX = (float)(-Tx - (num * imgW) / 2) * fExtRate;
	float baseY = (float)(-Ty - (num * imgH) / 2) * fExtRate;
	const float f = baseX * cosA - baseY * sinA;
	baseY = baseX * sinA + baseY * cosA + cenY;
	baseX = f + cenX;

	for (int i = 0; i < num; i++, baseX += yAddX, baseY += yAddY)
	{
		float x = baseX, y = baseY;
		for (int j = 0; j < num; j++, x += xAddX, y += xAddY)
		{
			// 頂点は、左上、右上、右下、左下の順
			DrawModiGraphF(
				x, y,
				x + xAddX, y + xAddY,
				x + xAddX + yAddX, y + xAddY + yAddY,
				x + yAddX, y + yAddY,
				GrHandle, TransFlag);
		}
	}

	// 描画範囲を戻す
	ImageRestoreDrawArea(full, backup);
	return 0;
}


// ================================================================================================
// 画像描画の続き：float 版、高速版( Fast )、矩形指定版( Rect )
// ================================================================================================

// ---- 拡大・反転 ----
int DrawExtendGraphF(float x1f, float y1f, float x2f, float y2f, int GrHandle, int TransFlag)
{
	// Fast 系：本家は、座標計算を簡略にした版。こちらは、描き方が同じなので、通常版と同じ処理を使う
	// Rect 系：本家は、切り取った画像を作って描く。切り取れない( 範囲が画像の外、画像なし )ときも、戻り値は 0
	return DrawExtendRegionF(x1f, y1f, x2f, y2f, GrHandle, TransFlag, nullptr);
}

int DrawTurnGraphF(float xf, float yf, int GrHandle, int TransFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	return DrawGraphInternalF(xf, yf, GraphicHandle_GetWidthF(*pHandle), GraphicHandle_GetHeightF(*pHandle), GrHandle, TransFlag, /*flipX=*/true, /*flipY=*/false);
}

int DrawReverseGraphF(float xf, float yf, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	GraphicHandleData* pHandle = GraphicImage_Find(GrHandle);
	if (pHandle == nullptr) return -1;
	return DrawGraphInternalF(xf, yf, GraphicHandle_GetWidthF(*pHandle), GraphicHandle_GetHeightF(*pHandle), GrHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0);
}

// ---- 回転( 通常版の float 版 ) ----
int DrawRotaGraphF(float xf, float yf, double ExRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaPlainF(xf, yf, ExRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraph2F(float xf, float yf, float cxf, float cyf, double ExtRate, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF(xf, yf, cxf, cyf, ExtRate, ExtRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraph3F(float xf, float yf, float cxf, float cyf, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF(xf, yf, cxf, cyf, ExtRateX, ExtRateY, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

// ---- 回転( 高速版 ) ----
int DrawRotaGraphFast(int x, int y, float ExRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaPlainF((float)x, (float)y, ExRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraphFast2(int x, int y, int cx, int cy, float ExtRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF((float)x, (float)y, (float)cx, (float)cy, ExtRate, ExtRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraphFast3(int x, int y, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF((float)x, (float)y, (float)cx, (float)cy, ExtRateX, ExtRateY, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraphFastF(float xf, float yf, float ExRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaPlainF(xf, yf, ExRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraphFast2F(float xf, float yf, float cxf, float cyf, float ExtRate, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF(xf, yf, cxf, cyf, ExtRate, ExtRate, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

int DrawRotaGraphFast3F(float xf, float yf, float cxf, float cyf, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return DrawRotaBaseF(xf, yf, cxf, cyf, ExtRateX, ExtRateY, Angle, GrHandle, TransFlag, ReverseXFlag, ReverseYFlag, nullptr);
}

// ---- 矩形指定：拡大 ----
// 整数版：画像全体を拡大して、描画範囲を転送先の矩形に絞ることで、( SrcX, SrcY ) から SrcWidth x SrcHeight の部分が、転送先の矩形に収まるようにする
//   画像からはみ出す範囲を指定しても、切り詰めない( はみ出した分は、何も描かれない )。本家と同じ
int DrawRectExtendGraph(int DestX1, int DestY1, int DestX2, int DestY2, int SrcX, int SrcY, int SrcWidth, int SrcHeight, int GraphHandle, int TransFlag)
{
	if (SrcWidth <= 0 || SrcHeight <= 0) return -1;
	const GraphicHandleData* pHandle = GraphicImage_Find(GraphHandle);
	if (pHandle == nullptr) return -1;

	// 2D の変換行列があるときは、本家と同じく、切り出した範囲を 1 つの画像として拡大描画する
	MATRIX matrix2D;
	if (Camera_Get2DMatrix(&matrix2D))
	{
		SrcRectF r;
		if (DestX1 != DestX2 && DestY1 != DestY2 && Rect2DRegion(*pHandle, SrcX, SrcY, SrcWidth, SrcHeight, &r))
		{
			DrawGraphInternalF((float)DestX1, (float)DestY1, (float)(DestX2 - DestX1), (float)(DestY2 - DestY1), GraphHandle, TransFlag,
				false, false, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, nullptr, &r);
		}
		return 0;
	}

	// 反転の判定
	bool revX = false, revY = false;
	if (DestX2 < DestX1) { revX = true; std::swap(DestX1, DestX2); }
	if (DestY2 < DestY1) { revY = true; std::swap(DestY1, DestY2); }

	// 画像全体を拡大したときの矩形
	const double exX = (double)(DestX2 - DestX1) / SrcWidth;
	const double exY = (double)(DestY2 - DestY1) / SrcHeight;
	int x1, x2, y1, y2;
	if (revX)
	{
		x1 = DestX2 + (int)(SrcX * exX);
		x2 = DestX2 - (int)((pHandle->Width - SrcX) * exX);
	}
	else
	{
		x1 = DestX1 - (int)(SrcX * exX);
		x2 = DestX1 + (int)((pHandle->Width - SrcX) * exX);
	}
	if (revY)
	{
		y1 = DestY2 + (int)(SrcY * exY);
		y2 = DestY2 - (int)((pHandle->Height - SrcY) * exY);
	}
	else
	{
		y1 = DestY1 - (int)(SrcY * exY);
		y2 = DestY1 + (int)((pHandle->Height - SrcY) * exY);
	}

	// 描画範囲を、転送先の矩形に絞る( 元の描画範囲と重なる部分だけ )
	RECT backup = { 0, 0, 0, 0 };
	const bool full = !DrawSetting_GetDrawArea(&backup);
	int left = DestX1, top = DestY1, right = DestX2, bottom = DestY2;
	if (!full)
	{
		left = (std::max)(left, (int)backup.left);
		top = (std::max)(top, (int)backup.top);
		right = (std::min)(right, (int)backup.right);
		bottom = (std::min)(bottom, (int)backup.bottom);
	}
	// 描ける範囲が無い
	if (left >= right || top >= bottom) return 0;

	SetDrawArea(left, top, right, bottom);
	const int result = DrawExtendGraph(x1, y1, x2, y2, GraphHandle, TransFlag);
	ImageRestoreDrawArea(full, backup);
	return result;
}

// float 版：本家は、切り取った画像を拡大描画する( 画像からはみ出す分は切り詰める )。戻り値は、大きさが不正なときだけ -1
int DrawRectExtendGraphF(float DestX1, float DestY1, float DestX2, float DestY2, int SrcX, int SrcY, int SrcWidth, int SrcHeight, int GraphHandle, int TransFlag)
{
	SrcRect r;
	const int s = RectRegion(GraphHandle, SrcX, SrcY, SrcWidth, SrcHeight, &r);
	if (s < 0) return -1;
	if (s > 0) DrawExtendRegionF(DestX1, DestY1, DestX2, DestY2, GraphHandle, TransFlag, &r);
	return 0;
}

// 切り出す矩形も float で指定する版：画像からはみ出しても、切り詰めない。戻り値は、画像が無いときだけ -1
int DrawRectExtendGraphF2(float DestX1, float DestY1, float DestX2, float DestY2, float SrcX, float SrcY, float SrcWidth, float SrcHeight, int GraphHandle, int TransFlag)
{
	if (GraphicImage_Find(GraphHandle) == nullptr) return -1;
	const SrcRectF src = { SrcX, SrcY, SrcWidth, SrcHeight };
	DrawGraphInternalF(DestX1, DestY1, DestX2 - DestX1, DestY2 - DestY1, GraphHandle, TransFlag,
		false, false, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, nullptr, &src);
	return 0;
}

// ---- 矩形指定：等倍 ----
// 切り出す矩形も float で指定する版( 画像からはみ出しても、切り詰めない )
int DrawRectGraphF2(float DestX, float DestY, float SrcX, float SrcY, float SrcWidth, float SrcHeight, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	if (GraphicImage_Find(GraphHandle) == nullptr) return -1;
	const SrcRectF src = { SrcX, SrcY, SrcWidth, SrcHeight };
	DrawGraphInternalF(DestX, DestY, SrcWidth, SrcHeight, GraphHandle, TransFlag,
		ReverseXFlag != 0, ReverseYFlag != 0, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, nullptr, &src);
	return 0;
}

// ---- 矩形指定：回転 ----
int DrawRectRotaGraph(int x, int y, int SrcX, int SrcY, int Width, int Height, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaPlainF((float)x, (float)y, SrcX, SrcY, Width, Height, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraph2(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF((float)x, (float)y, SrcX, SrcY, Width, Height, (float)cx, (float)cy, ExtRate, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraph3(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF((float)x, (float)y, SrcX, SrcY, Width, Height, (float)cx, (float)cy, ExtRateX, ExtRateY, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphF(float x, float y, int SrcX, int SrcY, int Width, int Height, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaPlainF(x, y, SrcX, SrcY, Width, Height, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraph2F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, double ExtRate, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF(x, y, SrcX, SrcY, Width, Height, cxf, cyf, ExtRate, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraph3F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, double ExtRateX, double ExtRateY, double Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF(x, y, SrcX, SrcY, Width, Height, cxf, cyf, ExtRateX, ExtRateY, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

// ---- 矩形指定：回転( 高速版 ) ----
int DrawRectRotaGraphFast(int x, int y, int SrcX, int SrcY, int Width, int Height, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaPlainF((float)x, (float)y, SrcX, SrcY, Width, Height, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphFast2(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF((float)x, (float)y, SrcX, SrcY, Width, Height, (float)cx, (float)cy, ExtRate, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphFast3(int x, int y, int SrcX, int SrcY, int Width, int Height, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF((float)x, (float)y, SrcX, SrcY, Width, Height, (float)cx, (float)cy, ExtRateX, ExtRateY, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphFastF(float x, float y, int SrcX, int SrcY, int Width, int Height, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaPlainF(x, y, SrcX, SrcY, Width, Height, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphFast2F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, float ExtRate, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF(x, y, SrcX, SrcY, Width, Height, cxf, cyf, ExtRate, ExtRate, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}

int DrawRectRotaGraphFast3F(float x, float y, int SrcX, int SrcY, int Width, int Height, float cxf, float cyf, float ExtRateX, float ExtRateY, float Angle, int GraphHandle, int TransFlag, int ReverseXFlag, int ReverseYFlag)
{
	return RectRotaBaseF(x, y, SrcX, SrcY, Width, Height, cxf, cyf, ExtRateX, ExtRateY, Angle, GraphHandle, TransFlag, ReverseXFlag, ReverseYFlag);
}










