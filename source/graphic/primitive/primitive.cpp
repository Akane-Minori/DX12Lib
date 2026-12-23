#include "primitive.h"
#include "../image/image_internal.h"    // PolyDraw2D
#include "../3d/3d_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include <cmath>
#include <cstring>
#include <vector>
#include "primitive_internal.h"
#include "../3d/camera/camera_internal.h"

// ------------------------------------------------------------------------------------------------
// 16進数を配列に変換
// ------------------------------------------------------------------------------------------------
// 0〜255 を 255 で割った値の表( 描画のたびに割り算をしない。値は、割り算の結果と同じ )
struct Div255Table
{
	float Value[256];
	Div255Table() { for (int i = 0; i < 256; i++) Value[i] = i / 255.0f; }
};
static const Div255Table g_Div255;

static void ColorToFloat4(unsigned int Color, float out[4])
{
	// 明るさ( SetDrawBright )を RGB に掛ける
	int brightRed = 255, brightGreen = 255, brightBlue = 255;
	DrawSetting_GetBright(&brightRed, &brightGreen, &brightBlue);
	out[0] = g_Div255.Value[(Color >> 16) & 0xFF] * (brightRed / 255.0f);
	out[1] = g_Div255.Value[(Color >> 8) & 0xFF] * (brightGreen / 255.0f);
	out[2] = g_Div255.Value[Color & 0xFF] * (brightBlue / 255.0f);
	out[3] = DrawSetting_GetBlendAlpha();
}


// ------------------------------------------------------------------------------------------------
// 図形バッチに頂点を積む
// ------------------------------------------------------------------------------------------------
// 頂点を積む前の、バッチの切り替え
static void PrepareTriangleBatch(size_t vertexCount, int blend, int cull)
{
	const int alphaTest = DrawSetting_GetAlphaTestKey();
	bool needFlush = (g_BatchKind != BatchKind::Triangle) || (g_BatchBlend != blend) || (g_BatchAlphaTest != alphaTest) || (g_BatchCull != cull)
		|| (g_TriangleBatchCount + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Triangle;
	g_BatchCull = cull;
	g_BatchBlend = blend;
	g_BatchAlphaTest = alphaTest;
}

static void PrepareLineBatch(size_t vertexCount, int blend)
{
	const int alphaTest = DrawSetting_GetAlphaTestKey();
	bool needFlush = (g_BatchKind != BatchKind::Line) || (g_BatchBlend != blend) || (g_BatchAlphaTest != alphaTest)
		|| (g_LineBatchCount + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Line;
	g_BatchBlend = blend;
	g_BatchAlphaTest = alphaTest;
}

// 頂点を vertexCount 個、バッチに足す。書き込み先( GPU のバッファ )を返す。このフレームの領域が一杯なら nullptr( 個数は数える )
ColorVertex2D* GraphicPrimitive_ReserveTriangles(size_t vertexCount, int blend, int cull)
{
	PrepareTriangleBatch(vertexCount, blend, cull);
	const UINT index = g_TriangleVBUsed + g_TriangleBatchCount;
	g_TriangleBatchCount += (UINT)vertexCount;
	if (index + vertexCount > (g_FrameSlot + 1) * MaxFrameTriangleVertexCount) return nullptr;
	return g_pTriangleVBMapped + index;
}

ColorVertex2D* GraphicPrimitive_ReserveLines(size_t vertexCount, int blend)
{
	PrepareLineBatch(vertexCount, blend);
	const UINT index = g_LineVBUsed + g_LineBatchCount;
	g_LineBatchCount += (UINT)vertexCount;
	if (index + vertexCount > (g_FrameSlot + 1) * MaxFrameLineVertexCount) return nullptr;
	return g_pLineVBMapped + index;
}

void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, int blend)
{
	ColorVertex2D* dst = GraphicPrimitive_ReserveTriangles(vertexCount, blend);
	if (dst != nullptr) std::memcpy(dst, vertices, sizeof(ColorVertex2D) * vertexCount);
}

void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, int blend)
{
	ColorVertex2D* dst = GraphicPrimitive_ReserveLines(vertexCount, blend);
	if (dst != nullptr) std::memcpy(dst, vertices, sizeof(ColorVertex2D) * vertexCount);
}


// 共通の部品( 図形を GPU のバッファへ直接書く。vector を使わない )
static inline ColorVertex2D* WriteColorRect(ColorVertex2D* d, float x1, float y1, float x2, float y2, const float c[4])
{
	float nx1, ny1, nx2, ny2;
	Graphic_ScreenToNDC(x1, y1, nx1, ny1);
	Graphic_ScreenToNDC(x2, y2, nx2, ny2);
	d[0] = { nx1, ny1, c[0], c[1], c[2], c[3] };
	d[1] = { nx2, ny1, c[0], c[1], c[2], c[3] };
	d[2] = { nx1, ny2, c[0], c[1], c[2], c[3] };
	d[3] = { nx2, ny2, c[0], c[1], c[2], c[3] };
	d[4] = { nx1, ny2, c[0], c[1], c[2], c[3] };
	d[5] = { nx2, ny1, c[0], c[1], c[2], c[3] };
	return d + 6;
}

// DrawLine と同じ座標の補正をして、線1本分( 2頂点 )を作る。始点と終点が同じなら false( 何も描かない )
static inline bool MakeLineVerts(int x1, int y1, int x2, int y2, const float c[4], ColorVertex2D out[2])
{
	if (x1 == x2 && y1 == y2) return false;
	float fx1 = (float)x1 + 0.5f, fy1 = (float)y1 + 0.5f;
	float fx2 = (float)x2 + 0.5f, fy2 = (float)y2 + 0.5f;
	if (x1 == x2)
	{
		const float d = (y1 < y2) ? -0.1f : 0.1f;
		fy1 += d; fy2 += d;
	}
	if (y1 == y2)
	{
		const float d = (x1 < x2) ? -0.1f : 0.1f;
		fx1 += d; fx2 += d;
	}
	float nx1, ny1, nx2, ny2;
	Graphic_ScreenToNDC(fx1, fy1, nx1, ny1);
	Graphic_ScreenToNDC(fx2, fy2, nx2, ny2);
	out[0] = { nx1, ny1, c[0], c[1], c[2], c[3] };
	out[1] = { nx2, ny2, c[0], c[1], c[2], c[3] };
	return true;
}

