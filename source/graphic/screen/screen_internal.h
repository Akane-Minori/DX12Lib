#pragma once
#include <wrl/client.h>
#include <d3d12.h>
#include "../graphic_internal.h"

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

// 現在の描画先の1ピクセルを読み戻す( GetPixel 用。GPUの完了を待つ )。成功なら true。rgba は R,G,B,A の順
bool Screen_ReadPixel(int x, int y, unsigned char rgba[4]);

// 描画可能領域( SetDrawArea )を反映した、シザー矩形を作る( Width、Height は描画先の大きさ )
D3D12_RECT Screen_MakeScissorRect(int Width, int Height);
// 今の描画可能領域を、記録中のコマンドリストに反映する( 記録中でなければ、何もしない )
void Screen_ApplyScissor();

// 記録中の描画をGPUに実行させて、完了を待つ( 描画の途中でも、そのまま描画を続けられる )
void Screen_SyncGpu();

// マルチサンプルの画面を、通常のテクスチャへ変換( Resolve )する( 変換が必要なときだけ。そうでない画面なら、何もしない )
// ( 画像として使う前、GetPixel、コピーの前に呼ぶ。コマンドリストが閉じていれば、開く )
void Screen_ResolveIfNeeded(int GrHandle);

// 形式とサンプル数を指定して、描画対象にできるグラフィックハンドルを作る( MakeScreen の内部版。作成設定は読まない )
int Screen_MakeWithFormat(int SizeX, int SizeY, int UseAlphaChannel, ScreenFormat Format, int Samples);

// コマンドリストを使う作業( フィルターなど )の、前後の処理
// Screen_BeginCommands：記録中でなければ開く。戻り値は「呼ぶ前から記録中だったか」( Screen_EndCommands に渡す )
// Screen_EndCommands ：呼ぶ前から記録中でなかった場合だけ、実行して GPU の完了を待つ
bool Screen_BeginCommands();
void Screen_EndCommands(bool WasOpen);
// 実際の描画先( ClearDrawScreen で設定したもの )を、記録中のコマンドリストに設定し直す( 別の画面に描いたあとに呼ぶ )
void Screen_RestoreBoundTarget();
