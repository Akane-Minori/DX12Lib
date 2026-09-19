#include "primitive.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include <cmath>
#include "primitive_internal.h"

// ------------------------------------------------------------------------------------------------
// 16進数を配列に変換
// ------------------------------------------------------------------------------------------------
static void ColorToFloat4(unsigned int Color, float out[4])
{
	out[0] = ((Color >> 16) & 0xFF) / 255.0f;
	out[1] = ((Color >> 8) & 0xFF) / 255.0f;
	out[2] = (Color & 0xFF) / 255.0f;
	out[3] = 1.0f;
	if (DrawSetting_GetBlendMode() == DX_BLENDMODE_ALPHA)
		out[3] = DrawSetting_GetBlendParam() / 255.0f;
}


// ------------------------------------------------------------------------------------------------
// 図形バッチに頂点を積む
// ------------------------------------------------------------------------------------------------
void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, bool useAlpha)
{
	bool needFlush = (g_BatchKind != BatchKind::Triangle) || (g_BatchUseAlpha != useAlpha)
		|| (g_TriangleVertices.size() + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Triangle;
	g_BatchUseAlpha = useAlpha;
	g_TriangleVertices.insert(g_TriangleVertices.end(), vertices, vertices + vertexCount);
}

void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, bool useAlpha)
{
	bool needFlush = (g_BatchKind != BatchKind::Line) || (g_BatchUseAlpha != useAlpha)
		|| (g_LineVertices.size() + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Line;
	g_BatchUseAlpha = useAlpha;
	g_LineVertices.insert(g_LineVertices.end(), vertices, vertices + vertexCount);
}


// ------------------------------------------------------------------------------------------------
// 線を描画
// ------------------------------------------------------------------------------------------------
int DrawLine(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness)
{
	float c[4]; ColorToFloat4(Color, c);
	float nx1, ny1, nx2, ny2;
	Graphic_ScreenToNDC((float)x1, (float)y1, nx1, ny1);
	Graphic_ScreenToNDC((float)x2, (float)y2, nx2, ny2);

	bool useAlpha = (DrawSetting_GetBlendMode() == DX_BLENDMODE_ALPHA);
	ColorVertex2D verts[2] = {
		{ nx1, ny1, c[0], c[1], c[2], c[3] },
		{ nx2, ny2, c[0], c[1], c[2], c[3] },
	};
	GraphicPrimitive_PushLines(verts, 2, useAlpha);
	// Thicknessは未対応(常に1px)
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 箱を描画
// ------------------------------------------------------------------------------------------------
int DrawBox(int x1, int y1, int x2, int y2, unsigned int Color, int FillFlag, int LineThickness)
{
	if (FillFlag)
	{
		float c[4]; ColorToFloat4(Color, c);
		float nx1, ny1, nx2, ny2;
		Graphic_ScreenToNDC((float)x1, (float)y1, nx1, ny1);
		Graphic_ScreenToNDC((float)x2, (float)y2, nx2, ny2);

		bool useAlpha = (DrawSetting_GetBlendMode() == DX_BLENDMODE_ALPHA);
		ColorVertex2D verts[6] = {
			{ nx1, ny1, c[0], c[1], c[2], c[3] },
			{ nx2, ny1, c[0], c[1], c[2], c[3] },
			{ nx1, ny2, c[0], c[1], c[2], c[3] },
			{ nx2, ny1, c[0], c[1], c[2], c[3] },
			{ nx2, ny2, c[0], c[1], c[2], c[3] },
			{ nx1, ny2, c[0], c[1], c[2], c[3] },
		};
		GraphicPrimitive_PushTriangles(verts, 6, useAlpha);
	}
	else
	{
		DrawLine(x1, y1, x2, y1, Color, LineThickness);
		DrawLine(x2, y1, x2, y2, Color, LineThickness);
		DrawLine(x2, y2, x1, y2, Color, LineThickness);
		DrawLine(x1, y2, x1, y1, Color, LineThickness);
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 点を描画
// ------------------------------------------------------------------------------------------------
int DrawPixel(int x, int y, unsigned int Color)
{
	return DrawBox(x, y, x + 1, y + 1, Color, TRUE);
}

// ------------------------------------------------------------------------------------------------
// 三角形を描画
// ------------------------------------------------------------------------------------------------
int DrawTriangle(int x1, int y1, int x2, int y2, int x3, int y3, unsigned int Color, int FillFlag)
{
	if (FillFlag)
	{
		float c[4]; ColorToFloat4(Color, c);
		float n1x, n1y, n2x, n2y, n3x, n3y;
		Graphic_ScreenToNDC((float)x1, (float)y1, n1x, n1y);
		Graphic_ScreenToNDC((float)x2, (float)y2, n2x, n2y);
		Graphic_ScreenToNDC((float)x3, (float)y3, n3x, n3y);

		bool useAlpha = (DrawSetting_GetBlendMode() == DX_BLENDMODE_ALPHA);
		ColorVertex2D verts[3] = {
			{ n1x, n1y, c[0], c[1], c[2], c[3] },
			{ n2x, n2y, c[0], c[1], c[2], c[3] },
			{ n3x, n3y, c[0], c[1], c[2], c[3] },
		};
		GraphicPrimitive_PushTriangles(verts, 3, useAlpha);
	}
	else
	{
		DrawLine(x1, y1, x2, y2, Color);
		DrawLine(x2, y2, x3, y3, Color);
		DrawLine(x3, y3, x1, y1, Color);
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 円を描画
// ------------------------------------------------------------------------------------------------
int DrawCircle(int x, int y, int r, unsigned int Color, int FillFlag, int LineThickness)
{
	const int Segments = 32;
	float prevX = (float)(x + r);
	float prevY = (float)y;

	for (int i = 1; i <= Segments; ++i)
	{
		double angle = (2.0 * 3.14159265358979 * i) / Segments;
		float curX = x + r * (float)cos(angle);
		float curY = y + r * (float)sin(angle);

		if (FillFlag)
			DrawTriangle(x, y, (int)prevX, (int)prevY, (int)curX, (int)curY, Color, TRUE);
		else
			DrawLine((int)prevX, (int)prevY, (int)curX, (int)curY, Color, LineThickness);

		prevX = curX;
		prevY = curY;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 楕円を描画
// ------------------------------------------------------------------------------------------------
int DrawOval(int x, int y, int rx, int ry, unsigned int Color, int FillFlag, int LineThickness)
{
	const int Segments = 32;
	float prevX = (float)(x + rx);
	float prevY = (float)y;

	for (int i = 1; i <= Segments; ++i)
	{
		double angle = (2.0 * 3.14159265358979 * i) / Segments;
		float curX = x + rx * (float)cos(angle);
		float curY = y + ry * (float)sin(angle);

		if (FillFlag)
			DrawTriangle(x, y, (int)prevX, (int)prevY, (int)curX, (int)curY, Color, TRUE);
		else
			DrawLine((int)prevX, (int)prevY, (int)curX, (int)curY, Color, LineThickness);

		prevX = curX;
		prevY = curY;
	}
	return 0;
}
