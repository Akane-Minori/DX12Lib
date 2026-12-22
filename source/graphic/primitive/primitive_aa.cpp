// アンチエイリアス付きの図形( 四角形、角の丸い四角形 )と、BeginAADraw / EndAADraw
// 本家と同じ方式：線用のテクスチャ( 8x8 と 16x16 )を貼った頂点で描く。縁のぼかしは、テクスチャのバイリニア補間で出る。
// 頂点の作り方( 辺の直線の交点を使う )と、UV の値は、本家の DrawQuadrangleLineAA / FillAA、DrawRoundRectLineAA / FillAA と同じ。
// ブレンドモードの切り替えと、乗算済みα用の線テクスチャも、本家の AA_DRAW_BEGIN / IS_PMA_DRAWBLENDMODE と同じ。

#include "primitive.h"
#include "../image/image.h"
#include "../image/image_internal.h"
#include "../draw_setting/draw_setting.h"
#include "../draw_setting/draw_setting_internal.h"
#include <cmath>
#include <cstring>
#include <vector>

// ------------------------------------------------------------------------------------------------
// 線用テクスチャの画素( 本家の LineTexTga8x8TextureImage など。値は α )
// ------------------------------------------------------------------------------------------------
static const unsigned char g_TexLine[64] =
{
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

static const unsigned char g_TexLineOne[64] =
{
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

static const unsigned char g_TexLineBox[256] =
{
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,0x00,0x00,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

static const unsigned char g_TexLineBoxOne[256] =
{
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xff,0x00,0x00,
	0x00,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
	0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

// ------------------------------------------------------------------------------------------------
// 線用テクスチャのハンドル( 最初に使うときに作る。InitGraph などで消えたら、作り直す )
// ------------------------------------------------------------------------------------------------
enum AATexKind { AATex_Line, AATex_LineOne, AATex_LineBox, AATex_LineBoxOne, AATex_Count };
// [0]：通常( RGB は 0xff、α が表の値 )  [1]：乗算済みα( RGBA が全部 表の値 )
static int g_AATex[2][AATex_Count] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } };

// 本家の IS_PMA_DRAWBLENDMODE
static bool AA_IsPMA()
{
	int mode = 0, param = 0;
	GetDrawBlendMode(&mode, &param);
	return mode == DX_BLENDMODE_PMA_ALPHA || mode == DX_BLENDMODE_PMA_ADD || mode == DX_BLENDMODE_PMA_SUB ||
		mode == DX_BLENDMODE_PMA_INVSRC || mode == DX_BLENDMODE_PMA_ALPHA_X4 || mode == DX_BLENDMODE_PMA_ADD_X4;
}

static int AA_GetTex(int Kind)
{
	const int pma = AA_IsPMA() ? 1 : 0;
	if (GraphicImage_Find(g_AATex[pma][Kind]) != nullptr) return g_AATex[pma][Kind];

	const unsigned char* alpha;
	int size;
	switch (Kind)
	{
	case AATex_Line:       alpha = g_TexLine;       size = 8;  break;
	case AATex_LineOne:    alpha = g_TexLineOne;    size = 8;  break;
	case AATex_LineBox:    alpha = g_TexLineBox;    size = 16; break;
	default:               alpha = g_TexLineBoxOne; size = 16; break;
	}
	const int handle = MakeGraph(size, size);
	if (handle < 0) return -1;
	unsigned char rgba[16 * 16 * 4];
	for (int k = 0; k < size * size; k++)
	{
		rgba[k * 4 + 0] = pma ? alpha[k] : 0xff;
		rgba[k * 4 + 1] = pma ? alpha[k] : 0xff;
		rgba[k * 4 + 2] = pma ? alpha[k] : 0xff;
		rgba[k * 4 + 3] = alpha[k];
	}
	if (GraphicImage_UpdateRegion(handle, 0, 0, size, size, rgba, size * 4) != 0)
	{
		DeleteGraph(handle);
		return -1;
	}
	g_AATex[pma][Kind] = handle;
	return handle;
}

// ------------------------------------------------------------------------------------------------
// BeginAADraw / EndAADraw の状態
// ------------------------------------------------------------------------------------------------
// AA の前処理で変えた設定( -1 は、変えていない )
struct AAState { int DrawMode, BlendMode, BlendParam; };

static bool g_AAInfoValid = false;
static AAState g_AAOldState = { -1, -1, -1 };
static int g_AAOldBright[3] = { 255, 255, 255 };

// 本家の AA_DRAW_BEGIN：描画モードを BILINEAR にして、AA に向かないブレンドモードを置き換える
static AAState AA_ApplyDrawState()
{
	AAState old = { -1, -1, -1 };
	int mode = 0, param = 0;
	GetDrawBlendMode(&mode, &param);
	if (GetDrawMode() != DX_DRAWMODE_BILINEAR)
	{
		old.DrawMode = GetDrawMode();
		SetDrawMode(DX_DRAWMODE_BILINEAR);
	}
	int newMode = -1, newParam = param;
	if (mode == DX_BLENDMODE_PMA_INVSRC) newMode = DX_BLENDMODE_PMA_ALPHA;
	else if (mode == DX_BLENDMODE_INVSRC) newMode = DX_BLENDMODE_ALPHA;
	else if (mode == DX_BLENDMODE_MUL) { newMode = DX_BLENDMODE_MULA; newParam = 255; }
	if (newMode != -1)
	{
		old.BlendMode = mode;
		old.BlendParam = param;
		SetDrawBlendMode(newMode, newParam);
	}
	return old;
}

// 本家の AA_DRAW_END
static void AA_RestoreDrawState(const AAState& old)
{
	if (old.DrawMode != -1) SetDrawMode(old.DrawMode);
	if (old.BlendMode != -1) SetDrawBlendMode(old.BlendMode, old.BlendParam);
}

int BeginAADraw(void)
{
	if (g_AAInfoValid) return 0;

	g_AAOldState = AA_ApplyDrawState();
	GetDrawBright(&g_AAOldBright[0], &g_AAOldBright[1], &g_AAOldBright[2]);
	g_AAInfoValid = true;
	return 0;
}

int EndAADraw(void)
{
	if (!g_AAInfoValid) return 0;
	g_AAInfoValid = false;

	// 描画モード、ブレンドモード、明るさを、BeginAADraw のときに戻す( 本家と同じ )
	AA_RestoreDrawState(g_AAOldState);
	SetDrawBright(g_AAOldBright[0], g_AAOldBright[1], g_AAOldBright[2]);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 頂点を積む
// ------------------------------------------------------------------------------------------------
// 1 回の描画に使う値( 本家は、明るさを図形の色にして描くので、SetDrawBright の値は使わない )
struct AAParam { float r, g, b, a, z, mode; };

static AAParam AA_MakeParam(unsigned int Color)
{
	AAParam p;
	p.r = (float)((Color >> 16) & 0xFF) / 255.0f;
	p.g = (float)((Color >> 8) & 0xFF) / 255.0f;
	p.b = (float)(Color & 0xFF) / 255.0f;
	p.a = DrawSetting_GetBlendAlpha();
	DrawSettingZBuffer z;
	DrawSetting_GetZBuffer(&z);
	p.z = z.DrawZ;
	p.mode = (float)DrawSetting_GetDrawMode();
	return p;
}

static std::vector<PolyVertex> g_AABuf;

static inline void AA_Put(PolyVertex* d, float x, float y, float u, float v, const AAParam& p)
{
	d->x = x; d->y = y; d->z = p.z;
	d->u = u; d->v = v;
	d->r = p.r; d->g = p.g; d->b = p.b; d->a = p.a;
	d->ignoreTexAlpha = 0.0f;
	d->drawMode = p.mode;
}

// 四角( 頂点 4 個 )を、三角形 2 枚( 0,1,2 と 3,2,1 )にして積む。本家の DrawSimpleQuadrangleGraphF と同じ並び
static inline PolyVertex* AA_PutQuad(PolyVertex* d, const float x[4], const float y[4], const float u[4], const float v[4], const AAParam& p)
{
	static const int order[6] = { 0, 1, 2, 3, 2, 1 };
	for (int k = 0; k < 6; k++)
	{
		const int i = order[k];
		AA_Put(d++, x[i], y[i], u[i], v[i], p);
	}
	return d;
}

static int AA_Flush(int Tex, size_t VertexNum)
{
	return GraphicPoly_PushTriangles(Tex, g_AABuf.data(), VertexNum);
}

// ------------------------------------------------------------------------------------------------
// 四角形：辺の直線の交点から、頂点を作る( 本家の VPosD )
// ------------------------------------------------------------------------------------------------
// 線用テクスチャの UV の値( 本家の Line_Out_UV、Line_In_UV、LineUV )
static const float g_UVTab[3][4] =
{
	{ 0.0f, 4.0f / 16.0f, 12.0f / 16.0f, 1.0f },
	{ 5.0f / 16.0f, 8.0f / 16.0f, 8.0f / 16.0f, 11.0f / 16.0f },
	{ 0.0f, 3.0f / 8.0f, 5.0f / 8.0f, 1.0f },
};

// 四角 1 枚の作り方：頂点 4 個それぞれの「どの辺( 0：今の辺 i、1：次の辺 n )の、交点 [a][b]」と、UV( 表 ut の u 番目、v 番目 )
struct AAQuadDef
{
	unsigned char e[4];
	unsigned char a[4];
	unsigned char b[4];
	unsigned char ut;
	unsigned char u[4];
	unsigned char v[4];
};

static const AAQuadDef g_QuadThinDefs[2] =
{
	{ {0,0,0,0}, {0,0,1,1}, {1,0,1,0}, 0, {1,0,1,0}, {0,0,1,1} },
	{ {1,0,1,0}, {1,0,1,1}, {0,1,1,1}, 0, {1,1,1,1}, {0,0,1,1} },
};

static const AAQuadDef g_QuadThickDefs[12] =
{
	{ {0,0,0,0}, {0,0,1,1}, {1,0,1,0}, 0, {1,0,1,0}, {0,0,1,1} },
	{ {0,0,0,0}, {0,0,1,1}, {2,1,2,1}, 0, {1,1,1,1}, {0,0,1,1} },
	{ {0,0,0,0}, {0,0,1,1}, {3,2,3,2}, 0, {1,1,1,1}, {0,0,1,1} },
	{ {0,0,0,0}, {1,1,2,2}, {1,0,1,0}, 0, {1,0,1,0}, {1,1,1,1} },
	{ {0,0,0,0}, {1,1,2,2}, {2,1,2,1}, 0, {1,1,1,1}, {1,1,1,1} },
	{ {0,0,0,0}, {1,1,2,2}, {3,2,3,2}, 0, {1,1,1,1}, {1,1,1,1} },
	{ {0,0,0,0}, {2,2,3,3}, {1,0,1,0}, 0, {1,0,1,0}, {1,1,1,1} },
	{ {0,0,0,0}, {2,2,3,3}, {2,1,2,1}, 0, {1,1,1,1}, {1,1,1,1} },
	{ {0,0,0,0}, {2,2,3,3}, {3,2,3,2}, 1, {1,0,1,0}, {0,0,1,1} },
	{ {1,0,1,0}, {3,0,3,1}, {0,3,1,3}, 0, {1,1,1,1}, {0,0,1,1} },
	{ {1,0,1,0}, {3,1,3,2}, {1,3,2,3}, 0, {1,1,1,1}, {1,1,1,1} },
	{ {1,0,1,0}, {3,2,3,3}, {2,3,3,3}, 1, {1,1,1,1}, {0,0,1,1} },
};

static const AAQuadDef g_QuadFillDefs[2] =
{
	{ {0,0,0,0}, {0,0,1,1}, {1,0,1,0}, 2, {1,0,1,0}, {0,0,1,1} },
	{ {1,0,1,0}, {1,0,1,1}, {0,1,1,1}, 2, {1,1,1,1}, {0,0,1,1} },
};

// 辺の直線と、その交点を求める。L：辺ごとの直線の数。cmpDist：辺の長さの 2 乗がこれより小さいと false( 負なら判定しない )
// vp[i][a][b]：辺 i の直線 a と、前の辺の直線 b の交点
static bool AA_BuildQuadFrame(const float px[4], const float py[4], const float* off, int L, float cmpDist, float vp[4][4][4][2])
{
	float line[4][4][3];
	for (int e = 0; e < 4; e++)
	{
		const int n = (e + 1) & 3;
		float dx = px[n] - px[e];
		float dy = py[n] - py[e];
		float dist = dx * dx + dy * dy;
		if (cmpDist >= 0.0f && dist < cmpDist) return false;
		dist = std::sqrt(dist);
		dx /= dist;
		dy /= dist;
		const float nx = dy;
		const float ny = -dx;
		for (int l = 0; l < L; l++)
		{
			const float tx = px[e] + nx * off[l];
			const float ty = py[e] + ny * off[l];
			line[e][l][0] = dy;
			line[e][l][1] = -dx;
			line[e][l][2] = (tx + dx) * ty - tx * (ty + dy);
		}
	}
	for (int i = 0; i < 4; i++)
	{
		const int prev = (i + 3) & 3;
		for (int a = 0; a < L; a++)
		{
			for (int b = 0; b < L; b++)
			{
				const float* P = line[prev][b];
				const float* C = line[i][a];
				vp[i][a][b][0] = (P[2] * C[1] - C[2] * P[1]) / (C[0] * P[1] - P[0] * C[1]);
				vp[i][a][b][1] = (C[0] * P[2] - C[2] * P[0]) / (C[1] * P[0] - C[0] * P[1]);
			}
		}
	}
	return true;
}

// 辺 4 本ぶんの四角を積む( 表の四角を、辺 i と次の辺 n で 4 回 )
static PolyVertex* AA_PutQuadDefs(PolyVertex* d, const AAQuadDef* defs, int defNum, const float vp[4][4][4][2], const AAParam& p)
{
	for (int i = 0; i < 4; i++)
	{
		const int n = (i + 1) & 3;
		for (int q = 0; q < defNum; q++)
		{
			const AAQuadDef& def = defs[q];
			float x[4], y[4], u[4], v[4];
			for (int k = 0; k < 4; k++)
			{
				const float* pos = vp[def.e[k] ? n : i][def.a[k]][def.b[k]];
				x[k] = pos[0];
				y[k] = pos[1];
				u[k] = g_UVTab[def.ut][def.u[k]];
				v[k] = g_UVTab[def.ut][def.v[k]];
			}
			d = AA_PutQuad(d, x, y, u, v, p);
		}
	}
	return d;
}

// 頂点 2 と 4 を、向きがそろうように入れ替える( 本家と同じ )
static void AA_FixQuadOrder(float px[4], float py[4])
{
	const float p1p2x = px[1] - px[0];
	const float p1p2y = py[1] - py[0];
	const float p1p4x = px[3] - px[0];
	const float p1p4y = py[3] - py[0];
	if (p1p2x * p1p4y - p1p2y * p1p4x < 0.0f)
	{
		float t = px[1]; px[1] = px[3]; px[3] = t;
		t = py[1]; py[1] = py[3]; py[3] = t;
	}
}

static const int AA_SHORT_EDGE = 1;

static int AA_QuadrangleLine(float px[4], float py[4], unsigned int Color, float LineThickness)
{
	AA_FixQuadOrder(px, py);

	float off[4];
	int L;
	float cmp;
	const AAQuadDef* defs;
	int defNum;
	int tex;
	float t = LineThickness;
	if (t <= 1.0f)
	{
		t /= 2.0f;
		off[0] = t + 1.5f;
		off[1] = t - 2.5f;
		L = 2;
		cmp = t + 3.5f;
		cmp *= cmp;
		defs = g_QuadThinDefs;
		defNum = 2;
		tex = AA_GetTex(AATex_LineBoxOne);
	}
	else
	{
		t /= 2.0f;
		off[0] = t + 1.5f;
		off[1] = t - 2.5f;
		off[2] = -t + 1.5f;
		off[3] = -t - 2.5f;
		L = 4;
		cmp = t * 2.0f + 6.0f;
		cmp *= cmp;
		defs = g_QuadThickDefs;
		defNum = 12;
		tex = AA_GetTex(AATex_LineBox);
	}

	float vp[4][4][4][2];
	if (!AA_BuildQuadFrame(px, py, off, L, cmp, vp))
	{
		// 辺が短いときは、呼び出し元で、通常の描画にする( 本家と同じく、AA の後処理のあと )
		return AA_SHORT_EDGE;
	}
	if (tex < 0) return -1;

	const AAParam p = AA_MakeParam(Color);
	g_AABuf.resize((size_t)defNum * 4 * 6);
	PolyVertex* d = AA_PutQuadDefs(g_AABuf.data(), defs, defNum, vp, p);
	return AA_Flush(tex, (size_t)(d - g_AABuf.data()));
}

static int AA_QuadrangleFill(float px[4], float py[4], unsigned int Color)
{
	AA_FixQuadOrder(px, py);

	const float off[2] = { 2.0f, -1.0f };
	float vp[4][4][4][2];
	AA_BuildQuadFrame(px, py, off, 2, -1.0f, vp);
	const int tex = AA_GetTex(AATex_Line);
	if (tex < 0) return -1;

	const AAParam p = AA_MakeParam(Color);
	g_AABuf.resize((4 * 2 + 1) * 6);
	PolyVertex* d = AA_PutQuadDefs(g_AABuf.data(), g_QuadFillDefs, 2, vp, p);

	// 最後の 1 枚( 中央 )
	const float x[4] = { vp[2][1][1][0], vp[3][1][1][0], vp[1][1][1][0], vp[0][1][1][0] };
	const float y[4] = { vp[2][1][1][1], vp[3][1][1][1], vp[1][1][1][1], vp[0][1][1][1] };
	const float u[4] = { g_UVTab[2][1], g_UVTab[2][1], g_UVTab[2][1], g_UVTab[2][1] };
	d = AA_PutQuad(d, x, y, u, u, p);
	return AA_Flush(tex, (size_t)(d - g_AABuf.data()));
}

int DrawQuadrangleAA(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, unsigned int Color, int FillFlag, float LineThickness)
{
	float px[4] = { x1, x2, x3, x4 };
	float py[4] = { y1, y2, y3, y4 };

	const bool own = !g_AAInfoValid;
	AAState old = { -1, -1, -1 };
	if (own) old = AA_ApplyDrawState();
	const int result = (FillFlag == FALSE) ? AA_QuadrangleLine(px, py, Color, LineThickness) : AA_QuadrangleFill(px, py, Color);
	if (own) AA_RestoreDrawState(old);

	// px、py は、AA_QuadrangleLine で向きをそろえたあとの値
	if (result == AA_SHORT_EDGE)
		return DrawQuadrangle((int)px[0], (int)py[0], (int)px[1], (int)py[1], (int)px[2], (int)py[2], (int)px[3], (int)py[3], Color, FALSE);
	return result;
}

// ------------------------------------------------------------------------------------------------
// 角の丸い四角形
// ------------------------------------------------------------------------------------------------
// 本家の _TABLE_SINCOS：65536 個の表を引く( 角度が ±10 を超えるときは、通常の計算 )
static const int AA_SINTABLE_DIV = 65536;
static const float AA_PI_F = 3.1415926535897932384626433832795f;
static const float AA_TWO_PI_F = 3.1415926535897932384626433832795f * 2.0f;

static float* AA_GetSinTable()
{
	static std::vector<float> table;
	if (table.empty())
	{
		table.resize(AA_SINTABLE_DIV);
		for (int i = 0; i < AA_SINTABLE_DIV; i++) table[i] = std::sin(i * AA_PI_F * 2.0f / (float)AA_SINTABLE_DIV);
	}
	return table.data();
}

static void AA_TableSinCos(float Angle, float* Sin, float* Cos)
{
	if (Angle > 10.0f || Angle < -10.0f)
	{
		*Sin = std::sin(Angle);
		*Cos = std::cos(Angle);
		return;
	}
	const float* table = AA_GetSinTable();
	Angle = Angle * ((float)AA_SINTABLE_DIV / AA_TWO_PI_F) + 12582912.0f;
	unsigned int bits;
	std::memcpy(&bits, &Angle, sizeof(bits));
	*Sin = table[bits & (AA_SINTABLE_DIV - 1)];
	*Cos = table[(bits + AA_SINTABLE_DIV / 4) & (AA_SINTABLE_DIV - 1)];
}

// 四隅の円弧の点。pos[k][i][l]：隅 k、角度 i、直線 l
static const int AA_RR_MAXPOS = 64;

static void AA_BuildRoundRectPoints(int PosNum, int L, const float* lineX, const float* lineY, const float baseX[4], const float baseY[4],
	float posX[4][AA_RR_MAXPOS][4], float posY[4][AA_RR_MAXPOS][4])
{
	for (int i = 0; i < PosNum; i++)
	{
		float s, c;
		AA_TableSinCos(AA_TWO_PI_F / 4.0f * i / (PosNum - 1), &s, &c);
		for (int l = 0; l < L; l++)
		{
			posX[0][i][l] = lineX[l] * c + baseX[0];
			posY[0][i][l] = lineY[l] * s + baseY[0];
			posX[1][i][l] = lineX[l] * -s + baseX[1];
			posY[1][i][l] = lineY[l] * c + baseY[1];
			posX[2][i][l] = lineX[l] * -c + baseX[2];
			posY[2][i][l] = lineY[l] * -s + baseY[2];
			posX[3][i][l] = lineX[l] * s + baseX[3];
			posY[3][i][l] = lineY[l] * -c + baseY[3];
		}
	}
}

static int AA_RoundRectLine(float x1, float y1, float x2, float y2, float rx, float ry, int PosNum, unsigned int Color, float LineThickness)
{
	float baseX[4] = { x2 - rx, x1 + rx, x1 + rx, x2 - rx };
	float baseY[4] = { y2 - ry, y2 - ry, y1 + ry, y1 + ry };
	static float posX[4][AA_RR_MAXPOS][4];
	static float posY[4][AA_RR_MAXPOS][4];

	rx += 0.5f;
	ry += 0.5f;
	float lineX[4], lineY[4];
	int L, tex;
	float t = LineThickness / 2.0f;
	if (LineThickness <= 1.0f)
	{
		L = 2;
		tex = AA_GetTex(AATex_LineOne);
		lineX[0] = rx + t + 1.5f;  lineX[1] = rx - t - 2.5f;
		lineY[0] = ry + t + 1.5f;  lineY[1] = ry - t - 2.5f;
	}
	else
	{
		L = 4;
		tex = AA_GetTex(AATex_Line);
		lineX[0] = rx + t + 1.5f;  lineX[1] = rx + t - 1.5f;  lineX[2] = rx - t + 0.5f;  lineX[3] = rx - t - 2.5f;
		lineY[0] = ry + t + 1.5f;  lineY[1] = ry + t - 1.5f;  lineY[2] = ry - t + 0.5f;  lineY[3] = ry - t - 2.5f;
	}
	if (tex < 0) return -1;
	AA_BuildRoundRectPoints(PosNum, L, lineX, lineY, baseX, baseY, posX, posY);

	// 1 枚の四角 = 頂点 6 個。直線の隣り合う 2 本( j、j+1 )の間を、1 枚ずつ
	const int bandNum = L - 1;
	const size_t quadNum = (size_t)((PosNum - 1) * 4 + 4) * bandNum;
	g_AABuf.resize(quadNum * 6);
	PolyVertex* d = g_AABuf.data();
	const AAParam p = AA_MakeParam(Color);

	// 細い線：UV は LineUV_2 = { 0, 4/8 }。太い線：u は LineUV[1]、v は j 番目と j+1 番目
	const float thinU0 = 0.0f, thinV = 4.0f / 8.0f;
	for (int k = 0; k < 4; k++)
	{
		for (int i = 0; i < PosNum - 1; i++)
		{
			for (int j = 0; j < bandNum; j++)
			{
				float x[4] = { posX[k][i + 1][j], posX[k][i][j], posX[k][i + 1][j + 1], posX[k][i][j + 1] };
				float y[4] = { posY[k][i + 1][j], posY[k][i][j], posY[k][i + 1][j + 1], posY[k][i][j + 1] };
				float u[4], v[4];
				if (L == 2) { u[0] = u[1] = thinU0; u[2] = u[3] = thinV; v[0] = v[1] = v[2] = v[3] = thinV; }
				else { u[0] = u[1] = u[2] = u[3] = g_UVTab[2][1]; v[0] = v[1] = g_UVTab[2][j]; v[2] = v[3] = g_UVTab[2][j + 1]; }
				d = AA_PutQuad(d, x, y, u, v, p);
			}
		}
	}
	// 隅と隅の間の直線の部分
	for (int c = 0; c < 4; c++)
	{
		const int cn = (c + 1) & 3;
		for (int j = 0; j < bandNum; j++)
		{
			float x[4] = { posX[cn][0][j], posX[c][PosNum - 1][j], posX[cn][0][j + 1], posX[c][PosNum - 1][j + 1] };
			float y[4] = { posY[cn][0][j], posY[c][PosNum - 1][j], posY[cn][0][j + 1], posY[c][PosNum - 1][j + 1] };
			float u[4], v[4];
			if (L == 2) { u[0] = u[1] = thinU0; u[2] = u[3] = thinV; v[0] = v[1] = v[2] = v[3] = thinV; }
			else { u[0] = u[1] = u[2] = u[3] = g_UVTab[2][1]; v[0] = v[1] = g_UVTab[2][j]; v[2] = v[3] = g_UVTab[2][j + 1]; }
			d = AA_PutQuad(d, x, y, u, v, p);
		}
	}
	return AA_Flush(tex, (size_t)(d - g_AABuf.data()));
}

static int AA_RoundRectFill(float x1, float y1, float x2, float y2, float rx, float ry, int PosNum, unsigned int Color)
{
	rx += 0.5f;
	ry += 0.5f;
	float baseX[4] = { x2 - rx, x1 + rx, x1 + rx, x2 - rx };
	float baseY[4] = { y2 - ry, y2 - ry, y1 + ry, y1 + ry };
	static float posX[4][AA_RR_MAXPOS][4];
	static float posY[4][AA_RR_MAXPOS][4];
	const float lineX[2] = { rx + 2.0f, rx - 1.0f };
	const float lineY[2] = { ry + 2.0f, ry - 1.0f };
	const int tex = AA_GetTex(AATex_Line);
	if (tex < 0) return -1;
	AA_BuildRoundRectPoints(PosNum, 2, lineX, lineY, baseX, baseY, posX, posY);

	// 三角形の頂点を積む( 位置と、UV の v )。u は、すべて LineUV[1]
	const float U = g_UVTab[2][1];
	const float V0 = g_UVTab[2][0];
	const float V1 = g_UVTab[2][1];
	g_AABuf.resize(((size_t)(PosNum - 1) * 3 * 4 + 18) * 3);
	PolyVertex* d = g_AABuf.data();
	const AAParam p = AA_MakeParam(Color);

	for (int k = 0; k < 4; k++)
	{
		for (int i = 0; i < PosNum - 1; i++)
		{
			AA_Put(d++, posX[k][i + 1][0], posY[k][i + 1][0], U, V0, p);
			AA_Put(d++, posX[k][i][0], posY[k][i][0], U, V0, p);
			AA_Put(d++, posX[k][i + 1][1], posY[k][i + 1][1], U, V1, p);
			AA_Put(d++, posX[k][i][1], posY[k][i][1], U, V1, p);
			AA_Put(d++, posX[k][i + 1][1], posY[k][i + 1][1], U, V1, p);
			AA_Put(d++, posX[k][i][0], posY[k][i][0], U, V0, p);

			AA_Put(d++, posX[k][i + 1][1], posY[k][i + 1][1], U, V1, p);
			AA_Put(d++, posX[k][i][1], posY[k][i][1], U, V1, p);
			AA_Put(d++, baseX[k], baseY[k], U, V1, p);
		}
	}
	// 隅と隅の間の直線の部分
	for (int c = 0; c < 4; c++)
	{
		const int cn = (c + 1) & 3;
		AA_Put(d++, posX[cn][0][0], posY[cn][0][0], U, V0, p);
		AA_Put(d++, posX[c][PosNum - 1][0], posY[c][PosNum - 1][0], U, V0, p);
		AA_Put(d++, posX[cn][0][1], posY[cn][0][1], U, V1, p);
		AA_Put(d++, posX[c][PosNum - 1][1], posY[c][PosNum - 1][1], U, V1, p);
		AA_Put(d++, posX[cn][0][1], posY[cn][0][1], U, V1, p);
		AA_Put(d++, posX[c][PosNum - 1][0], posY[c][PosNum - 1][0], U, V0, p);

		AA_Put(d++, posX[cn][0][1], posY[cn][0][1], U, V1, p);
		AA_Put(d++, posX[c][PosNum - 1][1], posY[c][PosNum - 1][1], U, V1, p);
		AA_Put(d++, baseX[cn], baseY[cn], U, V1, p);
		AA_Put(d++, baseX[c], baseY[c], U, V1, p);
		AA_Put(d++, baseX[cn], baseY[cn], U, V1, p);
		AA_Put(d++, posX[c][PosNum - 1][1], posY[c][PosNum - 1][1], U, V1, p);
	}
	// 中央
	AA_Put(d++, baseX[2], baseY[2], U, V1, p);
	AA_Put(d++, baseX[3], baseY[3], U, V1, p);
	AA_Put(d++, baseX[1], baseY[1], U, V1, p);
	AA_Put(d++, baseX[0], baseY[0], U, V1, p);
	AA_Put(d++, baseX[1], baseY[1], U, V1, p);
	AA_Put(d++, baseX[3], baseY[3], U, V1, p);
	return AA_Flush(tex, (size_t)(d - g_AABuf.data()));
}

int DrawRoundRectAA(float x1, float y1, float x2, float y2, float rx, float ry, int posnum, unsigned int Color, int FillFlag, float LineThickness)
{
	if (rx <= 0.0f) rx = 1.0f;
	if (ry <= 0.0f) ry = 1.0f;
	if (x2 < x1) { const float t = x1; x1 = x2; x2 = t; }
	if (y2 < y1) { const float t = y1; y1 = y2; y2 = t; }
	const float sizeX = x2 - x1;
	const float sizeY = y2 - y1;
	if (rx * 2.0f > sizeX) rx = sizeX / 2.0f;
	if (ry * 2 > sizeY) ry = sizeY / 2.0f;
	if (posnum < 2) posnum = 2;
	else if (posnum > AA_RR_MAXPOS) posnum = AA_RR_MAXPOS;


	const bool own = !g_AAInfoValid;
	AAState old = { -1, -1, -1 };
	if (own) old = AA_ApplyDrawState();
	const int result = (FillFlag == FALSE)
		? AA_RoundRectLine(x1, y1, x2, y2, rx, ry, posnum, Color, LineThickness)
		: AA_RoundRectFill(x1, y1, x2, y2, rx, ry, posnum, Color);
	if (own) AA_RestoreDrawState(old);
	return result;
}

