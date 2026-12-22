#include "image.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"

// Zバッファに対して画像を描く関数( 本家と同じ：設定を切り替えて、通常の描画関数を TransFlag TRUE で呼び、設定を戻す )

int DrawGraphToZBuffer(int X, int Y, int GrHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawGraph(X, Y, GrHandle, TRUE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawTurnGraphToZBuffer(int x, int y, int GrHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawTurnGraph(x, y, GrHandle, TRUE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawReverseGraphToZBuffer(int x, int y, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawReverseGraph(x, y, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawExtendGraphToZBuffer(int x1, int y1, int x2, int y2, int GrHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawExtendGraph(x1, y1, x2, y2, GrHandle, TRUE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraphToZBuffer(int x, int y, double ExRate, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraph(x, y, ExRate, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraph2ToZBuffer(int x, int y, int cx, int cy, double ExtRate, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraph2(x, y, cx, cy, ExtRate, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraph3ToZBuffer(int x, int y, int cx, int cy, double ExtRateX, double ExtRateY, double Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraph3(x, y, cx, cy, ExtRateX, ExtRateY, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraphFastToZBuffer(int x, int y, float ExRate, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraphFast(x, y, ExRate, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraphFast2ToZBuffer(int x, int y, int cx, int cy, float ExtRate, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraphFast2(x, y, cx, cy, ExtRate, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawRotaGraphFast3ToZBuffer(int x, int y, int cx, int cy, float ExtRateX, float ExtRateY, float Angle, int GrHandle, int WriteZMode, int ReverseXFlag, int ReverseYFlag)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawRotaGraphFast3(x, y, cx, cy, ExtRateX, ExtRateY, Angle, GrHandle, TRUE, ReverseXFlag, ReverseYFlag);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

int DrawModiGraphToZBuffer(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, int GrHandle, int WriteZMode)
{
	DrawSetting_ZBufferDrawBegin(WriteZMode);
	DrawModiGraph(x1, y1, x2, y2, x3, y3, x4, y4, GrHandle, TRUE);
	DrawSetting_ZBufferDrawEnd();
	return 0;
}

