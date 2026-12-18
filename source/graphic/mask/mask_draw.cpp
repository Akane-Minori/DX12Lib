// マスクの描画への効果( 本家の MASK_BEGIN / MASK_END に当たる処理 )
//   溜まっている描画を出すとき( FlushCurrentBatch )に、次の順で処理する
//     1. 描画先の描画エリアを、作業用テクスチャへコピーする
//     2. 作業用テクスチャに描く( 深度は、元のまま )
//     3. マスク画像を見て、マスク値が 0 の画素だけ( 反転なら 255 の画素だけ )、描画先へ戻す
//   マスク用のグラフィック( SetMaskScreenGraph )があるときは、3 で、捨てずに、グラフィックの 1 チャンネルから決めたアルファで、アルファブレンドして戻す
//   マルチサンプルの画面は、まだ対応しない( マスクなしで描く )
#include "mask_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen_internal.h"
#include "../image/image_internal.h"
#include "mask_vs.h"
#include "mask_ps.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;

// 合成のピクセルシェーダーに渡す定数( mask.hlsl の MaskConstants と同じ並び )
struct MaskConstants
{
	int Reverse;
	// マスク用のグラフィックの、使うチャンネル
	int Channel;
	// 1：マスク用のグラフィックを使う
	int UseGraph;
	int Pad;
};

// 作業用テクスチャ( 描画先と同じ形式。常に RENDER_TARGET の状態に戻しておく )
static ComPtr<ID3D12Resource> g_Work;
static ScreenFormat g_WorkFormat = ScreenFormat_RGBA8;
// マスク画像( R8。常に PIXEL_SHADER_RESOURCE の状態に戻しておく )
static ComPtr<ID3D12Resource> g_MaskTex;
// 大きさは、2 つとも、マスク画面と同じ
static int g_TexWidth = 0;
static int g_TexHeight = 0;

// 作業用テクスチャの RTV( 1 個 )
static ComPtr<ID3D12DescriptorHeap> g_HeapRtv;
// シェーダーから見える。[0]：作業用テクスチャ、[1]：マスク画像
static ComPtr<ID3D12DescriptorHeap> g_HeapSrv;
static ComPtr<ID3D12RootSignature> g_RootSignature;
// 合成の描画設定。[形式][0：マスク画像( ブレンドなし )  1：マスク用のグラフィック( アルファブレンド )]
static ComPtr<ID3D12PipelineState> g_Pso[ScreenFormat_Count][2];

// マスク用のグラフィックの SRV。g_HeapSrv の [2] 以降に、使うたびに 1 個ずつ作る( GPU が使い終わるまで、書き換えない )
static const int MaxGraphSlot = 16;
static ID3D12Resource* g_GraphSlotRes[MaxGraphSlot] = {};
static int g_GraphSlotCount = 0;
static UINT g_SrvIncrement = 0;

// GPU が使い終わるまで残しておく一時リソース( 転送用のバッファ )
static std::vector<ComPtr<ID3D12Resource>> g_KeepAlive;

// ------------------------------------------------------------------------------------------------
// 部品
// ------------------------------------------------------------------------------------------------
static void Barrier(ID3D12Resource* pResource, D3D12_RESOURCE_STATES Before, D3D12_RESOURCE_STATES After)
{
	if (Before == After) return;
	D3D12_RESOURCE_BARRIER barrier = {};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = pResource;
	barrier.Transition.StateBefore = Before;
	barrier.Transition.StateAfter = After;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	g_pCmdList->ResourceBarrier(1, &barrier);
}