// 折れ線( 閉じた多角形の枠 )を、1回の Reserve でまとめて積む。pts は {x,y} の並び、n は頂点数( 最大 4 )
static void DrawClosedOutline(const int (*pts)[2], int n, unsigned int Color)
{
	float c[4]; ColorToFloat4(Color, c);
	ColorVertex2D tmp[8];
	int count = 0;
	for (int i = 0; i < n; i++)
	{
		const int j = (i + 1) % n;
		if (MakeLineVerts(pts[i][0], pts[i][1], pts[j][0], pts[j][1], c, tmp + count)) count += 2;
	}
	if (count == 0) return;
	ColorVertex2D* dst = GraphicPrimitive_ReserveLines((size_t)count, DrawSetting_GetRenderBlend(false));
	if (dst != nullptr) std::memcpy(dst, tmp, sizeof(ColorVertex2D) * count);	// tmp はスタック上の小さな配列( ヒープなし )
}


// ------------------------------------------------------------------------------------------------
// 線を描画
// ------------------------------------------------------------------------------------------------
int DrawLine(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness)
{
	// 本家は、始点と終点が同じなら何も描かない
	if (x1 == x2 && y1 == y2) return 0;

	// 本家は、画素の中心( +0.5 )を通す。縦線と横線は、終点の画素を描かないよう 0.1 だけ補正する
	float fx1 = (float)x1 + 0.5f, fy1 = (float)y1 + 0.5f;
	float fx2 = (float)x2 + 0.5f, fy2 = (float)y2 + 0.5f;
	if (x1 == x2)
	{
		const float d = (y1 < y2) ? -0.1f : 0.1f;
		fy1 += d; fy2 += d;
	}
	if (y1 == y2)
	{
		const float d = (x1 < x2) ? -0.1f : 0.1f;
		fx1 += d; fx2 += d;
	}

	float c[4]; ColorToFloat4(Color, c);
	float nx1, ny1, nx2, ny2;
	Graphic_ScreenToNDC(fx1, fy1, nx1, ny1);
	Graphic_ScreenToNDC(fx2, fy2, nx2, ny2);

	const int blend = DrawSetting_GetRenderBlend(false);
	// 一時配列を使わず、GPU のバッファに直接書く
	ColorVertex2D* verts = GraphicPrimitive_ReserveLines(2, blend);
	if (verts != nullptr)
	{
		verts[0] = { nx1, ny1, c[0], c[1], c[2], c[3] };
		verts[1] = { nx2, ny2, c[0], c[1], c[2], c[3] };
	}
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

		const int blend = DrawSetting_GetRenderBlend(false);
		// 一時配列を使わず、GPU のバッファに直接書く
		ColorVertex2D* verts = GraphicPrimitive_ReserveTriangles(6, blend);
		if (verts != nullptr)
		{
			verts[0] = { nx1, ny1, c[0], c[1], c[2], c[3] };
			verts[1] = { nx2, ny1, c[0], c[1], c[2], c[3] };
			verts[2] = { nx1, ny2, c[0], c[1], c[2], c[3] };
			verts[3] = { nx2, ny1, c[0], c[1], c[2], c[3] };
			verts[4] = { nx2, ny2, c[0], c[1], c[2], c[3] };
			verts[5] = { nx1, ny2, c[0], c[1], c[2], c[3] };
		}
	}
	else
	{
		// 本家は、枠を DrawLineBox に任せる
		return DrawLineBox(x1, y1, x2, y2, Color, LineThickness);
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

		const int blend = DrawSetting_GetRenderBlend(false);
		ColorVertex2D* verts = GraphicPrimitive_ReserveTriangles(3, blend);
		if (verts != nullptr)
		{
			verts[0] = { n1x, n1y, c[0], c[1], c[2], c[3] };
			verts[1] = { n2x, n2y, c[0], c[1], c[2], c[3] };
			verts[2] = { n3x, n3y, c[0], c[1], c[2], c[3] };
		}
	}
	else
	{
		const int pts[3][2] = { { x1, y1 }, { x2, y2 }, { x3, y3 } };
		DrawClosedOutline(pts, 3, Color);	// 3辺を、1回の Reserve で積む
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 円を描画
// ------------------------------------------------------------------------------------------------
// 円の横線を1本、線のバッチ用の配列に足す。画素 x1 ～ x2( 両端を含む )が塗られる( 座標のずらし方は、本家と同じ )
static void AddCircleSpan(std::vector<ColorVertex2D>& out, int x1, int x2, int y, const float c[4])
{
	float nx1, ny1, nx2, ny2;
	Graphic_ScreenToNDC((float)x1 + 0.1f, (float)y + 0.2f, nx1, ny1);
	Graphic_ScreenToNDC((float)(x2 + 1) + 0.1f, (float)y + 0.2f, nx2, ny2);
	const ColorVertex2D v[2] = {
		{ nx1, ny1, c[0], c[1], c[2], c[3] },
		{ nx2, ny2, c[0], c[1], c[2], c[3] },
	};
	out.insert(out.end(), v, v + 2);
}

// 円を、本家( D3D11 版の DrawCircle )と同じ、整数の手順で作る
//   塗りつぶし：横線を並べる。同じ行は、2回描かない
//   枠：点を打つ( 長さ 1 の横線にする )。同じ点が重なるのも、本家と同じ
static void DrawCirclePixels(int x, int y, int r, unsigned int Color, bool fill)
{
	const int width = g_CurrentTargetWidth;
	const int height = g_CurrentTargetHeight;
	float c[4]; ColorToFloat4(Color, c);
	const int blend = DrawSetting_GetRenderBlend(false);

	// 毎回の確保を避けるために、使い回す
	static std::vector<ColorVertex2D> verts;
	static std::vector<char> rowDrawn;
	verts.clear();
	if (fill) rowDrawn.assign((size_t)height, 0);

	// 溜まった頂点を、図形のバッチに積む
	auto push = [&]()
	{
		if (!verts.empty()) GraphicPrimitive_PushLines(verts.data(), verts.size(), blend);
		verts.clear();
	};
	auto span = [&](int x1, int x2, int y1)
	{
		if (x2 < 0 || x1 >= width || y1 < 0 || y1 >= height || rowDrawn[(size_t)y1]) return;
		rowDrawn[(size_t)y1] = 1;
		AddCircleSpan(verts, x1 < 0 ? 0 : x1, x2 > width - 1 ? width - 1 : x2, y1, c);
		if (verts.size() >= 2000) push();
	};
	auto point = [&](int px, int py)
	{
		if (px < 0 || px >= width || py < 0 || py >= height) return;
		AddCircleSpan(verts, px, px, py, c);
		if (verts.size() >= 2000) push();
	};

	int dx = r, dy = 0, f = -2 * r + 3;

	// 最初の行( 点 )
	if (fill)
	{
		span(x - dx, x + dx, y + dy);
	}
	else
	{
		point(x - dx, y + dy);
		point(x + dx, y + dy);
		point(x + dy, y + dx);
		point(x + dy, y - dx);
	}
	if (f >= 0)
	{
		if (fill)
		{
			span(x - dy, x + dy, y + dx);
			span(x - dy, x + dy, y - dx);
		}
		dx--;
		f -= 4 * dx;
	}
	dy++;
	f += 4 * dy + 2;

	while (dx >= dy)
	{
		if (fill)
		{
			span(x - dx, x + dx, y + dy);
			span(x - dx, x + dx, y - dy);
		}
		else
		{
			point(x - dx, y + dy);
			point(x + dx, y + dy);
			point(x + dy, y + dx);
			point(x - dy, y + dx);
			point(x + dx, y - dy);
			point(x - dx, y - dy);
			point(x + dy, y - dx);
			point(x - dy, y - dx);
		}
		if (f >= 0)
		{
			if (fill)
			{
				span(x - dy, x + dy, y + dx);
				span(x - dy, x + dy, y - dx);
			}
			dx--;
			f -= 4 * dx;
		}
		dy++;
		f += 4 * dy + 2;
	}
	push();
}

int DrawCircle(int x, int y, int r, unsigned int Color, int FillFlag, int LineThickness)
{
	if (r < 0) return 0;
	// 太さ 2 以上の枠は未対応( 1 の太さで描く )
	(void)LineThickness;
	DrawCirclePixels(x, y, r, Color, FillFlag != 0);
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


// ------------------------------------------------------------------------------------------------
// 塗りつぶしの四角を描画
// ------------------------------------------------------------------------------------------------
int DrawFillBox(int x1, int y1, int x2, int y2, unsigned int Color)
{
	int b;
	if (x1 > x2) { b = x1; x1 = x2; x2 = b; }
	if (y1 > y2) { b = y1; y1 = y2; y2 = b; }
	float c[4]; ColorToFloat4(Color, c);
	ColorVertex2D* d = GraphicPrimitive_ReserveTriangles(6, DrawSetting_GetRenderBlend(false));
	if (d != nullptr) WriteColorRect(d, (float)x1, (float)y1, (float)x2, (float)y2, c);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 四角の枠を描画( 太さ指定あり )
// ------------------------------------------------------------------------------------------------
int DrawLineBox(int x1, int y1, int x2, int y2, unsigned int Color, int Thickness)
{
	if (x1 > x2 || y1 > y2)
	{
		int bx = x1, by = y1;
		x1 = x2; y1 = y2;
		x2 = bx; y2 = by;
	}
	const float fx1 = (float)x1, fy1 = (float)y1, fx2 = (float)x2, fy2 = (float)y2;
	float c[4]; ColorToFloat4(Color, c);

	ColorVertex2D* d = GraphicPrimitive_ReserveTriangles(24, DrawSetting_GetRenderBlend(false));
	if (d == nullptr) return 0;

	if (Thickness <= 1)
	{
		d = WriteColorRect(d, fx1,        fy1,        fx2,        fy1 + 1.0f, c);	// 上
		d = WriteColorRect(d, fx2 - 1.0f, fy1 + 1.0f, fx2,        fy2,        c);	// 右
		d = WriteColorRect(d, fx1,        fy1 + 1.0f, fx1 + 1.0f, fy2,        c);	// 左
		d = WriteColorRect(d, fx1 + 1.0f, fy2 - 1.0f, fx2 - 1.0f, fy2,        c);	// 下
	}
	else
	{
		float OutT, InT;
		if (Thickness & 1) { OutT = (float)(Thickness >> 1);       InT = (float)((Thickness >> 1) + 1); }
		else               { OutT = (float)((Thickness >> 1) - 1); InT = (float)((Thickness >> 1) + 1); }
		d = WriteColorRect(d, fx1 - OutT, fy1 - OutT, fx2 + OutT, fy1 + InT,  c);	// 上
		d = WriteColorRect(d, fx2 - InT,  fy1 + InT,  fx2 + OutT, fy2 + OutT, c);	// 右
		d = WriteColorRect(d, fx1 - OutT, fy1 + InT,  fx1 + InT,  fy2 + OutT, c);	// 左
		d = WriteColorRect(d, fx1 + InT,  fy2 - InT,  fx2 - InT,  fy2 + OutT, c);	// 下
	}
	return 0;
}


// ------------------------------------------------------------------------------------------------
// 四角形(頂点4つ)を描画
// ------------------------------------------------------------------------------------------------
int DrawQuadrangle(int x1, int y1, int x2, int y2, int x3, int y3, int x4, int y4, unsigned int Color, int FillFlag)
{
	// 塗り：三角形2個( 頂点 1,2,4 と 3,4,2 )。線：辺 1→2→3→4→1 を DrawLine で描く
	if (FillFlag)
	{
		float c[4]; ColorToFloat4(Color, c);
		float n1x, n1y, n2x, n2y, n3x, n3y, n4x, n4y;
		Graphic_ScreenToNDC((float)x1, (float)y1, n1x, n1y);
		Graphic_ScreenToNDC((float)x2, (float)y2, n2x, n2y);
		Graphic_ScreenToNDC((float)x3, (float)y3, n3x, n3y);
		Graphic_ScreenToNDC((float)x4, (float)y4, n4x, n4y);
		const ColorVertex2D verts[6] = {
			{ n1x, n1y, c[0], c[1], c[2], c[3] },
			{ n2x, n2y, c[0], c[1], c[2], c[3] },
			{ n4x, n4y, c[0], c[1], c[2], c[3] },
			{ n3x, n3y, c[0], c[1], c[2], c[3] },
			{ n4x, n4y, c[0], c[1], c[2], c[3] },
			{ n2x, n2y, c[0], c[1], c[2], c[3] },
		};
		GraphicPrimitive_PushTriangles(verts, 6, DrawSetting_GetRenderBlend(false));
	}
	else
	{
		const int pts[4][2] = { { x1, y1 }, { x2, y2 }, { x3, y3 }, { x4, y4 } };
		DrawClosedOutline(pts, 4, Color);
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 楕円( 32角形 )を、float の中心と半径で描画する( DrawOval と同じ分割数。DrawOval_Rect と DrawRoundRect の内部用 )
// ------------------------------------------------------------------------------------------------
static void DrawOvalF32(float cx, float cy, float rx, float ry, unsigned int Color, int FillFlag)
{
	const int Segments = 32;
	float c[4]; ColorToFloat4(Color, c);
	const int blend = DrawSetting_GetRenderBlend(false);
	ColorVertex2D* d = FillFlag ? GraphicPrimitive_ReserveTriangles(Segments * 3, blend)
	                            : GraphicPrimitive_ReserveLines(Segments * 2, blend);
	if (d == nullptr) return;

	float ncx = 0.0f, ncy = 0.0f;
	if (FillFlag) Graphic_ScreenToNDC(cx, cy, ncx, ncy);

	float px = cx + rx, py = cy;
	for (int i = 1; i <= Segments; ++i)
	{
		const double angle = (2.0 * 3.14159265358979 * i) / Segments;
		const float curX = cx + rx * (float)cos(angle);
		const float curY = cy + ry * (float)sin(angle);
		float nx0, ny0, nx1, ny1;
		Graphic_ScreenToNDC(px, py, nx0, ny0);
		Graphic_ScreenToNDC(curX, curY, nx1, ny1);
		if (FillFlag)
		{
			*d++ = { ncx, ncy, c[0], c[1], c[2], c[3] };
			*d++ = { nx0, ny0, c[0], c[1], c[2], c[3] };
			*d++ = { nx1, ny1, c[0], c[1], c[2], c[3] };
		}
		else
		{
			*d++ = { nx0, ny0, c[0], c[1], c[2], c[3] };
			*d++ = { nx1, ny1, c[0], c[1], c[2], c[3] };
		}
		px = curX;
		py = curY;
	}
}

// ------------------------------------------------------------------------------------------------
// 四角に内接する楕円を描画( 囲む範囲は [x1,x2) x [y1,y2) )
// ------------------------------------------------------------------------------------------------
int DrawOval_Rect(int x1, int y1, int x2, int y2, unsigned int Color, int FillFlag)
{
	// 本家は、幅・高さの半分が 0 になる大きさ( 1px )だと、何も描かない
	if (x1 >= x2 || y1 >= y2) return 0;
	const int w = x2 - x1, h = y2 - y1;
	if (w / 2 == 0 || h / 2 == 0) return -1;
	DrawOvalF32((x1 + x2) * 0.5f, (y1 + y2) * 0.5f, w * 0.5f, h * 0.5f, Color, FillFlag);
	return 0;
}

// 描画範囲を元に戻す( full：描画先全体のままだった )
static void RestoreDrawArea(bool full, const RECT& backup)
{
	if (full)
	{
		FlushCurrentBatch();
		DrawSetting_ResetDrawArea();
		Screen_ApplyScissor();
	}
	else
	{
		SetDrawArea(backup.left, backup.top, backup.right, backup.bottom);
	}
}

// ------------------------------------------------------------------------------------------------
// 角の丸い四角形を描画
// ------------------------------------------------------------------------------------------------
int DrawRoundRect(int x1, int y1, int x2, int y2, int rx, int ry, unsigned int Color, int FillFlag)
{
	// 塗り：DrawBox 3個( 中央、左、右 )。線：描画範囲を絞って DrawBox の枠を3回。
	// 4隅：描画範囲を角に絞って、楕円を描く( 中心は右が x2-rx-1、下が y2-ry-1 )。
	// ※ 線の3回は、本家と同じく元の描画範囲と重ねずに SetDrawArea する( 範囲の外にもはみ出る )
	// 2D の変換行列があるときは、本家と同じく AA 版で描く
	MATRIX matrix2D;
	if (Camera_Get2DMatrix(&matrix2D))
		return DrawRoundRectAA((float)x1, (float)y1, (float)x2, (float)y2, (float)rx, (float)ry, 16, Color, FillFlag, 1.0f);

	// 元の描画範囲を保存( 描画先全体のままなら full )
	RECT backup = { 0, 0, 0, 0 };
	const bool full = !DrawSetting_GetDrawArea(&backup);

	if (rx <= 0) rx = 1;
	if (ry <= 0) ry = 1;
	int t;
	if (x2 < x1) { t = x1; x1 = x2; x2 = t; }
	if (y2 < y1) { t = y1; y1 = y2; y2 = t; }
	if (rx * 2 > x2 - x1) rx = (x2 - x1) / 2;
	if (ry * 2 > y2 - y1) ry = (y2 - y1) / 2;

	if (FillFlag)
	{
		DrawBox(x1 + rx, y1,      x2 - rx, y2,      Color, TRUE, 1);
		DrawBox(x1,      y1 + ry, x1 + rx, y2 - ry, Color, TRUE, 1);
		DrawBox(x2 - rx, y1 + ry, x2,      y2 - ry, Color, TRUE, 1);
	}
	else
	{
		SetDrawArea(x1 + rx, y1,      x2 - rx, y2);      DrawBox(x1, y1, x2, y2, Color, FALSE, 1);
		SetDrawArea(x1,      y1 + ry, x1 + rx, y2 - ry); DrawBox(x1, y1, x2, y2, Color, FALSE, 1);
		SetDrawArea(x2 - rx, y1 + ry, x2,      y2 - ry); DrawBox(x1, y1, x2, y2, Color, FALSE, 1);
		RestoreDrawArea(full, backup);
	}

	// 4隅( 左上、右上、左下、右下 )：描画範囲( l,t,r,b )と、楕円の中心( ox,oy )
	const struct { int l, t, r, b, ox, oy; } corners[4] = {
		{ x1,      y1,      x1 + rx, y1 + ry, x1 + rx,     y1 + ry     },
		{ x2 - rx, y1,      x2,      y1 + ry, x2 - rx - 1, y1 + ry     },
		{ x1,      y2 - ry, x1 + rx, y2,      x1 + rx,     y2 - ry - 1 },
		{ x2 - rx, y2 - ry, x2,      y2,      x2 - rx - 1, y2 - ry - 1 },
	};
	for (int i = 0; i < 4; i++)
	{
		int l = corners[i].l, tp = corners[i].t, r = corners[i].r, b = corners[i].b;
		// 元の描画範囲と重なる所だけにする
		if (!full)
		{
			if (l  < backup.left)   l  = backup.left;
			if (tp < backup.top)    tp = backup.top;
			if (r  > backup.right)  r  = backup.right;
			if (b  > backup.bottom) b  = backup.bottom;
		}
		if (r < l) r = l;
		if (b < tp) b = tp;
		if (SetDrawArea(l, tp, r, b) != 0) break;
		// 本家の楕円は、中心から rx 先の画素まで塗る( 画素の中心で数える )ので、float では +0.5 ずつ広げる
		if (rx > 0 && ry > 0) DrawOvalF32(corners[i].ox + 0.5f, corners[i].oy + 0.5f, rx + 0.5f, ry + 0.5f, Color, FillFlag);
	}

	// 描画範囲を元に戻す
	RestoreDrawArea(full, backup);
	return 0;
}


// ------------------------------------------------------------------------------------------------
// 点・線・四角の集合の共通：色( 0xRRGGBB )と pal( α )を、頂点の色にする
// ------------------------------------------------------------------------------------------------
static void SetColorPal(unsigned int Color, int pal, float c[4])
{
	// 本家と同じく、SetDrawBright も、ブレンドのパラメータも使わない( α は pal の下位8ビット )
	c[0] = ((Color >> 16) & 0xFF) / 255.0f;
	c[1] = ((Color >> 8) & 0xFF) / 255.0f;
	c[2] = (Color & 0xFF) / 255.0f;
	c[3] = (pal & 0xFF) / 255.0f;
}

// 一度に積む数( 1回のバッチの上限 MaxPrimitiveVertexCount を超えないようにする )
static const int SetDrawChunk = 8192;

// ------------------------------------------------------------------------------------------------
// 点の集合を描画( 本家は点として描く。ここでは、同じ画素の 1x1 の四角にする )
// ------------------------------------------------------------------------------------------------
int DrawPixelSet(const POINTDATA* PointData, int Num)
{
	if (Num <= 0) return 0;
	if (PointData == NULL) return -1;
	const int blend = DrawSetting_GetRenderBlend(false);
	for (int i = 0; i < Num; i += SetDrawChunk)
	{
		const int n = (Num - i) < SetDrawChunk ? (Num - i) : SetDrawChunk;
		ColorVertex2D* d = GraphicPrimitive_ReserveTriangles((size_t)n * 6, blend);
		if (d == nullptr) continue;
		for (int j = 0; j < n; j++)
		{
			const POINTDATA& p = PointData[i + j];
			float c[4]; SetColorPal(p.color, p.pal, c);
			d = WriteColorRect(d, (float)p.x, (float)p.y, (float)p.x + 1.0f, (float)p.y + 1.0f, c);
		}
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 線の集合を描画
// ------------------------------------------------------------------------------------------------
int DrawLineSet(const LINEDATA* LineData, int Num)
{
	if (Num <= 0) return 0;
	if (LineData == NULL) return -1;
	const int blend = DrawSetting_GetRenderBlend(false);
	for (int i = 0; i < Num; i += SetDrawChunk)
	{
		const int n = (Num - i) < SetDrawChunk ? (Num - i) : SetDrawChunk;
		ColorVertex2D* d = GraphicPrimitive_ReserveLines((size_t)n * 2, blend);
		if (d == nullptr) continue;
		for (int j = 0; j < n; j++)
		{
			const LINEDATA& l = LineData[i + j];
			float c[4]; SetColorPal(l.color, l.pal, c);
			const float fx1 = (float)l.x1, fy1 = (float)l.y1;
			float fx2 = (float)l.x2, fy2 = (float)l.y2;
			if (l.x1 == l.x2) fy2 += l.y2 > l.y1 ? -0.1f : 0.1f;
			if (l.y1 == l.y2) fx2 += l.x2 > l.x1 ? -0.1f : 0.1f;
			float nx1, ny1, nx2, ny2;
			Graphic_ScreenToNDC(fx1, fy1, nx1, ny1);
			Graphic_ScreenToNDC(fx2, fy2, nx2, ny2);
			*d++ = { nx1, ny1, c[0], c[1], c[2], c[3] };
			*d++ = { nx2, ny2, c[0], c[1], c[2], c[3] };
		}
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 四角( 塗りつぶし )の集合を描画
// ------------------------------------------------------------------------------------------------
int DrawBoxSet(const RECTDATA* RectData, int Num)
{
	if (Num <= 0) return 0;
	if (RectData == NULL) return -1;
	const int blend = DrawSetting_GetRenderBlend(false);
	for (int i = 0; i < Num; i += SetDrawChunk)
	{
		const int n = (Num - i) < SetDrawChunk ? (Num - i) : SetDrawChunk;
		ColorVertex2D* d = GraphicPrimitive_ReserveTriangles((size_t)n * 6, blend, Culling_GetDrawMode());
		if (d == nullptr) continue;
		for (int j = 0; j < n; j++)
		{
			const RECTDATA& r = RectData[i + j];
			float c[4]; SetColorPal(r.color, r.pal, c);
			d = WriteColorRect(d, (float)r.x1, (float)r.y1, (float)r.x2, (float)r.y2, c);
		}
	}
	return 0;
}


// ================================================================================================
// アンチエイリアス(AA)付きの図形描画
// ================================================================================================
// ---- AA ここから ----
struct AAVert { float x, y, a; };
typedef std::vector<AAVert> AAVerts;

static const double AA_PI = 3.14159265358979323846;
// 円・楕円の頂点数の上限(本家の CIRCLE_MAX_POSNUM)
static const int AA_MAX_POSNUM = 256;

static void AA_Tri(AAVerts& out, const AAVert& a, const AAVert& b, const AAVert& c)
{
	// 縁を、幅1pxの帯の「頂点アルファ 1→0」でぼかす(本家は専用のぼかしテクスチャを使うので、絵は同じにならない)。
	// 常にアルファ合成のパイプラインで描く(ブレンドモードがNOBLENDでも縁がぼける)。
	// 座標の扱いは本家(D3D11系)に合わせる：線の端点と円・楕円の中心は +0.5、四角・三角形はそのまま。
	out.push_back(a); out.push_back(b); out.push_back(c);
}

static void AA_Quad(AAVerts& out, const AAVert& a, const AAVert& b, const AAVert& c, const AAVert& d)
{
	AA_Tri(out, a, b, c);
	AA_Tri(out, a, c, d);
}

// 閉じた凸図形。m は、各頂点での外向きのずらし方向(pos を掛けた分だけ、外へ動かす)
struct AARing { std::vector<float> x, y, mx, my; };

// 凸多角形から作る(向きは自動で判定。角は、角度に応じて長くなる方向(ミター)にする。長すぎる分は切る)
static void AA_RingFromPolygon(AARing& ring, const float* px, const float* py, int n)
{
	ring.x.assign(px, px + n);
	ring.y.assign(py, py + n);
	ring.mx.assign(n, 0.0f);
	ring.my.assign(n, 0.0f);

	float area2 = 0.0f;
	for (int i = 0; i < n; i++)
	{
		const int j = (i + 1) % n;
		area2 += px[i] * py[j] - px[j] * py[i];
	}
	const float s = (area2 >= 0.0f) ? 1.0f : -1.0f;

	// 辺 i(頂点 i→i+1)の外向きの単位法線
	std::vector<float> nx(n), ny(n);
	for (int i = 0; i < n; i++)
	{
		const int j = (i + 1) % n;
		const float dx = px[j] - px[i], dy = py[j] - py[i];
		const float len = std::sqrt(dx * dx + dy * dy);
		if (len < 1e-6f) { nx[i] = 0.0f; ny[i] = 0.0f; }
		else { nx[i] = s * dy / len; ny[i] = -s * dx / len; }
	}
	for (int i = 0; i < n; i++)
	{
		const int prev = (i + n - 1) % n;
		float d = 1.0f + (nx[prev] * nx[i] + ny[prev] * ny[i]);
		if (d < 1e-3f) d = 1e-3f;
		float mx = (nx[prev] + nx[i]) / d;
		float my = (ny[prev] + ny[i]) / d;
		const float len = std::sqrt(mx * mx + my * my);
		if (len > 4.0f) { mx *= 4.0f / len; my *= 4.0f / len; }
		ring.mx[i] = mx;
		ring.my[i] = my;
	}
}

// n 個の頂点の cos / sin( 角度 0 から )。毎回計算しないよう、n ごとに、初めて使うときに作って残す
struct AATrig { std::vector<float> c, s; };

static const AATrig& AA_GetTrig(int n)
{
	static thread_local AATrig table[AA_MAX_POSNUM + 1];
	AATrig& t = table[n];
	if ((int)t.c.size() != n)
	{
		t.c.resize(n); t.s.resize(n);
		for (int i = 0; i < n; i++)
		{
			const double a = 2.0 * AA_PI * i / n + 0.0;
			t.c[i] = (float)std::cos(a);
			t.s[i] = (float)std::sin(a);
		}
	}
	return t;
}

// 楕円(円)から作る。n 個の頂点を、Angle(ラジアン)から時計回りに並べる
static void AA_RingFromEllipse(AARing& ring, float cx, float cy, float rx, float ry, int n, double angle)
{
	ring.x.resize(n); ring.y.resize(n); ring.mx.resize(n); ring.my.resize(n);
	// 角度 0 のときは、表を使う( 計算は同じ式なので、値は変わらない )
	const AATrig* trig = (angle == 0.0 && n >= 1 && n <= AA_MAX_POSNUM) ? &AA_GetTrig(n) : nullptr;
	for (int i = 0; i < n; i++)
	{
		float c, s;
		if (trig != nullptr)
		{
			c = trig->c[i];
			s = trig->s[i];
		}
		else
		{
			const double a = 2.0 * AA_PI * i / n + angle;
			c = (float)std::cos(a);
			s = (float)std::sin(a);
		}
		ring.x[i] = cx + rx * c;
		ring.y[i] = cy + ry * s;
		// 楕円の外向きの法線
		float mx = c / rx, my = s / ry;
		const float len = std::sqrt(mx * mx + my * my);
		ring.mx[i] = mx / len;
		ring.my[i] = my / len;
	}
}

// 輪郭を pos だけ外へ動かした頂点列(アルファは alpha)
static void AA_Layer(const AARing& r, float pos, float alpha, AAVerts& out)
{
	const size_t n = r.x.size();
	out.clear();
	for (size_t i = 0; i < n; i++)
	{
		AAVert v = { r.x[i] + r.mx[i] * pos, r.y[i] + r.my[i] * pos, alpha };
		out.push_back(v);
	}
}

// 2つの頂点列(同じ個数、閉じている)の間を、四角形でつなぐ
static void AA_Band(AAVerts& out, const AAVerts& A, const AAVerts& B)
{
	const size_t n = A.size();
	for (size_t i = 0; i < n; i++)
	{
		const size_t j = (i + 1) % n;
		AA_Quad(out, A[i], A[j], B[j], B[i]);
	}
}

// 塗りつぶし：外へ inset のところはアルファ0、内へ inset のところはアルファ1(輪郭が、その真ん中)
static void AA_BuildFill(AAVerts& out, const AARing& ring, float inset)
{
	// 呼ぶたびに確保しないよう、使い回す( 関数の中から、この関数は呼ばれない )
	static thread_local AAVerts outer, inner;
	AA_Layer(ring, inset, 0.0f, outer);
	AA_Layer(ring, -inset, 1.0f, inner);
	AA_Band(out, outer, inner);
	for (size_t i = 1; i + 1 < inner.size(); i++) AA_Tri(out, inner[0], inner[i], inner[i + 1]);
}

// 太さ t の帯の断面(中心線からの位置と、アルファ)。t が1未満のときは、細い線をアルファで表す
static void AA_StrokeProfile(float t, float pos[4], float alpha[4])
{
	if (t < 1.0f)
	{
		pos[0] = 1.0f; pos[1] = 0.0f; pos[2] = 0.0f; pos[3] = -1.0f;
		alpha[0] = 0.0f; alpha[1] = t; alpha[2] = t; alpha[3] = 0.0f;
	}
	else
	{
		const float h = t * 0.5f;
		pos[0] = h + 0.5f; pos[1] = h - 0.5f; pos[2] = -h + 0.5f; pos[3] = -h - 0.5f;
		alpha[0] = 0.0f; alpha[1] = 1.0f; alpha[2] = 1.0f; alpha[3] = 0.0f;
	}
}

// 輪郭線(太さ t、輪郭が中心線)
static void AA_BuildStroke(AAVerts& out, const AARing& ring, float t)
{
	float pos[4], alpha[4];
	AA_StrokeProfile(t, pos, alpha);
	static thread_local AAVerts layer[4];
	for (int k = 0; k < 4; k++) AA_Layer(ring, pos[k], alpha[k], layer[k]);
	for (int k = 0; k < 3; k++) AA_Band(out, layer[k], layer[k + 1]);
}

// 線分(太さ t)。端もぼかす。長さが1未満なら描かない(本家と同じ)
static bool AA_BuildLine(AAVerts& out, float x1, float y1, float x2, float y2, float t)
{
	float dx = x2 - x1, dy = y2 - y1;
	const float len = std::sqrt(dx * dx + dy * dy);
	if (len < 1.0f) return false;
	dx /= len; dy /= len;
	const float nx = dy, ny = -dx;

	float pos[4], alpha[4];
	AA_StrokeProfile(t, pos, alpha);
	const float s[4] = { -0.5f, 0.5f, len - 0.5f, len + 0.5f };
	const float as[4] = { 0.0f, 1.0f, 1.0f, 0.0f };

	AAVert g[4][4];
	for (int k = 0; k < 4; k++)
	{
		for (int l = 0; l < 4; l++)
		{
			g[k][l].x = x1 + dx * s[k] + nx * pos[l];
			g[k][l].y = y1 + dy * s[k] + ny * pos[l];
			g[k][l].a = as[k] * alpha[l];
		}
	}
	for (int k = 0; k < 3; k++)
	{
		for (int l = 0; l < 3; l++) AA_Quad(out, g[k][l], g[k + 1][l], g[k + 1][l + 1], g[k][l + 1]);
	}
	return true;
}

// 溜めた頂点を、画面の座標と色に直して、図形バッチへ積む
static void AA_Emit(const AAVerts& v, unsigned int Color)
{
	if (v.empty()) return;
	float c[4];
	ColorToFloat4(Color, c);
	// アンチエイリアスの縁は、NOBLEND でもαで混ぜる
	ColorVertex2D* d = GraphicPrimitive_ReserveTriangles(v.size(), DrawSetting_GetRenderBlend(true));
	if (d == nullptr) return;
	for (size_t i = 0; i < v.size(); i++)
	{
		float nx, ny;
		Graphic_ScreenToNDC(v[i].x, v[i].y, nx, ny);
		d[i] = { nx, ny, c[0], c[1], c[2], c[3] * v[i].a };
	}
}

static int AA_ClampPosnum(int posnum)
{
	if (posnum > AA_MAX_POSNUM) return AA_MAX_POSNUM;
	if (posnum < 3) return 3;
	return posnum;
}
// ---- AA ここまで ----

// ------------------------------------------------------------------------------------------------
// 線を描画( アンチエイリアス付き )
// ------------------------------------------------------------------------------------------------
int DrawLineAA(float x1, float y1, float x2, float y2, unsigned int Color, float Thickness)
{
	if (Thickness <= 0.0f) return 0;
	AAVerts v;
	if (!AA_BuildLine(v, x1 + 0.5f, y1 + 0.5f, x2 + 0.5f, y2 + 0.5f, Thickness)) return 0;
	AA_Emit(v, Color);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 四角を描画( アンチエイリアス付き )
// ------------------------------------------------------------------------------------------------
int DrawBoxAA(float x1, float y1, float x2, float y2, unsigned int Color, int FillFlag, float LineThickness)
{
	if (x1 > x2) { const float t = x1; x1 = x2; x2 = t; }
	if (y1 > y2) { const float t = y1; y1 = y2; y2 = t; }
	const float w = x2 - x1, h = y2 - y1;
	if (w <= 0.0f || h <= 0.0f) return 0;

	const float px[4] = { x1, x2, x2, x1 };
	const float py[4] = { y1, y1, y2, y2 };
	AARing ring;
	AA_RingFromPolygon(ring, px, py, 4);

	AAVerts v;
	if (FillFlag)
	{
		const float inset = std::fmin(0.5f, std::fmin(w, h) * 0.5f);
		AA_BuildFill(v, ring, inset);
	}
	else
	{
		if (LineThickness <= 0.0f) return 0;
		AA_BuildStroke(v, ring, LineThickness);
	}
	AA_Emit(v, Color);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 三角形を描画( アンチエイリアス付き )
// ------------------------------------------------------------------------------------------------
int DrawTriangleAA(float x1, float y1, float x2, float y2, float x3, float y3, unsigned int Color, int FillFlag, float LineThickness)
{
	const float px[3] = { x1, x2, x3 };
	const float py[3] = { y1, y2, y3 };

	// 面積の2倍
	const float area2 = std::fabs((x2 - x1) * (y3 - y1) - (x3 - x1) * (y2 - y1));
	if (area2 < 1e-6f) return 0;
	const float perimeter = std::sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1))
		+ std::sqrt((x3 - x2) * (x3 - x2) + (y3 - y2) * (y3 - y2))
		+ std::sqrt((x1 - x3) * (x1 - x3) + (y1 - y3) * (y1 - y3));

	AARing ring;
	AA_RingFromPolygon(ring, px, py, 3);

	AAVerts v;
	if (FillFlag)
	{
		const float inradius = area2 / perimeter;
		AA_BuildFill(v, ring, std::fmin(0.5f, inradius));
	}
	else
	{
		if (LineThickness <= 0.0f) return 0;
		AA_BuildStroke(v, ring, LineThickness);
	}
	AA_Emit(v, Color);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 円を描画( アンチエイリアス付き )  posnum：円を何角形で描くか(最大256)  Angle：開始の角度(ラジアン)
// ------------------------------------------------------------------------------------------------
int DrawCircleAA(float x, float y, float r, int posnum, unsigned int Color, int FillFlag, float LineThickness, double Angle)
{
	if (r < 0.0f) return 0;
	posnum = AA_ClampPosnum(posnum);
	const float cx = x + 0.5f, cy = y + 0.5f;

	// 呼ぶたびに確保しないよう、使い回す
	static thread_local AARing ring;
	static thread_local AAVerts v;
	v.clear();
	if (!FillFlag && LineThickness > 0.0f && r > LineThickness * 0.5f)
	{
		// 中心線の半径は r
		AA_RingFromEllipse(ring, cx, cy, r, r, posnum, Angle);
		AA_BuildStroke(v, ring, LineThickness);
	}
	else
	{
		// 塗りつぶし(半径 r+0.5)。輪郭で太さが半径以上のときは、太さの分だけ大きい円で塗りつぶす
		float radius = r + 0.5f;
		if (!FillFlag)
		{
			if (LineThickness <= 0.0f) return 0;
			radius = r + LineThickness * 0.5f;
		}
		AA_RingFromEllipse(ring, cx, cy, radius, radius, posnum, Angle);
		AA_BuildFill(v, ring, 0.5f);
	}
	AA_Emit(v, Color);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 楕円を描画( アンチエイリアス付き )
// ------------------------------------------------------------------------------------------------
int DrawOvalAA(float x, float y, float rx, float ry, int posnum, unsigned int Color, int FillFlag, float LineThickness)
{
	if (rx <= 0.0f || ry <= 0.0f) return 0;
	posnum = AA_ClampPosnum(posnum);
	const float cx = x + 0.5f, cy = y + 0.5f;

	// 呼ぶたびに確保しないよう、使い回す
	static thread_local AARing ring;
	static thread_local AAVerts v;
	v.clear();
	if (!FillFlag && LineThickness > 0.0f && std::fmin(rx, ry) > LineThickness * 0.5f)
	{
		AA_RingFromEllipse(ring, cx, cy, rx, ry, posnum, 0.0);
		AA_BuildStroke(v, ring, LineThickness);
	}
	else
	{
		float Rx = rx + 0.5f, Ry = ry + 0.5f;
		if (!FillFlag)
		{
			if (LineThickness <= 0.0f) return 0;
			Rx = rx + LineThickness * 0.5f;
			Ry = ry + LineThickness * 0.5f;
		}
		AA_RingFromEllipse(ring, cx, cy, Rx, Ry, posnum, 0.0);
		AA_BuildFill(v, ring, 0.5f);
	}
	AA_Emit(v, Color);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 指定座標の色を取得する( 描画先の1ピクセルを読み戻す )
// ------------------------------------------------------------------------------------------------
unsigned int GetPixel(int x, int y)
{
	// GPUの完了を待つので、大量に呼ぶと遅い(本家も、描画先をロックして待つので同じ)
	// 戻り値：0xff000000 | R<<16 | G<<8 | B    範囲外・失敗のときは 0xffffffff
	int width = 0, height = 0;
	if (GetDrawScreenSize(&width, &height) < 0) return 0xffffffff;
	if (x < 0 || y < 0 || x >= width || y >= height) return 0xffffffff;

	unsigned char rgba[4];
	if (!Screen_ReadPixel(x, y, rgba)) return 0xffffffff;
	return 0xff000000u | ((unsigned int)rgba[0] << 16) | ((unsigned int)rgba[1] << 8) | (unsigned int)rgba[2];
}

// ２Ｄプリミティブの描画
int DrawPrimitive2D(const VERTEX2D* VertexArray, int VertexNum, int PrimitiveType, int GrHandle, int TransFlag)
{
	return PolyDraw2D(VertexArray, VertexNum, nullptr, false, 0, PrimitiveType, GrHandle, TransFlag);
}
