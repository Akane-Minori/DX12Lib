#include "draw_setting.h"
#include "draw_setting_internal.h" // シグネチャの整合性チェックのため

static int g_BlendMode = DX_BLENDMODE_NOBLEND;
static int g_BlendParam = 0;

// ------------------------------------------------------------------------------------------------
// 画像合成の方式変更
// ------------------------------------------------------------------------------------------------
int SetDrawBlendMode(int BlendMode, int BlendParam)
{
	g_BlendMode = BlendMode;
	g_BlendParam = BlendParam;
	return 0;
}

// ------------------------------------------------------------------------------------------------
// ゲッター（内部関数）
// ------------------------------------------------------------------------------------------------
int DrawSetting_GetBlendMode() { return g_BlendMode; }
int DrawSetting_GetBlendParam() { return g_BlendParam; }
