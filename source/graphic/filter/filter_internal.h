#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include "../graphic_internal.h"

// フィルター処理の描画設定( ルートシグネチャ、PSO )と、作業用の画面
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pFilterRootSignature;

// 描画設定(PSO)を取得する。形式ごとに、初めて使うときに作って、使い回す( 失敗したら nullptr )
// UseAlpha：描画先へ半透明で重ねるか( 結果を ALPHA で転送するとき )
ID3D12PipelineState* GraphicFilter_GetPSO(bool UseAlpha, ScreenFormat Format);

// 作業用の画面( 描画できる画像 )を取得する。大きさが足りなければ作り直す( 失敗したら -1 )
// Slot：0 = 結果、1 = ガウスの途中、2 = 出力先への重ね合わせ。それぞれ別の画面
int GraphicFilter_GetWorkScreen(int Slot, int Width, int Height, ScreenFormat Format);

// ピクセルシェーダーに渡す定数( filter.hlsl の FilterConstants と同じ並び。ルート定数として渡す )
struct FilterConstants
{
	int Mode;
	int PassNo;
	float Ratio;
	int Flags;       // bit0：ブレンド画像の拡大縮小にバイリニアを使う  bit1：乗算済みアルファ画像用
	int SrcRect[4];  // 元画像の使う範囲( テクスチャ内の座標 左、上、右、下 )
	int BlendRect[4];
	int TexSizes[4]; // t0 の大きさ( x, y )、t1 の大きさ( z, w )
	int Extra[4];    // 出力する範囲の左上( x, y )と大きさ( z, w )
	float P[4][4];
	float W[16];     // ガウスの重み
};
static_assert(sizeof(FilterConstants) == 52 * 4, "FilterConstants の大きさが、シェーダーの定数と合っていません");

int GraphicFilter_Init();
void GraphicFilter_End();