// ヒープ、ルートシグネチャを作る( 初めて使うときだけ )
static bool EnsureCommon()
{
	if (g_RootSignature) return true;

	D3D12_DESCRIPTOR_HEAP_DESC rtvDesc = {};
	rtvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
	rtvDesc.NumDescriptors = 1;
	rtvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&g_HeapRtv)))) return false;

	D3D12_DESCRIPTOR_HEAP_DESC srvDesc = {};
	srvDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	srvDesc.NumDescriptors = 2 + MaxGraphSlot;
	srvDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	if (FAILED(g_pDevice->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&g_HeapSrv))))
	{
		g_HeapRtv.Reset();
		return false;
	}

	// SRV 2 個( t0：作業用テクスチャ、t1：マスク画像かマスク用のグラフィック。別々のテーブルにする )と、ルート定数( b0 )
	D3D12_DESCRIPTOR_RANGE ranges[2] = {};
	for (int i = 0; i < 2; i++)
	{
		ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		ranges[i].NumDescriptors = 1;
		ranges[i].BaseShaderRegister = (UINT)i;
		ranges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
	}

	D3D12_ROOT_PARAMETER params[3] = {};
	for (int i = 0; i < 2; i++)
	{
		params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		params[i].DescriptorTable.NumDescriptorRanges = 1;
		params[i].DescriptorTable.pDescriptorRanges = &ranges[i];
		params[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}
	params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
	params[2].Constants.ShaderRegister = 0;
	params[2].Constants.Num32BitValues = sizeof(MaskConstants) / 4;
	params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
	rsDesc.NumParameters = 3;
	rsDesc.pParameters = params;
	rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

	ComPtr<ID3DBlob> sigBlob, errorBlob;
	if (FAILED(D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errorBlob)) ||
		FAILED(g_pDevice->CreateRootSignature(0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&g_RootSignature))))
	{
		g_HeapSrv.Reset();
		g_HeapRtv.Reset();
		return false;
	}
	g_SrvIncrement = g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	return true;
}

// マスク用のグラフィックの SRV の場所( 0 から数えた番号 )。作ってなければ作る。もう作れないときは -1
static int GetGraphSlot(ID3D12Resource* pTexture)
{
	for (int i = 0; i < g_GraphSlotCount; i++)
	{
		if (g_GraphSlotRes[i] == pTexture) return i;
	}
	if (g_GraphSlotCount >= MaxGraphSlot) return -1;

	const int index = g_GraphSlotCount;
	D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
	srv.Format = pTexture->GetDesc().Format;
	srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srv.Texture2D.MipLevels = 1;
	D3D12_CPU_DESCRIPTOR_HANDLE handle = g_HeapSrv->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += (SIZE_T)(2 + index) * g_SrvIncrement;
	g_pDevice->CreateShaderResourceView(pTexture, &srv, handle);

	g_GraphSlotRes[index] = pTexture;
	g_GraphSlotCount++;
	return index;
}

// 合成の描画設定( PSO )。形式ごとに、初めて使うときに作る( UseGraph：マスク用のグラフィックを、アルファブレンドで戻す )
static ID3D12PipelineState* GetPso(ScreenFormat Format, bool UseGraph)
{
	if ((int)Format < 0 || Format >= ScreenFormat_Count) return nullptr;
	ComPtr<ID3D12PipelineState>& slot = g_Pso[Format][UseGraph ? 1 : 0];
	if (slot) return slot.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = g_RootSignature.Get();
	psoDesc.VS = { g_MaskVS, sizeof(g_MaskVS) };
	psoDesc.PS = { g_MaskPS, sizeof(g_MaskPS) };
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = Graphic_FormatToDxgi(Format);
	psoDesc.SampleDesc.Count = 1;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	psoDesc.DepthStencilState.DepthEnable = FALSE;
	psoDesc.DepthStencilState.StencilEnable = FALSE;
	// マスク画像：ブレンドなし( 戻す画素は、そのまま上書きする )
	psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	// マスク用のグラフィック：描く側のアルファで、描画先に重ねる( 本家の StretchRect のアルファブレンドと同じ )
	if (UseGraph)
	{
		D3D12_RENDER_TARGET_BLEND_DESC& rt = psoDesc.BlendState.RenderTarget[0];
		rt.BlendEnable = TRUE;
		rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
		rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		rt.BlendOp = D3D12_BLEND_OP_ADD;
		rt.SrcBlendAlpha = D3D12_BLEND_SRC_ALPHA;
		rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
		rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	}

	if (FAILED(g_pDevice->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&slot)))) return nullptr;
	return slot.Get();
}

