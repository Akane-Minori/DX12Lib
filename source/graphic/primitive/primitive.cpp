#include "primitive.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../../system/system_internal.h"
#include "../graphic_internal.h"
#include "../screen/screen.h"
#include "../screen/screen_internal.h"
#include <cmath>
#include "primitive_internal.h"

// ------------------------------------------------------------------------------------------------
// 16進数を配列に変換
// ------------------------------------------------------------------------------------------------
static void ColorToFloat4(unsigned int Color, float out[4])
{
	// 明るさ( SetDrawBright )を RGB に掛ける
	int brightRed = 255, brightGreen = 255, brightBlue = 255;
	DrawSetting_GetBright(&brightRed, &brightGreen, &brightBlue);
	out[0] = ((Color >> 16) & 0xFF) / 255.0f * (brightRed / 255.0f);
	out[1] = ((Color >> 8) & 0xFF) / 255.0f * (brightGreen / 255.0f);
	out[2] = (Color & 0xFF) / 255.0f * (brightBlue / 255.0f);
	out[3] = DrawSetting_GetBlendAlpha();
}


// ------------------------------------------------------------------------------------------------
// 図形バッチに頂点を積む
// ------------------------------------------------------------------------------------------------
void GraphicPrimitive_PushTriangles(const ColorVertex2D* vertices, size_t vertexCount, int blend)
{
	const int alphaTest = DrawSetting_GetAlphaTestKey();
	bool needFlush = (g_BatchKind != BatchKind::Triangle) || (g_BatchBlend != blend) || (g_BatchAlphaTest != alphaTest)
		|| (g_TriangleVertices.size() + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Triangle;
	g_BatchBlend = blend;
	g_BatchAlphaTest = alphaTest;
	g_TriangleVertices.insert(g_TriangleVertices.end(), vertices, vertices + vertexCount);
}

void GraphicPrimitive_PushLines(const ColorVertex2D* vertices, size_t vertexCount, int blend)
{
	const int alphaTest = DrawSetting_GetAlphaTestKey();
	bool needFlush = (g_BatchKind != BatchKind::Line) || (g_BatchBlend != blend) || (g_BatchAlphaTest != alphaTest)
		|| (g_LineVertices.size() + vertexCount > MaxPrimitiveVertexCount);
	if (needFlush) FlushCurrentBatch();

	g_BatchKind = BatchKind::Line;
	g_BatchBlend = blend;
	g_BatchAlphaTest = alphaTest;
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

	const int blend = DrawSetting_GetRenderBlend(false);
	ColorVertex2D verts[2] = {
		{ nx1, ny1, c[0], c[1], c[2], c[3] },
		{ nx2, ny2, c[0], c[1], c[2], c[3] },
	};
	GraphicPrimitive_PushLines(verts, 2, blend);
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
		ColorVertex2D verts[6] = {
			{ nx1, ny1, c[0], c[1], c[2], c[3] },
			{ nx2, ny1, c[0], c[1], c[2], c[3] },
			{ nx1, ny2, c[0], c[1], c[2], c[3] },
			{ nx2, ny1, c[0], c[1], c[2], c[3] },
			{ nx2, ny2, c[0], c[1], c[2], c[3] },
			{ nx1, ny2, c[0], c[1], c[2], c[3] },
		};
		GraphicPrimitive_PushTriangles(verts, 6, blend);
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

		const int blend = DrawSetting_GetRenderBlend(false);
		ColorVertex2D verts[3] = {
			{ n1x, n1y, c[0], c[1], c[2], c[3] },
			{ n2x, n2y, c[0], c[1], c[2], c[3] },
			{ n3x, n3y, c[0], c[1], c[2], c[3] },
		};
		GraphicPrimitive_PushTriangles(verts, 3, blend);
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


// ================================================================================================
// アンチエイリアス(AA)付きの図形描画
//   縁を、幅1pxの帯の「頂点アルファ 1→0」でぼかす(本家は専用のぼかしテクスチャを使うので、絵は同じにならない)。
//   常にアルファ合成のパイプラインで描く(ブレンドモードがNOBLENDでも縁がぼける)。
//   座標の扱いは本家(D3D11系)に合わせる：線の端点と円・楕円の中心は +0.5、四角・三角形はそのまま。
// ================================================================================================
// ---- AA ここから ----
struct AAVert { float x, y, a; };
typedef std::vector<AAVert> AAVerts;

static const double AA_PI = 3.14159265358979323846;
static const int AA_MAX_POSNUM = 256;      // 円・楕円の頂点数の上限(本家の CIRCLE_MAX_POSNUM)

static void AA_Tri(AAVerts& out, const AAVert& a, const AAVert& b, const AAVert& c)
{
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

	std::vector<float> nx(n), ny(n);      // 辺 i(頂点 i→i+1)の外向きの単位法線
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

// 楕円(円)から作る。n 個の頂点を、Angle(ラジアン)から時計回りに並べる
static void AA_RingFromEllipse(AARing& ring, float cx, float cy, float rx, float ry, int n, double angle)
{
	ring.x.resize(n); ring.y.resize(n); ring.mx.resize(n); ring.my.resize(n);
	for (int i = 0; i < n; i++)
	{
		const double a = 2.0 * AA_PI * i / n + angle;
		const float c = (float)std::cos(a), s = (float)std::sin(a);
		ring.x[i] = cx + rx * c;
		ring.y[i] = cy + ry * s;
		float mx = c / rx, my = s / ry;       // 楕円の外向きの法線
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
	AAVerts outer, inner;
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
	AAVerts layer[4];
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
	std::vector<ColorVertex2D> verts(v.size());
	for (size_t i = 0; i < v.size(); i++)
	{
		float nx, ny;
		Graphic_ScreenToNDC(v[i].x, v[i].y, nx, ny);
		const ColorVertex2D cv = { nx, ny, c[0], c[1], c[2], c[3] * v[i].a };
		verts[i] = cv;
	}
	GraphicPrimitive_PushTriangles(verts.data(), verts.size(), DrawSetting_GetRenderBlend(true)); // アンチエイリアスの縁は、NOBLEND でもαで混ぜる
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

	const float area2 = std::fabs((x2 - x1) * (y3 - y1) - (x3 - x1) * (y2 - y1));   // 面積の2倍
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

	AARing ring;
	AAVerts v;
	if (!FillFlag && LineThickness > 0.0f && r > LineThickness * 0.5f)
	{
		AA_RingFromEllipse(ring, cx, cy, r, r, posnum, Angle);       // 中心線の半径は r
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

	AARing ring;
	AAVerts v;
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
//   GPUの完了を待つので、大量に呼ぶと遅い(本家も、描画先をロックして待つので同じ)
//   戻り値：0xff000000 | R<<16 | G<<8 | B    範囲外・失敗のときは 0xffffffff
// ------------------------------------------------------------------------------------------------
unsigned int GetPixel(int x, int y)
{
	int width = 0, height = 0;
	if (GetDrawScreenSize(&width, &height) < 0) return 0xffffffff;
	if (x < 0 || y < 0 || x >= width || y >= height) return 0xffffffff;

	unsigned char rgba[4];
	if (!Screen_ReadPixel(x, y, rgba)) return 0xffffffff;
	return 0xff000000u | ((unsigned int)rgba[0] << 16) | ((unsigned int)rgba[1] << 8) | (unsigned int)rgba[2];
}

