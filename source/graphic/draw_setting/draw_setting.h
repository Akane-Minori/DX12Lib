#pragma once

// ブレンドモード定数(DxLib互換の一部のみ、必要に応じて追加)
#define DX_BLENDMODE_NOBLEND 0  // 通常(不透明)
#define DX_BLENDMODE_ALPHA   1  // 半透明合成


#define DX_NONE_GRAPH 0xfffffffb // グラフィックなしハンドル

// 現在のブレンドモードを設定する(以後のDrawGraph等に影響)
int SetDrawBlendMode(int BlendMode, int BlendParam);

