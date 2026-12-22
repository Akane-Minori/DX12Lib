#include "primitive.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"

// Zバッファに対して図形を描く関数( 本家と同じ：設定を切り替えて、白で通常の描画関数を呼び、設定を戻す )

int DrawBoxToZBuffer(int x1, int y1, int x2, int y2, int FillFlag, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawBox(x1, y1, x2, y2, GetColor(255, 255, 255), FillFlag, 1);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawCircleToZBuffer(int x, int y, int r, int FillFlag, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawCircle(x, y, r, GetColor(255, 255, 255), FillFlag, 1);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawTriangleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int FillFlag, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawTriangle(x1, y1, x2, y2, x3, y3, GetColor(255, 255, 255), FillFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawQuadrangleToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int FillFlag, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawQuadrangle(x1, y1, x2, y2, x3, y3, x4, y4, GetColor(255, 255, 255), FillFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRoundRectToZBuffer(int x1, int y1, int x2, int y2, int rx, int ry, int FillFlag, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRoundRect(x1, y1, x2, y2, rx, ry, GetColor(255, 255, 255), FillFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}