// 作業用テクスチャとマスク画像を用意する( 大きさがマスク画面と違うか、形式が違えば、作り直す )
static bool EnsureTextures(const GraphicMaskDrawInfo& Info, ScreenFormat Format)
{
	const bool workOk = g_Work && g_WorkFormat == Format && g_TexWidth == Info.SizeX && g_TexHeight == Info.SizeY;
	const bool maskOk = g_MaskTex && g_TexWidth == Info.SizeX && g_TexHeight == Info.SizeY;
	if (workOk && maskOk) return true;

	// 記録済みの描画が使っているかもしれないので、GPU の完了を待ってから作り直す
	if (g_Work || g_MaskTex) Screen_SyncGpu();

	if (g_TexWidth != Info.SizeX || g_TexHeight != Info.SizeY)
	{
		g_Work.Reset();
		g_MaskTex.Reset();
	}

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

	if (!g_Work || g_WorkFormat != Format)
	{
		const DXGI_FORMAT dxgi = Graphic_FormatToDxgi(Format);
		D3D12_RESOURCE_DESC desc = {};
		desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		desc.Width = (UINT64)Info.SizeX;
		desc.Height = (UINT)Info.SizeY;
		desc.DepthOrArraySize = 1;
		desc.MipLevels = 1;
		desc.Format = dxgi;
		desc.SampleDesc.Count = 1;
		desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		g_Work.Reset();
		if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr, IID_PPV_ARGS(&g_Work)))) return false;
		g_Work->SetName(L"MaskWorkTexture");
		g_WorkFormat = Format;

		g_pDevice->CreateRenderTargetView(g_Work.Get(), nullptr, g_HeapRtv->GetCPUDescriptorHandleForHeapStart());

		D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
		srv.Format = dxgi;
		srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv.Texture2D.MipLevels = 1;
		g_pDevice->CreateShaderResourceView(g_Work.Get(), &srv, g_HeapSrv->GetCPUDescriptorHandleForHeapStart());
	}

	if (!g_MaskTex)
	{
		D3D12_RESOURCE_DESC desc = {};
		desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		desc.Width = (UINT64)Info.SizeX;
		desc.Height = (UINT)Info.SizeY;
		desc.DepthOrArraySize = 1;
		desc.MipLevels = 1;
		desc.Format = DXGI_FORMAT_R8_UNORM;
		desc.SampleDesc.Count = 1;
		desc.Flags = D3D12_RESOURCE_FLAG_NONE;
		if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr, IID_PPV_ARGS(&g_MaskTex)))) return false;
		g_MaskTex->SetName(L"MaskImageTexture");

		D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
		srv.Format = DXGI_FORMAT_R8_UNORM;
		srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv.Texture2D.MipLevels = 1;
		D3D12_CPU_DESCRIPTOR_HANDLE handle = g_HeapSrv->GetCPUDescriptorHandleForHeapStart();
		handle.ptr += g_pDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		g_pDevice->CreateShaderResourceView(g_MaskTex.Get(), &srv, handle);

		// 作り直したので、中身は全て転送し直す
		GraphicMask_MarkAllDirty();
	}

	g_TexWidth = Info.SizeX;
	g_TexHeight = Info.SizeY;
	return true;
}

