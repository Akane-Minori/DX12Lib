#pragma once
#include <d3d12.h>
#include <cstddef>
#include <wrl/client.h>
#include <dxgi1_4.h>





const UINT FrameCount = 2;


extern Microsoft::WRL::ComPtr<ID3D12Device> g_pDevice;
extern Microsoft::WRL::ComPtr<ID3D12CommandQueue> g_pQueue;
extern Microsoft::WRL::ComPtr<IDXGISwapChain3> g_pSwapChain;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapRTV;
extern Microsoft::WRL::ComPtr<ID3D12Resource> g_pColorBuffer[FrameCount];
extern Microsoft::WRL::ComPtr<ID3D12CommandAllocator> g_pCmdAllocator[FrameCount];
extern Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> g_pCmdList;
extern Microsoft::WRL::ComPtr<ID3D12Fence> g_pFence;
extern UINT64 g_FenceCounter[FrameCount];
extern HANDLE g_FenceEvent;
extern UINT g_FrameIndex;

// 現在の描画先(ClearDrawScreenのたびに更新される)のサイズ
// SetDrawScreenでMakeScreenの画面を指定している場合はその画面のサイズ、
// DX_SCREEN_BACKの場合はg_WindowWidth/g_WindowHeightと同じ値になる
extern int g_CurrentTargetWidth;
extern int g_CurrentTargetHeight;

// 今溜めているバッチの種類(異なる種類の描画に切り替わる瞬間にそれまでの分を発行する)
enum class BatchKind { None, Triangle, Line, Image };
extern BatchKind g_BatchKind;
extern bool g_BatchUseAlpha;
extern D3D12_GPU_DESCRIPTOR_HANDLE g_BatchImageSrv;



int DirectX_Init();
void DirectX_End();



// 溜まっている描画をすべて実際にコマンドリストへ発行する
// ( ScreenFlipの先頭や、描画先を切り替える前などに呼ぶ )
void FlushCurrentBatch();

// スクリーン座標→NDC座標変換(現在の描画先のサイズを基準にする、共通処理)
void Graphic_ScreenToNDC(float x, float y, float& ndcX, float& ndcY);

