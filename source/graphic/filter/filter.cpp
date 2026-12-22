#include <cstdarg>
#include <cmath>
#include <cstring>
#include "filter.h"
#include "filter_internal.h"
#include "../image/image.h"
#include "../image/image_internal.h"
#include "../screen/screen_internal.h"
#include "../draw_setting/draw_setting.h"

// ------------------------------------------------------------------------------------------------
// 設定( SetGraphFilterBltBlendMode、SetGraphBlendScalingFilterMode )
// ------------------------------------------------------------------------------------------------
static int g_BltBlendMode = DX_BLENDMODE_NOBLEND;
static int g_BlendScalingBilinear = TRUE;

int SetGraphFilterBltBlendMode(int BlendMode)
{
	if (BlendMode != DX_BLENDMODE_ALPHA && BlendMode != DX_BLENDMODE_NOBLEND) return -1;
	g_BltBlendMode = BlendMode;
	return 0;
}

int SetGraphBlendScalingFilterMode(int IsBilinearFilter)
{
	g_BlendScalingBilinear = IsBilinearFilter ? TRUE : FALSE;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 画像の大きさや、テクスチャ内の位置
// ------------------------------------------------------------------------------------------------
static int TexWidthOf(const GraphicHandleData& h) { return h.TexWidth != 0 ? h.TexWidth : h.Width; }
static int TexHeightOf(const GraphicHandleData& h) { return h.TexHeight != 0 ? h.TexHeight : h.Height; }

static void Transition(ID3D12Resource* pResource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
	if (before == after) return;
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = pResource;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
}

// 2つのテクスチャの状態を、1回の ResourceBarrier でまとめて切り替える( 1回ずつ張るより、GPU の待ちが少ない )
static void Transition2(ID3D12Resource* pRes0, D3D12_RESOURCE_STATES before0, D3D12_RESOURCE_STATES after0,
	ID3D12Resource* pRes1, D3D12_RESOURCE_STATES before1, D3D12_RESOURCE_STATES after1)
{
	D3D12_RESOURCE_BARRIER barriers[2] = {};
	UINT num = 0;
	ID3D12Resource* const resources[2] = { pRes0, pRes1 };
	const D3D12_RESOURCE_STATES befores[2] = { before0, before1 };
	const D3D12_RESOURCE_STATES afters[2] = { after0, after1 };
	for (int i = 0; i < 2; i++)
	{
		if (befores[i] == afters[i]) continue;
		D3D12_RESOURCE_BARRIER& barrier = barriers[num++];
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = resources[i];
		barrier.Transition.StateBefore = befores[i];
		barrier.Transition.StateAfter = afters[i];
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	}
	if (num > 0) g_pCmdList->ResourceBarrier(num, barriers);
}

// テクスチャの一部をコピーする( 状態の切り替えは済んでいること：pSrc は COPY_SOURCE、pDst は COPY_DEST )
static void CopyRegionRaw(ID3D12Resource* pSrc, int sx, int sy, int w, int h, ID3D12Resource* pDst, int dx, int dy)
{
	D3D12_TEXTURE_COPY_LOCATION src = {};
	src.pResource = pSrc;
	src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	D3D12_TEXTURE_COPY_LOCATION dst = {};
	dst.pResource = pDst;
	dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
	const D3D12_BOX box = { (UINT)sx, (UINT)sy, 0, (UINT)(sx + w), (UINT)(sy + h), 1 };
	g_pCmdList->CopyTextureRegion(&dst, (UINT)dx, (UINT)dy, 0, &src, &box);
}

// テクスチャの一部を、別のテクスチャへコピーする( 状態は、コピーのあとに元へ戻す )
static void CopyRegion(ID3D12Resource* pSrc, D3D12_RESOURCE_STATES srcState, int sx, int sy, int w, int h,
	ID3D12Resource* pDst, D3D12_RESOURCE_STATES dstState, int dx, int dy)
{
	Transition2(pSrc, srcState, D3D12_RESOURCE_STATE_COPY_SOURCE, pDst, dstState, D3D12_RESOURCE_STATE_COPY_DEST);
	CopyRegionRaw(pSrc, sx, sy, w, h, pDst, dx, dy);
	Transition2(pDst, D3D12_RESOURCE_STATE_COPY_DEST, dstState, pSrc, D3D12_RESOURCE_STATE_COPY_SOURCE, srcState);
}

// ------------------------------------------------------------------------------------------------
// 1回の処理( 画面全体を覆う三角形を、指定の範囲に描く )
// ------------------------------------------------------------------------------------------------
static void DrawPass(ID3D12PipelineState* pPso, const FilterConstants& k, D3D12_GPU_DESCRIPTOR_HANDLE srv0, D3D12_GPU_DESCRIPTOR_HANDLE srv1,
	D3D12_CPU_DESCRIPTOR_HANDLE rtv, int vpX, int vpY, int vpW, int vpH)
{
	g_pCmdList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
	const D3D12_VIEWPORT viewport = { (float)vpX, (float)vpY, (float)vpW, (float)vpH, 0.0f, 1.0f };
	const D3D12_RECT scissor = { vpX, vpY, vpX + vpW, vpY + vpH };
	g_pCmdList->RSSetViewports(1, &viewport);
	g_pCmdList->RSSetScissorRects(1, &scissor);

	g_pCmdList->SetGraphicsRootSignature(g_pFilterRootSignature.Get());
	g_pCmdList->SetPipelineState(pPso);
	g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ID3D12DescriptorHeap* heaps[] = { GraphicImage_GetSrvHeap() };
	g_pCmdList->SetDescriptorHeaps(1, heaps);
	g_pCmdList->SetGraphicsRoot32BitConstants(0, sizeof(FilterConstants) / 4, &k, 0);
	g_pCmdList->SetGraphicsRootDescriptorTable(1, srv0);
	g_pCmdList->SetGraphicsRootDescriptorTable(2, srv1);
	g_pCmdList->DrawInstanced(3, 1, 0, 0);
}

// ------------------------------------------------------------------------------------------------
// 処理の内容( 引数の解釈と、範囲の補正が終わったもの )
// ------------------------------------------------------------------------------------------------
struct FilterJob
{
	// BlendH：ブレンド画像、UV 画像、グラデーションマップ( なければ -1 )
	int SrcH, BlendH, DestH;
	// 元画像の使う範囲( 画像ハンドル内の座標 )
	int SrcX1, SrcY1, SrcX2, SrcY2;
	int BlendX1, BlendY1, BlendX2, BlendY2;
	int DestX, DestY;
	// 出力する大きさ
	int OutW, OutH;
	int Passes;
	FilterConstants K;
};

static int Execute(const FilterJob& j)
{
	GraphicHandleData* pSrc = GraphicImage_Find(j.SrcH);
	GraphicHandleData* pDest = GraphicImage_Find(j.DestH);
	GraphicHandleData* pBlend = j.BlendH >= 0 ? GraphicImage_Find(j.BlendH) : nullptr;
	if (pSrc == nullptr || pDest == nullptr || !pSrc->Texture || !pDest->Texture) return -1;
	if (j.BlendH >= 0 && (pBlend == nullptr || !pBlend->Texture)) return -1;
	// マルチサンプルの画面への出力は未対応
	if (pDest->MsTexture) return -1;

	const ScreenFormat workFormat = pDest->IsScreen ? pDest->Format : ScreenFormat_RGBA8;

	FlushCurrentBatch();
	// レベル補正は、ガンマの表( 256 x 1 の画像 )を t1 で読む( 本家と同じ )。コマンドを記録する前に用意する
	GraphicHandleData* pGamma = nullptr;
	if (GraphicFilter_IsLevelMode(j.K.Mode))
	{
		pGamma = GraphicFilter_GetGammaTable(j.K.P[0][2]);
		if (pGamma == nullptr) return -1;
	}
	const bool wasOpen = Screen_BeginCommands();

	int result = -1;
	do
	{
		// 使う画像を、読める状態にする( マルチサンプルの画面は、変換する )
		GraphicImage_TransitionScreenToShaderResource(j.SrcH);
		if (pBlend != nullptr) GraphicImage_TransitionScreenToShaderResource(j.BlendH);

		// 元と先が同じ( 時間差の元画像 )なら、元画像を読みながら先へは描けないので、作業画面を使う
		// 先が画面で、元とブレンド画像の、どれとも別のテクスチャなら、作業画面もコピーも使わず、先へ直接描く( 本家と同じ )
		// ガウスの2回目は、元画像を読まないので、先が元と同じでも、直接描ける
		const bool useAlpha = (g_BltBlendMode == DX_BLENDMODE_ALPHA) && (j.SrcH != j.DestH);
		const bool destIsOtherTexture = pDest->Texture.Get() != pSrc->Texture.Get() && (pBlend == nullptr || pDest->Texture.Get() != pBlend->Texture.Get());
		const bool direct = !useAlpha && pDest->IsScreen && (j.Passes > 1 || destIsOtherTexture);

		const int work0 = direct ? -1 : GraphicFilter_GetWorkScreen(0, j.OutW, j.OutH, workFormat);
		const int work1 = j.Passes > 1 ? GraphicFilter_GetWorkScreen(1, j.OutW, j.OutH, workFormat) : -1;
		GraphicHandleData* pWork0 = work0 >= 0 ? GraphicImage_Find(work0) : nullptr;
		GraphicHandleData* pWork1 = work1 >= 0 ? GraphicImage_Find(work1) : nullptr;
		if ((!direct && pWork0 == nullptr) || (j.Passes > 1 && pWork1 == nullptr)) break;
		ID3D12PipelineState* pPso = GraphicFilter_GetPSO(false, workFormat);
		if (pPso == nullptr) break;
		// ガウスは、専用のシェーダーを使う( 速いため )
		ID3D12PipelineState* pPassPso = pPso;
		if (j.K.Mode == DX_GRAPH_FILTER_GAUSS)
		{
			pPassPso = GraphicFilter_GetGaussPSO(workFormat, (int)j.K.P[0][0]);
			if (pPassPso == nullptr) break;
		}
		// ブレンドも、種類ごとの専用のシェーダーを使う
		else if (j.K.Mode >= 100 && j.K.Mode < 200)
		{
			pPassPso = GraphicFilter_GetBlendPSO(workFormat, j.K.Mode);
			if (pPassPso == nullptr) break;
		}
		// 単純なフィルターも、種類ごとの専用のシェーダーを使う( 共通のシェーダーは大きく、遅いため )
		else if (GraphicFilter_IsSimpleFilterMode(j.K.Mode))
		{
			pPassPso = GraphicFilter_GetSimplePSO(workFormat, j.K.Mode);
			if (pPassPso == nullptr) break;
		}

		const D3D12_GPU_DESCRIPTOR_HANDLE srvSrc = pSrc->SrvGpuHandle;
		const D3D12_GPU_DESCRIPTOR_HANDLE srvBlend = pGamma != nullptr ? pGamma->SrvGpuHandle : (pBlend != nullptr ? pBlend->SrvGpuHandle : pSrc->SrvGpuHandle);

		const int destX = pDest->SrcX + j.DestX;
		const int destY = pDest->SrcY + j.DestY;
		// ( useAlpha：元と先が同じなら、ブレンドしない( 本家と同じ ) )

		// 明るさクリップ( 塗りつぶさない )：本家は、該当する画素を描かない( clip )ので、出力先の元の絵が残る。
		// 通常のコピーなら、先に出力先を作業用の画面へコピーしておき、シェーダーが捨てる。
		// ALPHA で重ねるなら、該当する画素を透明にして、出力先が変わらないようにする( Flags の bit2 )
		const bool keepDest = (j.K.Mode == DX_GRAPH_FILTER_BRIGHT_CLIP || j.K.Mode == DX_GRAPH_FILTER_PMA_BRIGHT_CLIP) && j.K.P[0][2] < 0.5f;

		FilterConstants k = j.K;
		if (keepDest && useAlpha) k.Flags |= 4;
		k.SrcRect[0] = pSrc->SrcX + j.SrcX1; k.SrcRect[1] = pSrc->SrcY + j.SrcY1;
		k.SrcRect[2] = pSrc->SrcX + j.SrcX2; k.SrcRect[3] = pSrc->SrcY + j.SrcY2;
		k.TexSizes[0] = TexWidthOf(*pSrc); k.TexSizes[1] = TexHeightOf(*pSrc);
		if (pBlend != nullptr)
		{
			k.BlendRect[0] = pBlend->SrcX + j.BlendX1; k.BlendRect[1] = pBlend->SrcY + j.BlendY1;
			k.BlendRect[2] = pBlend->SrcX + j.BlendX2; k.BlendRect[3] = pBlend->SrcY + j.BlendY2;
			k.TexSizes[2] = TexWidthOf(*pBlend); k.TexSizes[3] = TexHeightOf(*pBlend);
		}
		k.Extra[0] = 0; k.Extra[1] = 0; k.Extra[2] = j.OutW; k.Extra[3] = j.OutH;

		// 最後の描画で読む画像
		D3D12_GPU_DESCRIPTOR_HANDLE lastSrv0 = srvSrc;
		D3D12_GPU_DESCRIPTOR_HANDLE lastSrv1 = srvBlend;

		if (j.Passes > 1)
		{
			// 1回目：元画像 → 途中の画面( 横 )
			k.PassNo = 0;
			GraphicImage_TransitionScreenToRenderTarget(work1);
			DrawPass(pPassPso, k, srvSrc, srvBlend, pWork1->ScreenRtvHandle, 0, 0, j.OutW, j.OutH);
			GraphicImage_TransitionScreenToShaderResource(work1);

			// 2回目( 最後 )：途中の画面 → 結果( 縦 )
			k.PassNo = 1;
			k.SrcRect[0] = 0; k.SrcRect[1] = 0; k.SrcRect[2] = j.OutW; k.SrcRect[3] = j.OutH;
			k.TexSizes[0] = pWork1->Width; k.TexSizes[1] = pWork1->Height;
			lastSrv0 = pWork1->SrvGpuHandle;
			lastSrv1 = pWork1->SrvGpuHandle;
		}

		if (direct)
		{
			// 先へ直接描く( 明るさクリップで塗りつぶさないときは、シェーダーが捨てるので、先の元の絵が残る )
			k.Extra[0] = destX; k.Extra[1] = destY;
			GraphicImage_TransitionScreenToRenderTarget(j.DestH);
			DrawPass(pPassPso, k, lastSrv0, lastSrv1, pDest->ScreenRtvHandle, destX, destY, j.OutW, j.OutH);
			result = 0;
			break;
		}

		// 作業画面( work0 )へ描く
		// 明るさクリップ( 塗りつぶさない )で、ALPHA ではないなら、先に出力先を作業画面へコピーしておく( シェーダーが捨てた画素に、元の絵が残る )
		if (j.Passes == 1 && keepDest && !useAlpha)
			CopyRegion(pDest->Texture.Get(), pDest->CurrentState, destX, destY, j.OutW, j.OutH, pWork0->Texture.Get(), pWork0->CurrentState, 0, 0);
		GraphicImage_TransitionScreenToRenderTarget(work0);
		DrawPass(pPassPso, k, lastSrv0, lastSrv1, pWork0->ScreenRtvHandle, 0, 0, j.OutW, j.OutH);

		// 結果を、出力先へ転送する
		if (!useAlpha)
		{
			// 作業画面は、描画先の状態から、そのままコピー元の状態へ( シェーダーで読む状態を、経由しない )。出力先の切り替えと、1回でまとめる
			// 作業画面は、コピー元の状態のまま残す( 次に使うときに、GraphicImage_TransitionScreenToRenderTarget が戻す )
			Transition2(pWork0->Texture.Get(), pWork0->CurrentState, D3D12_RESOURCE_STATE_COPY_SOURCE,
				pDest->Texture.Get(), pDest->CurrentState, D3D12_RESOURCE_STATE_COPY_DEST);
			pWork0->CurrentState = D3D12_RESOURCE_STATE_COPY_SOURCE;
			CopyRegionRaw(pWork0->Texture.Get(), 0, 0, j.OutW, j.OutH, pDest->Texture.Get(), destX, destY);
			Transition(pDest->Texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, pDest->CurrentState);
			result = 0;
			break;
		}
		GraphicImage_TransitionScreenToShaderResource(work0);

		// ALPHA：結果を、出力先に半透明で重ねる
		FilterConstants c = {};
		c.Mode = 200;
		c.TexSizes[0] = pWork0->Width; c.TexSizes[1] = pWork0->Height;
		c.SrcRect[2] = j.OutW; c.SrcRect[3] = j.OutH;
		ID3D12PipelineState* pAlphaPso = GraphicFilter_GetPSO(true, workFormat);
		if (pAlphaPso == nullptr) break;

		if (pDest->IsScreen)
		{
			// 画面なら、直接重ねる
			c.Extra[0] = destX; c.Extra[1] = destY; c.Extra[2] = j.OutW; c.Extra[3] = j.OutH;
			GraphicImage_TransitionScreenToRenderTarget(j.DestH);
			DrawPass(pAlphaPso, c, pWork0->SrvGpuHandle, pWork0->SrvGpuHandle, pDest->ScreenRtvHandle, destX, destY, j.OutW, j.OutH);
		}
		else
		{
			// 描画先にできない画像なら、いったん作業用の画面にコピーして、重ねてから、書き戻す
			const int work2 = GraphicFilter_GetWorkScreen(2, j.OutW, j.OutH, workFormat);
			GraphicHandleData* pWork2 = work2 >= 0 ? GraphicImage_Find(work2) : nullptr;
			if (pWork2 == nullptr) break;
			CopyRegion(pDest->Texture.Get(), pDest->CurrentState, destX, destY, j.OutW, j.OutH, pWork2->Texture.Get(), pWork2->CurrentState, 0, 0);
			c.Extra[0] = 0; c.Extra[1] = 0; c.Extra[2] = j.OutW; c.Extra[3] = j.OutH;
			GraphicImage_TransitionScreenToRenderTarget(work2);
			DrawPass(pAlphaPso, c, pWork0->SrvGpuHandle, pWork0->SrvGpuHandle, pWork2->ScreenRtvHandle, 0, 0, j.OutW, j.OutH);
			GraphicImage_TransitionScreenToShaderResource(work2);
			CopyRegion(pWork2->Texture.Get(), pWork2->CurrentState, 0, 0, j.OutW, j.OutH, pDest->Texture.Get(), pDest->CurrentState, destX, destY);
		}
		result = 0;
	} while (false);

	// 普段の描画先に戻す
	Screen_RestoreBoundTarget();
	Screen_EndCommands(wasOpen);
	return result;
}

// ------------------------------------------------------------------------------------------------
// フィルター・ブレンドごとの引数の読み出し( 値の補正は、本家と同じ )
// ------------------------------------------------------------------------------------------------
static float ClampF(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 色コード( 0xRRGGBB )と、α( 0〜255 )から、0〜1 の RGBA にする
static void ColorToFloat4(unsigned int color, int alpha, float out[4])
{
	out[0] = ((color >> 16) & 0xff) / 255.0f;
	out[1] = ((color >> 8) & 0xff) / 255.0f;
	out[2] = (color & 0xff) / 255.0f;
	out[3] = ClampF((float)alpha, 0.0f, 255.0f) / 255.0f;
}

// フィルターの追加引数を読んで、定数を作る。出力の大きさ( DestSize )が決まるものは、OutSizeX、OutSizeY に入れる
// ( 戻り値 -1：不正 )
struct FilterParams
{
	// 縮小
	int DivNum;
	// 拡大縮小の出力の大きさ( 0 なら指定なし )
	int OutSizeX;
	int OutSizeY;
	// UV 画像、グラデーションマップ( なければ -1 )
	int ExtraHandle;
	int Passes;
};

static int ParseFilterArgs(int type, va_list ap, FilterConstants& k, FilterParams& fp)
{
	fp.DivNum = 1; fp.OutSizeX = 0; fp.OutSizeY = 0; fp.ExtraHandle = -1; fp.Passes = 1;

	switch (type)
	{
	case DX_GRAPH_FILTER_MONO:
	{
		const float cb = (float)va_arg(ap, int) * 100.0f / 255.0f;
		const float cr = (float)va_arg(ap, int) * 100.0f / 255.0f;
		k.P[0][0] = ClampF(cb / 200.0f, -0.5f, 0.5f);
		k.P[0][1] = ClampF(cr / 200.0f, -0.5f, 0.5f);
		break;
	}
	case DX_GRAPH_FILTER_GAUSS:
	{
		int pixelWidth = va_arg(ap, int);
		float param = (float)va_arg(ap, int) / 100.0f;
		pixelWidth = pixelWidth <= 8 ? 8 : (pixelWidth <= 16 ? 16 : 32);
		const int weightNum = pixelWidth / 2;
		const float tempParam = param < 0.0000000001f ? 0.0000000001f : param;
		float total = 0.0f;
		for (int i = 0; i < weightNum; i++)
		{
			k.W[i] = std::exp(-0.5f * (float)(i * i) / tempParam);
			total += (i == 0) ? k.W[i] : 2.0f * k.W[i];
		}
		for (int i = 0; i < weightNum; i++) k.W[i] /= total;
		k.P[0][0] = (float)weightNum;
		fp.Passes = 2;
		break;
	}
	case DX_GRAPH_FILTER_DOWN_SCALE:
	{
		int div = va_arg(ap, int);
		div = div <= 1 ? 1 : (div <= 2 ? 2 : (div <= 4 ? 4 : 8));
		fp.DivNum = div;
		k.P[0][0] = (float)div;
		break;
	}
	case DX_GRAPH_FILTER_BRIGHT_CLIP:
	case DX_GRAPH_FILTER_PMA_BRIGHT_CLIP:
	{
		const int cmpType = va_arg(ap, int);
		const float cmpParam = (float)va_arg(ap, int);
		const int fillFlag = va_arg(ap, int);
		if (cmpType != DX_CMP_LESS && cmpType != DX_CMP_GREATER) return -1;
		k.P[0][0] = ClampF(cmpParam / 255.0f, 0.0f, 1.0f);
		k.P[0][1] = cmpType == DX_CMP_GREATER ? 1.0f : 0.0f;
		k.P[0][2] = fillFlag ? 1.0f : 0.0f;
		if (fillFlag)
		{
			const unsigned int color = va_arg(ap, unsigned int);
			const int alpha = va_arg(ap, int);
			ColorToFloat4(color, alpha, k.P[1]);
		}
		break;
	}
	case DX_GRAPH_FILTER_BRIGHT_SCALE:
	case DX_GRAPH_FILTER_PMA_BRIGHT_SCALE:
	{
		int mn = va_arg(ap, int);
		int mx = va_arg(ap, int);
		if (mn < 0) mn = 0;
		if (mn >= 255) mn = 254;
		if (mx < 1) mx = 1;
		if (mx > 255) mx = 255;
		if (mn == mx) mx = mn + 1;
		k.P[0][0] = mn / 255.0f;
		k.P[0][1] = mx / 255.0f;
		break;
	}
	case DX_GRAPH_FILTER_HSB:
	case DX_GRAPH_FILTER_PMA_HSB:
	{
		const int hueType = va_arg(ap, int);
		float hue = (float)va_arg(ap, int) / 360.0f;
		float saturation = (float)va_arg(ap, int) / 255.0f;
		const float bright = (float)va_arg(ap, int) / 255.0f;
		hue = hueType == 0 ? ClampF(hue, -0.5f, 0.5f) : ClampF(hue, 0.0f, 1.0f);
		saturation = ClampF(saturation, -1.0f, 1.0f);
		k.P[0][0] = hueType == 0 ? 0.0f : 1.0f;
		k.P[0][1] = hue * 6.0f;
		k.P[0][2] = saturation;
		k.P[0][3] = bright;
		break;
	}
	case DX_GRAPH_FILTER_INVERT:
	case DX_GRAPH_FILTER_PMA_INVERT:
	case DX_GRAPH_FILTER_BILATERAL_BLUR:
	case DX_GRAPH_FILTER_PMA_BILATERAL_BLUR:
	case DX_GRAPH_FILTER_PREMUL_ALPHA:
	case DX_GRAPH_FILTER_INTERP_ALPHA:
	case DX_GRAPH_FILTER_YUV_TO_RGB:
	case DX_GRAPH_FILTER_YUV_TO_RGB_RRA:
		break;
	case DX_GRAPH_FILTER_LEVEL:
	case DX_GRAPH_FILTER_PMA_LEVEL:
	{
		float mn = (float)va_arg(ap, int) / 255.0f;
		float mx = (float)va_arg(ap, int) / 255.0f;
		float gamma = (float)va_arg(ap, int) / 100.0f;
		float afterMin = (float)va_arg(ap, int) / 255.0f;
		float afterMax = (float)va_arg(ap, int) / 255.0f;
		mn = ClampF(mn, 0.0f, 1.0f); mx = ClampF(mx, 0.0f, 1.0f);
		afterMin = ClampF(afterMin, 0.0f, 1.0f); afterMax = ClampF(afterMax, 0.0f, 1.0f);
		if (gamma < 0.001f) gamma = 0.001f;
		if (mn > mx) mn = mx;
		if (afterMin > afterMax) afterMin = afterMax;
		k.P[0][0] = mn; k.P[0][1] = mx; k.P[0][2] = gamma; k.P[0][3] = afterMin;
		k.P[1][0] = afterMax;
		break;
	}
	case DX_GRAPH_FILTER_TWO_COLOR:
	case DX_GRAPH_FILTER_PMA_TWO_COLOR:
	{
		const float threshold = (float)va_arg(ap, int);
		const unsigned int lowColor = va_arg(ap, unsigned int);
		const int lowAlpha = va_arg(ap, int);
		const unsigned int highColor = va_arg(ap, unsigned int);
		const int highAlpha = va_arg(ap, int);
		k.P[0][0] = threshold / 255.0f;
		ColorToFloat4(lowColor, lowAlpha, k.P[1]);
		ColorToFloat4(highColor, highAlpha, k.P[2]);
		break;
	}
	case DX_GRAPH_FILTER_GRADIENT_MAP:
	case DX_GRAPH_FILTER_PMA_GRADIENT_MAP:
	{
		fp.ExtraHandle = va_arg(ap, int);
		k.P[0][0] = va_arg(ap, int) ? 1.0f : 0.0f;
		break;
	}
	case DX_GRAPH_FILTER_REPLACEMENT:
	case DX_GRAPH_FILTER_PMA_REPLACEMENT:
	{
		for (int i = 0; i < 4; i++) k.P[0][i] = (float)(va_arg(ap, int) & 0xff);
		for (int i = 0; i < 4; i++) k.P[1][i] = (float)(va_arg(ap, int) & 0xff);
		break;
	}
	case DX_GRAPH_FILTER_Y2UV1_TO_RGB:
	case DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA:
		fp.ExtraHandle = va_arg(ap, int);
		break;
	case DX_GRAPH_FILTER_BICUBIC_SCALE:
	case DX_GRAPH_FILTER_LANCZOS3_SCALE:
		fp.OutSizeX = va_arg(ap, int);
		fp.OutSizeY = va_arg(ap, int);
		if (fp.OutSizeX <= 0 || fp.OutSizeY <= 0) return -1;
		k.P[0][0] = (float)fp.OutSizeX;
		k.P[0][1] = (float)fp.OutSizeY;
		break;
	case DX_GRAPH_FILTER_FLOAT_COLOR_SCALE:
		// 掛ける値( r, g, b, a )
		for (int i = 0; i < 4; i++) k.P[0][i] = (float)va_arg(ap, double);
		// 先に引く値( r, g, b, a )
		for (int i = 0; i < 4; i++) k.P[1][i] = (float)va_arg(ap, double);
		break;
	default:
		// SSAO( 未対応 )など
		return -1;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 共通の入り口( 本家の GraphFilter_RectBltBase に当たる )
// ------------------------------------------------------------------------------------------------
static int RectBltBase(bool isBlend, int srcH, int blendH, int destH, int ratio, int type,
	int sx1, int sy1, int sx2, int sy2,
	int bx, int by, bool bpos, int bx2, int by2, bool bpos2,
	int dx, int dy, va_list ap)
{
	GraphicHandleData* pSrc = GraphicImage_Find(srcH);
	GraphicHandleData* pDest = GraphicImage_Find(destH);
	GraphicHandleData* pBlend = isBlend ? GraphicImage_Find(blendH) : nullptr;
	if (pSrc == nullptr || pDest == nullptr) return -1;
	if (isBlend)
	{
		if (pBlend == nullptr) return -1;
		if (type < 0 || type >= DX_GRAPH_BLEND_NUM) return -1;
	}
	else if (type < 0 || type >= DX_GRAPH_FILTER_NUM) return -1;
	if (sx2 <= sx1 || sy2 <= sy1) return -1;

	const int srcW = pSrc->Width, srcHt = pSrc->Height;
	const int destW = pDest->Width, destHt = pDest->Height;

	double scaleX = 1.0, scaleY = 1.0;
	if (isBlend && bpos && bpos2)
	{
		scaleX = (double)(bx2 - bx) / (sx2 - sx1);
		scaleY = (double)(by2 - by) / (sy2 - sy1);
	}

	FilterJob job = {};
	FilterParams fp;
	job.K.Ratio = ClampF((float)ratio, 0.0f, 255.0f) / 255.0f;

	// 追加の引数
	if (isBlend)
	{
		fp.DivNum = 1; fp.OutSizeX = fp.OutSizeY = 0; fp.ExtraHandle = -1; fp.Passes = 1;
		if (type == DX_GRAPH_BLEND_RGBA_SELECT_MIX || type == DX_GRAPH_BLEND_PMA_RGBA_SELECT_MIX)
			for (int i = 0; i < 4; i++) job.K.P[0][i] = (float)va_arg(ap, int);
		job.K.Mode = 100 + type;
		if ((type >= DX_GRAPH_BLEND_PMA_NORMAL && type <= DX_GRAPH_BLEND_PMA_MULTIPLE_A_ONLY) || type == DX_GRAPH_BLEND_PMA_MASK) job.K.Flags |= 2;
		if (g_BlendScalingBilinear) job.K.Flags |= 1;
	}
	else
	{
		if (ParseFilterArgs(type, ap, job.K, fp) < 0) return -1;
		job.K.Mode = type;
		if (type >= DX_GRAPH_FILTER_PMA_BRIGHT_CLIP && type <= DX_GRAPH_FILTER_PMA_BILATERAL_BLUR) job.K.Flags |= 2;
	}
	job.Passes = fp.Passes;

	// 座標の補正( 本家と同じ )
	if (sx1 < 0) { dx += -sx1; if (bpos) bx += bpos2 ? (int)(-sx1 * scaleX) : -sx1; sx1 = 0; }
	if (sy1 < 0) { dy += -sy1; if (bpos) by += bpos2 ? (int)(-sy1 * scaleY) : -sy1; sy1 = 0; }
	if (dx < 0) { sx1 += -dx; if (bpos) bx += bpos2 ? (int)(-dx * scaleX) : -dx; dx = 0; }
	if (dy < 0) { sy1 += -dy; if (bpos) by += bpos2 ? (int)(-dy * scaleY) : -dy; dy = 0; }
	if (sx2 > srcW) { if (bpos && bpos2) bx2 -= (int)((sx2 - srcW) * scaleX); sx2 = srcW; }
	if (sy2 > srcHt) { if (bpos && bpos2) by2 -= (int)((sy2 - srcHt) * scaleY); sy2 = srcHt; }
	if (sx2 <= sx1 || sy2 <= sy1) return 0;
	if (sx1 >= srcW || sy1 >= srcHt || sx2 <= 0 || sy2 <= 0 || dx >= destW || dy >= destHt) return 0;

	int w = sx2 - sx1;
	int h = sy2 - sy1;

	// 出力の大きさ
	int outW = w, outH = h;
	if (!isBlend && type == DX_GRAPH_FILTER_DOWN_SCALE)
	{
		if (dx + w / fp.DivNum > destW) { w = (destW - dx) * fp.DivNum; sx2 = sx1 + w; }
		if (dy + h / fp.DivNum > destHt) { h = (destHt - dy) * fp.DivNum; sy2 = sy1 + h; }
		outW = w / fp.DivNum; outH = h / fp.DivNum;
	}
	else if (!isBlend && (type == DX_GRAPH_FILTER_BICUBIC_SCALE || type == DX_GRAPH_FILTER_LANCZOS3_SCALE))
	{
		outW = fp.OutSizeX; outH = fp.OutSizeY;
		if (dx + outW > destW) outW = destW - dx;
		if (dy + outH > destHt) outH = destHt - dy;
		job.K.P[0][0] = (float)outW; job.K.P[0][1] = (float)outH;
	}
	else if (!isBlend && (type == DX_GRAPH_FILTER_YUV_TO_RGB_RRA || type == DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA))
	{
		outW = w / 2;
		if (dx + outW > destW) outW = destW - dx;
		outH = h;
		if (dy + outH > destHt) outH = destHt - dy;
	}
	else
	{
		if (dx + w > destW) { w = destW - dx; sx2 = sx1 + w; }
		if (dy + h > destHt) { h = destHt - dy; sy2 = sy1 + h; }
		outW = w; outH = h;
	}
	if (outW <= 0 || outH <= 0) return 0;

	// ブレンド画像、UV 画像、グラデーションマップの範囲
	job.BlendH = -1;
	if (isBlend)
	{
		job.BlendH = blendH;
		const int bw = pBlend->Width, bh = pBlend->Height;
		if (!bpos) { job.BlendX1 = 0; job.BlendY1 = 0; job.BlendX2 = bw; job.BlendY2 = bh; }
		else if (!bpos2)
		{
			// 元画像と同じ大きさの範囲。ブレンド画像からはみ出す分は、処理しない
			if (bx < 0 || by < 0 || bx >= bw || by >= bh) return 0;
			if (bx + w > bw) { w = bw - bx; sx2 = sx1 + w; outW = w; }
			if (by + h > bh) { h = bh - by; sy2 = sy1 + h; outH = h; }
			job.BlendX1 = bx; job.BlendY1 = by; job.BlendX2 = bx + w; job.BlendY2 = by + h;
		}
		else
		{
			if (bx2 <= bx || by2 <= by) return -1;
			job.BlendX1 = bx; job.BlendY1 = by; job.BlendX2 = bx2; job.BlendY2 = by2;
		}
	}
	else if (fp.ExtraHandle >= 0 || type == DX_GRAPH_FILTER_GRADIENT_MAP || type == DX_GRAPH_FILTER_PMA_GRADIENT_MAP
		|| type == DX_GRAPH_FILTER_Y2UV1_TO_RGB || type == DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA)
	{
		GraphicHandleData* pExtra = GraphicImage_Find(fp.ExtraHandle);
		if (pExtra == nullptr) return -1;
		if (type == DX_GRAPH_FILTER_Y2UV1_TO_RGB || type == DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA)
		{
			// UV 画像の大きさは、Y 画像の 等倍、1/2、1/4 のどれか( 本家と同じ )
			// 本家と同じく、Y 画像全体の幅と比べる( RRA でも半分にしない。UV 画像の右半分がα用のため )
			const int yw = srcW;
			if ((yw != pExtra->Width && yw / 2 != pExtra->Width && yw / 4 != pExtra->Width) ||
				(srcHt != pExtra->Height && srcHt / 2 != pExtra->Height && srcHt / 4 != pExtra->Height)) return -1;
		}
		job.BlendH = fp.ExtraHandle;
		job.BlendX1 = 0; job.BlendY1 = 0; job.BlendX2 = pExtra->Width; job.BlendY2 = pExtra->Height;
	}

	job.SrcH = srcH; job.DestH = destH;
	job.SrcX1 = sx1; job.SrcY1 = sy1; job.SrcX2 = sx2; job.SrcY2 = sy2;
	job.DestX = dx; job.DestY = dy;
	job.OutW = outW; job.OutH = outH;
	return Execute(job);
}

static bool GetSize(int GrHandle, int* w, int* h)
{
	GraphicHandleData* p = GraphicImage_Find(GrHandle);
	if (p == nullptr) return false;
	*w = p->Width; *h = p->Height;
	return true;
}

// ------------------------------------------------------------------------------------------------
// 公開関数
// ------------------------------------------------------------------------------------------------
int GraphFilter(int GrHandle, int FilterType, ...)
{
	int w, h;
	if (!GetSize(GrHandle, &w, &h)) return -1;
	va_list ap;
	va_start(ap, FilterType);
	const int result = RectBltBase(false, GrHandle, -1, GrHandle, 0, FilterType, 0, 0, w, h, 0, 0, false, 0, 0, false, 0, 0, ap);
	va_end(ap);
	return result;
}

int GraphFilterBlt(int SrcGrHandle, int DestGrHandle, int FilterType, ...)
{
	int w, h;
	if (!GetSize(SrcGrHandle, &w, &h)) return -1;
	va_list ap;
	va_start(ap, FilterType);
	const int result = RectBltBase(false, SrcGrHandle, -1, DestGrHandle, 0, FilterType, 0, 0, w, h, 0, 0, false, 0, 0, false, 0, 0, ap);
	va_end(ap);
	return result;
}

int GraphFilterRectBlt(int SrcGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int DestX, int DestY, int FilterType, ...)
{
	va_list ap;
	va_start(ap, FilterType);
	const int result = RectBltBase(false, SrcGrHandle, -1, DestGrHandle, 0, FilterType, SrcX1, SrcY1, SrcX2, SrcY2, 0, 0, false, 0, 0, false, DestX, DestY, ap);
	va_end(ap);
	return result;
}

int GraphBlend(int GrHandle, int BlendGrHandle, int BlendRatio, int BlendType, ...)
{
	int w, h;
	if (!GetSize(GrHandle, &w, &h)) return -1;
	va_list ap;
	va_start(ap, BlendType);
	const int result = RectBltBase(true, GrHandle, BlendGrHandle, GrHandle, BlendRatio, BlendType, 0, 0, w, h, 0, 0, false, 0, 0, false, 0, 0, ap);
	va_end(ap);
	return result;
}

int GraphBlendBlt(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int BlendRatio, int BlendType, ...)
{
	int w, h;
	if (!GetSize(SrcGrHandle, &w, &h)) return -1;
	va_list ap;
	va_start(ap, BlendType);
	const int result = RectBltBase(true, SrcGrHandle, BlendGrHandle, DestGrHandle, BlendRatio, BlendType, 0, 0, w, h, 0, 0, false, 0, 0, false, 0, 0, ap);
	va_end(ap);
	return result;
}

int GraphBlendRectBlt(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int BlendX, int BlendY, int DestX, int DestY, int BlendRatio, int BlendType, ...)
{
	va_list ap;
	va_start(ap, BlendType);
	const int result = RectBltBase(true, SrcGrHandle, BlendGrHandle, DestGrHandle, BlendRatio, BlendType, SrcX1, SrcY1, SrcX2, SrcY2, BlendX, BlendY, true, 0, 0, false, DestX, DestY, ap);
	va_end(ap);
	return result;
}

int GraphBlendRectBlt2(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int BlendX1, int BlendY1, int BlendX2, int BlendY2, int DestX, int DestY, int BlendRatio, int BlendType, ...)
{
	va_list ap;
	va_start(ap, BlendType);
	const int result = RectBltBase(true, SrcGrHandle, BlendGrHandle, DestGrHandle, BlendRatio, BlendType, SrcX1, SrcY1, SrcX2, SrcY2, BlendX1, BlendY1, true, BlendX2, BlendY2, true, DestX, DestY, ap);
	va_end(ap);
	return result;
}