// マスク画面のバッファで、変わった範囲を、マスク画像へ転送する( コマンドリストに記録する )
static void UploadDirty(const GraphicMaskDrawInfo& Info)
{
	RECT rect;
	if (!GraphicMask_TakeDirtyRect(&rect)) return;

	const UINT width = (UINT)(rect.right - rect.left);
	const UINT height = (UINT)(rect.bottom - rect.top);
	const UINT rowPitch = (width + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) / D3D12_TEXTURE_DATA_PITCH_ALIGNMENT * D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;

	D3D12_HEAP_PROPERTIES heapProps = {};
	heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
	D3D12_RESOURCE_DESC desc = {};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	desc.Width = (UINT64)rowPitch * height;
	desc.Height = 1;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.SampleDesc.Count = 1;
	desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	ComPtr<ID3D12Resource> upload;
	void* mapped = nullptr;
	if (FAILED(g_pDevice->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&upload))) ||
		FAILED(upload->Map(0, nullptr, &mapped)))
	{
		// 転送できなかったので、次の機会に、同じ範囲を転送する
		GraphicMask_MarkAllDirty();
		return;
	}
	upload->SetName(L"MaskUpload");

	for (UINT y = 0; y < height; y++)
	{
		std::memcpy((unsigned char*)mapped + (size_t)rowPitch * y,
			Info.Buffer + (size_t)Info.Pitch * (size_t)(rect.top + (LONG)y) + (size_t)rect.left, width);
	}
	upload->Unmap(0, nullptr);

	D3D12_TEXTURE_COPY_LOCATION src = {};
	src.pResource = upload.Get();
	src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
	src.PlacedFootprint.Offset = 0;
	src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8_UNORM;
	src.PlacedFootprint.Footprint.Width = width;
	src.PlacedFootprint.Footprint.Height = height;
	src.PlacedFootprint.Footprint.Depth = 1;
	src.PlacedFootprint.Footprint.RowPitch = rowPitch;
	D3D12_TEXTURE_COPY_LOCATION dst = {};
	dst.pResource = g_MaskTex.Get();
	dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;

	Barrier(g_MaskTex.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
	g_pCmdList->CopyTextureRegion(&dst, (UINT)rect.left, (UINT)rect.top, 0, &src, nullptr);
	Barrier(g_MaskTex.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	g_KeepAlive.push_back(upload);
}

// ------------------------------------------------------------------------------------------------
// 溜まっている描画を、マスクを使って出す
// ------------------------------------------------------------------------------------------------
void GraphicMaskDraw_FlushBatch()
{
	GraphicMaskDrawInfo info = {};
	ScreenBoundTargetInfo dest = {};
	if (!GraphicMask_GetDrawInfo(&info) || !Screen_GetBoundTargetInfo(&dest) || !EnsureCommon() || !EnsureTextures(info, dest.Format))
	{
		Graphic_FlushBatchNoMask();
		return;
	}

	// マスク用のグラフィックがあれば、それを使う( 描画先自身や、SRV を作れないときは、使わない )
	bool useGraph = false;
	int graphSlot = 0;
	if (info.GraphHandle != 0)
	{
		GraphicHandleData* pGraph = GraphicImage_Find(info.GraphHandle);
		if (pGraph != nullptr && pGraph->Texture && pGraph->Texture.Get() != dest.pResource)
		{
			// 描いている最中の画面なら読める状態にする( マルチサンプルの画面は、変換する )
			GraphicImage_TransitionScreenToShaderResource(info.GraphHandle);
			graphSlot = GetGraphSlot(pGraph->Texture.Get());
			useGraph = graphSlot >= 0;
		}
	}

	ID3D12PipelineState* pPso = GetPso(dest.Format, useGraph);
	if (pPso == nullptr)
	{
		Graphic_FlushBatchNoMask();
		return;
	}

	// 処理する範囲( 描画エリアを、描画先と、マスク画面の内側に収める )
	D3D12_RECT rect = Screen_MakeScissorRect(dest.Width, dest.Height);
	rect.left = (std::max)((int)rect.left, 0);
	rect.top = (std::max)((int)rect.top, 0);
	rect.right = (std::min)((int)rect.right, (std::min)(dest.Width, info.SizeX));
	rect.bottom = (std::min)((int)rect.bottom, (std::min)(dest.Height, info.SizeY));
	if (rect.left >= rect.right || rect.top >= rect.bottom)
	{
		Graphic_FlushBatchNoMask();
		return;
	}

	// マスク画像を最新にする( マスク用のグラフィックを使うときは、マスク画像は使わないので、転送しない )
	if (!useGraph) UploadDirty(info);

	// 1. 描画先の今の内容を、作業用テクスチャへコピーする
	{
		Barrier(dest.pResource, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
		Barrier(g_Work.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);

		D3D12_TEXTURE_COPY_LOCATION copySrc = {};
		copySrc.pResource = dest.pResource;
		copySrc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
		D3D12_TEXTURE_COPY_LOCATION copyDst = {};
		copyDst.pResource = g_Work.Get();
		copyDst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
		const D3D12_BOX box = { (UINT)rect.left, (UINT)rect.top, 0, (UINT)rect.right, (UINT)rect.bottom, 1 };
		g_pCmdList->CopyTextureRegion(&copyDst, (UINT)rect.left, (UINT)rect.top, 0, &copySrc, &box);

		Barrier(g_Work.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
		Barrier(dest.pResource, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	}

	// 2. 作業用テクスチャに描く( 描画先を差し替えて、いつもの出し方で出す )
	const D3D12_CPU_DESCRIPTOR_HANDLE workRtv = g_HeapRtv->GetCPUDescriptorHandleForHeapStart();
	Screen_SetTargetOverride(&workRtv);
	Screen_RestoreBoundTarget();
	Graphic_FlushBatchNoMask();
	Screen_SetTargetOverride(nullptr);

	// 3. マスク画像を見て、描画先へ戻す
	Barrier(g_Work.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	g_pCmdList->OMSetRenderTargets(1, &dest.Rtv, FALSE, nullptr);
	const D3D12_VIEWPORT viewport = { 0.0f, 0.0f, (float)dest.Width, (float)dest.Height, 0.0f, 1.0f };
	g_pCmdList->RSSetViewports(1, &viewport);
	g_pCmdList->RSSetScissorRects(1, &rect);

	g_pCmdList->SetGraphicsRootSignature(g_RootSignature.Get());
	g_pCmdList->SetPipelineState(pPso);
	g_pCmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	ID3D12DescriptorHeap* heaps[] = { g_HeapSrv.Get() };
	g_pCmdList->SetDescriptorHeaps(1, heaps);
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = g_HeapSrv->GetGPUDescriptorHandleForHeapStart();
	// t0：作業用テクスチャ
	g_pCmdList->SetGraphicsRootDescriptorTable(0, heapStart);
	D3D12_GPU_DESCRIPTOR_HANDLE maskHandle = heapStart;
	maskHandle.ptr += (UINT64)(useGraph ? 2 + graphSlot : 1) * g_SrvIncrement;
	// t1：マスク画像かマスク用のグラフィック
	g_pCmdList->SetGraphicsRootDescriptorTable(1, maskHandle);
	MaskConstants constants = {};
	constants.Reverse = info.Reverse ? 1 : 0;
	constants.Channel = info.GraphChannel;
	constants.UseGraph = useGraph ? 1 : 0;
	g_pCmdList->SetGraphicsRoot32BitConstants(2, sizeof(MaskConstants) / 4, &constants, 0);
	g_pCmdList->DrawInstanced(3, 1, 0, 0);

	Barrier(g_Work.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);

	// 描画先を、いつもの状態( ビューポート、シザー )に戻す
	Screen_RestoreBoundTarget();
}

// ------------------------------------------------------------------------------------------------
// GPU の完了後と、終了
// ------------------------------------------------------------------------------------------------
bool GraphicMaskDraw_IsUsedInFrame()
{
	return !g_KeepAlive.empty() || g_GraphSlotCount != 0;
}

void GraphicMaskDraw_ResetFrame()
{
	g_KeepAlive.clear();
	// GPU が使い終わったので、マスク用のグラフィックの SRV は、また作れる
	g_GraphSlotCount = 0;
}

void GraphicMaskDraw_End()
{
	g_KeepAlive.clear();
	g_GraphSlotCount = 0;
	for (int i = 0; i < ScreenFormat_Count; i++)
	{
		g_Pso[i][0].Reset();
		g_Pso[i][1].Reset();
	}
	g_RootSignature.Reset();
	g_Work.Reset();
	g_MaskTex.Reset();
	g_HeapSrv.Reset();
	g_HeapRtv.Reset();
	g_TexWidth = 0;
	g_TexHeight = 0;
}


