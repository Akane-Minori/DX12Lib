#pragma once
#include <wrl/client.h>
#include <d3d12.h>

extern int g_DrawScreen;
extern int g_UseSetDrawScreenSettingReset;

// コマンドリストが記録中(Reset済み・Close前)かどうか
extern bool g_CmdListOpen;
// 裏画面(スワップチェインの現在のバッファ)の今のリソース状態
extern D3D12_RESOURCE_STATES g_BackBufferState;

// MakeScreen用のRTVディスクリプタヒープ(同時に作成できる画面数の上限も仮で決め打ち)
extern const UINT MaxScreenCount;
extern Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> g_pHeapScreenRTV;
extern UINT g_ScreenRtvDescriptorSize;
extern bool g_ScreenRtvUsed[]; // 要素数は MaxScreenCount