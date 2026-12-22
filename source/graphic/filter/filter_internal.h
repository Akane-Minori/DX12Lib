#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include "../graphic_internal.h"

struct GraphicHandleData;

// フィルター処理の描画設定( ルートシグネチャ、PSO )と、作業用の画面
extern Microsoft::WRL::ComPtr<ID3D12RootSignature> g_pFilterRootSignature;

// 描画設定(PSO)を取得する。形式ごとに、初めて使うときに作って、使い回す( 失敗したら nullptr )
// UseAlpha：描画先へ半透明で重ねるか( 結果を ALPHA で転送するとき )
ID3D12PipelineState* GraphicFilter_GetPSO(bool UseAlpha, ScreenFormat Format);

// ガウス専用の描画設定(PSO)を取得する( 失敗したら nullptr )
// WeightNum：重みの数( 4、8、16。本家の 8、16、32 ピクセルに当たる )
ID3D12PipelineState* GraphicFilter_GetGaussPSO(ScreenFormat Format, int WeightNum);

// ブレンド専用の描画設定(PSO)を取得する( Mode 100〜135 用。本家と同じく、種類ごとに別のシェーダー。失敗したら nullptr )
ID3D12PipelineState* GraphicFilter_GetBlendPSO(ScreenFormat Format, int Mode);

// 単純なフィルター専用の描画設定(PSO)を取得する( 種類ごとに別のシェーダー。失敗したら nullptr )
// 対象は、filter.hlsl の IsSimpleFilterType と同じ( IsSimpleFilterMode で判定する )
ID3D12PipelineState* GraphicFilter_GetSimplePSO(ScreenFormat Format, int Mode);
bool GraphicFilter_IsSimpleFilterMode(int Mode);

// レベル補正のモードか( Mode 7、乗算済みアルファ用 26 )。ガンマの表の画像が要る
bool GraphicFilter_IsLevelMode(int Mode);

// レベル補正のガンマの表( 256 x 1 の画像 )を取得する。ガンマが前回と違えば、作り直す( 本家と同じ )。失敗したら nullptr
GraphicHandleData* GraphicFilter_GetGammaTable(float Gamma);

// 作業用の画面( 描画できる画像 )を取得する。大きさが足りなければ作り直す( 失敗したら -1 )
// Slot：0 = 結果、1 = ガウスの途中、2 = 出力先への重ね合わせ。それぞれ別の画面
int GraphicFilter_GetWorkScreen(int Slot, int Width, int Height, ScreenFormat Format);

// ピクセルシェーダーに渡す定数( filter.hlsl の FilterConstants と同じ並び。ルート定数として渡す )
struct FilterConstants
{
	int Mode;
	int PassNo;
	float Ratio;
	// bit0：ブレンド画像の拡大縮小にバイリニアを使う  bit1：乗算済みアルファ画像用
	int Flags;
	// 元画像の使う範囲( テクスチャ内の座標 左、上、右、下 )
	int SrcRect[4];
	int BlendRect[4];
	// t0 の大きさ( x, y )、t1 の大きさ( z, w )
	int TexSizes[4];
	// 出力する範囲の左上( x, y )と大きさ( z, w )
	int Extra[4];
	float P[4][4];
	// ガウスの重み
	float W[16];
};
static_assert(sizeof(FilterConstants) == 52 * 4, "FilterConstants の大きさが、シェーダーの定数と合っていません");

int GraphicFilter_Init();
void GraphicFilter_End();
