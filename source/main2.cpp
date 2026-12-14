// ================================================================================================
// DX12Lib の確認用プログラム( 文字描画 )。main.cpp から、文字の確認だけを分けたもの。
//   起動すると、すぐに文字の確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
// ================================================================================================
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include "graphic/text/text_internal.h"
#include "system/handle/handle.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// ------------------------------------------------------------------------------------------------
// 補助関数( main.cpp と同じもの )
// ------------------------------------------------------------------------------------------------
static int CountColorPixels(int x0, int y0, int x1, int y1, unsigned int color, int* others)
{
	int same = 0;
	int other = 0;
	for (int y = y0; y < y1; y++)
	{
		for (int x = x0; x < x1; x++)
		{
			const unsigned int c = (unsigned int)GetPixel(x, y);
			if (c == color) same++;
			else if ((c & 0xFFFFFF) != 0) other++;
		}
	}
	if (others != nullptr) *others = other;
	return same;
}

// 範囲の画素を読む( 左上から、1行ずつ )
static void ReadRegion(int x0, int y0, int w, int h, std::vector<unsigned int>* out)
{
	out->assign((size_t)w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) (*out)[(size_t)y * w + x] = (unsigned int)GetPixel(x0 + x, y0 + y);
}

// 縁つきのフォント( 通常 )の確認：縁なしの A( ref：1 が文字 )の形を、( E, E ) ずらした本体と、ふくらませた縁を、画素ごとに調べる
//   本体は赤、縁は緑。E が 1 のときは 3x3 の全部、2〜4 のときは、本体からの距離が E 以内で、上下左右には必ず届く、5 以上は半径 E の円
// ------------------------------------------------------------------------------------------------
// 文字の確認用の関数
// ------------------------------------------------------------------------------------------------
static void CheckEdgeFont(int e, const std::vector<unsigned char>& ref, int rw, int rh, int boxX, int baseWidth)
{
	const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, e);
	printf("edge %d: CreateFontToHandle      = %s (expected >= 0)\n", e, fe >= 0 ? "OK" : "NG");
	if (fe < 0) return;
	DrawStringToHandle(boxX, 0, "A", 0xFF0000, fe, 0x00FF00);
	std::vector<unsigned int> got;
	ReadRegion(boxX, 0, rw, rh, &got);

	// 文字の左上( 赤か緑の画素の、外接の左上 )を、基準と合わせる
	int refLeft = rw, refTop = rh, gotLeft = rw, gotTop = rh;
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++)
		{
			if (ref[(size_t)y * rw + x]) { refLeft = (std::min)(refLeft, x); refTop = (std::min)(refTop, y); }
			if ((got[(size_t)y * rw + x] & 0xFFFFFF) != 0) { gotLeft = (std::min)(gotLeft, x); gotTop = (std::min)(gotTop, y); }
		}
	const int tx = gotLeft - refLeft;
	const int ty = gotTop - refTop;
	printf("edge %d: shift                  = %d,%d (expected 0,0)\n", e, tx, ty);

	auto bodyAt = [&](int x, int y) -> bool
	{
		const int rx = x - tx - e;
		const int ry = y - ty - e;
		return rx >= 0 && rx < rw && ry >= 0 && ry < rh && ref[(size_t)ry * rw + rx] != 0;
	};
	int bodyBad = 0, edgeBad = 0;
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++)
		{
			const unsigned int c = got[(size_t)y * rw + x];
			const bool body = bodyAt(x, y);
			if ((c == 0xFFFF0000) != body) bodyBad++;
			if (body) continue;
			// ふくらませた範囲( 正方形 )に、本体の画素があるか
			bool inRange = false, axis = false, inCircle = false;
			for (int dy = -e; dy <= e; dy++)
				for (int dx = -e; dx <= e; dx++)
					if (bodyAt(x + dx, y + dy))
					{
						inRange = true;
						if (dx * dx + dy * dy <= e * e) inCircle = true;
						if ((dx == 0 && (dy == e || dy == -e)) || (dy == 0 && (dx == e || dx == -e)) || e == 1) axis = true;
					}
			const bool green = (c == 0xFF00FF00);
			if (green && !inRange) edgeBad++;                                 // 離れすぎ
			if (!green && c != 0xFF000000 && c != 0xFFFF0000) edgeBad++;   // 赤、緑、黒のどれでもない
			if (e == 1 && inRange && !green) edgeBad++;                       // 太さ 1 は、3x3 の全部
			if (axis && e >= 2 && !green) edgeBad++;                       // 上下左右には、必ず届く
			if (e >= 5 && green != inCircle) edgeBad++;                    // 太さ 5 以上は、半径 e の円の形( 全画素 )
		}
	printf("edge %d: body mismatches        = %d (expected 0)\n", e, bodyBad);
	printf("edge %d: edge errors            = %d (expected 0)\n", e, edgeBad);
	printf("edge %d: width                  = %d (expected %d)\n", e, GetDrawStringWidthToHandle("A", -1, fe), baseWidth + e * 2);
	DeleteFontToHandle(fe);
}

// 縁つきのアンチエイリアス( 通常のフォント、太さ 1〜4 )の確認：黒い画面に ALPHA で描き、画素の色 = 色 × α で比べる
//   縁なしの AA の A( 白 )から濃さ s を戻し( 縁なしの α = ( s - 1 ) × 4。252 以上は 64 )、本家の式で期待値を作る
//   本体は赤( R = 4s - 1 )。縁は緑で、本体の下に重なる( 本体が 64 の画素は、縁なし )。
//   太さ 1 と 5 以上は、全画素を比べる。太さ 2〜4 は、本体と、縁の範囲・届き方だけ( 形は、表と画素単位では比べない )
static void CheckEdgeFontAA(const char* label, int typeNormal, int typeEdge, int e, int boxX)
{
	const int rw = 32, rh = 32;
	const int fa = CreateFontToHandle(nullptr, 16, 3, typeNormal);
	const int fe = CreateFontToHandle(nullptr, 16, 3, typeEdge, -1, e);
	printf("%s %d: CreateFontToHandle   = %s (expected >= 0)\n", label, e, (fa >= 0 && fe >= 0) ? "OK" : "NG");
	if (fa < 0 || fe < 0)
	{
		if (fa >= 0) DeleteFontToHandle(fa);
		if (fe >= 0) DeleteFontToHandle(fe);
		return;
	}
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
	DrawStringToHandle(boxX, 40, "A", 0xFFFFFF, fa);
	DrawStringToHandle(boxX, 80, "A", 0xFF0000, fe, 0x00FF00);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	std::vector<unsigned int> refPixels, got;
	ReadRegion(boxX, 40, rw, rh, &refPixels);
	ReadRegion(boxX, 80, rw, rh, &got);

	// 基準の濃さ s( 0〜64 )
	std::vector<int> sMap((size_t)rw * rh, 0);
	for (int i = 0; i < rw * rh; i++)
	{
		const int a = (int)((refPixels[(size_t)i] >> 8) & 0xFF);
		sMap[(size_t)i] = a == 0 ? 0 : (a >= 252 ? 64 : (a + 2) / 4 + 1);
	}

	// 本体の位置：基準( α >= 8 )と、縁つきの赤( R >= 8 )の、外接の左上の差
	int refLeft = rw, refTop = rh, gotLeft = rw, gotTop = rh;
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++)
		{
			if (sMap[(size_t)y * rw + x] >= 3) { refLeft = (std::min)(refLeft, x); refTop = (std::min)(refTop, y); }
			if (((got[(size_t)y * rw + x] >> 16) & 0xFF) >= 8) { gotLeft = (std::min)(gotLeft, x); gotTop = (std::min)(gotTop, y); }
		}
	const int tx = gotLeft - refLeft;
	const int ty = gotTop - refTop;
	printf("%s %d: body shift            = %d,%d (expected %d,%d)\n", label, e, tx, ty, e, e);

	auto sAt = [&](int x, int y) -> int
	{
		const int rx = x - tx;
		const int ry = y - ty;
		return (rx >= 0 && rx < rw && ry >= 0 && ry < rh) ? sMap[(size_t)ry * rw + rx] : 0;
	};
	auto toAlpha = [](int v) -> int { return v == 0 ? 0 : v * 4 - 1; };

	// 太さ 1( 8 マス )と 5 以上( 円 )の縁の期待値( 本家の式：v = v + ( ( 64 - v ) × s >> 6 )。走査の順も同じ )
	const bool exact = (e == 1 || e >= 5);   // 太さ 2〜4 の形は、表と画素単位では比べない
	std::vector<int> ev((size_t)rw * rh, 0);
	if (exact)
	{
		for (int y = 0; y < rh; y++)
			for (int x = 0; x < rw; x++)
			{
				const int s = sAt(x, y);
				if (s == 0) continue;
				for (int dy = -e; dy <= e; dy++)
					for (int dx = -e; dx <= e; dx++)
					{
						if (e == 1 ? (dx == 0 && dy == 0) : (dx * dx + dy * dy > e * e)) continue;
						const int ex = x + dx, ey = y + dy;
						if (ex < 0 || ex >= rw || ey < 0 || ey >= rh) continue;
						int& v = ev[(size_t)ey * rw + ex];
						v = v + (((64 - v) * s) >> 6);
					}
			}
	}

	int bodyBad = 0, edgeBad = 0;
	unsigned int levels[64];
	int levelCount = 0;
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++)
		{
			const unsigned int c = got[(size_t)y * rw + x];
			const int r = (int)((c >> 16) & 0xFF), g = (int)((c >> 8) & 0xFF), b = (int)(c & 0xFF);
			const int sb = sAt(x, y);
			const int ba = toAlpha(sb);
			if (std::abs(r - ba) > 4) bodyBad++;
			if (b > 4) edgeBad++;                                          // 青は出ない
			if (sb == 0 && g > 0 && g < 255)
			{
				bool found = false;
				for (int i = 0; i < levelCount; i++) if (levels[i] == (unsigned int)g) found = true;
				if (!found && levelCount < 64) levels[levelCount++] = (unsigned int)g;
			}
			if (exact)
			{
				const int ea = toAlpha(sb == 64 ? 0 : ev[(size_t)y * rw + x]);
				const int expG = ea * (255 - ba) / 255;
				if (std::abs(g - expG) > 4) edgeBad++;
			}
			else if (sb == 0)
			{
				bool inRange = false, axis = false;
				for (int dy = -e; dy <= e; dy++)
					for (int dx = -e; dx <= e; dx++)
					{
						const int s = sAt(x + dx, y + dy);
						if (s >= 2) inRange = true;
						if (s >= 8 && ((dx == 0 && (dy == e || dy == -e)) || (dy == 0 && (dx == e || dx == -e)))) axis = true;
					}
				if (g > 4 && !inRange) edgeBad++;     // 離れすぎ
				if (axis && g < 8) edgeBad++;          // 上下左右には、必ず届く
			}
		}
	printf("%s %d: body mismatches        = %d (expected 0)\n", label, e, bodyBad);
	printf("%s %d: edge errors            = %d (expected 0)\n", label, e, edgeBad);
	printf("%s %d: edge intermediate lvls = %d (expected > 1)\n", label, e, levelCount);
	printf("%s %d: width                  = %d (expected %d)\n", label, e, GetDrawStringWidthToHandle("A", -1, fe), GetDrawStringWidthToHandle("A", -1, fa) + e * 2);
	DeleteFontToHandle(fa);
	DeleteFontToHandle(fe);
}

// 縮小方式の確認：縮小方式の A を、倍率倍の大きさの通常( 1bit )のフォントの A を数えて縮めた形と、画素ごとに比べる
//   倍率四方の画素ごとに、立っている画素を数える( 4×4 は 数 × 4、8×8 は 数、16×16 は 数( 255 まで ) )。
//   行は、行の上端から倍率ごと。列は、絵の左端から倍率ごと( 絵の左端が、倍率の何番目かは、探して決める )。
//   大きな文字を描くので、テスト用の画面の、右と下の空いている所に描く( 画面を切り替えると、戻したあとの描画が出なくなる )
static void CheckScaledFont(const char* name, int fontType, int scale, int size, int index)
{
	const int fs = CreateFontToHandle(nullptr, size, 3, fontType);
	const int fb = CreateFontToHandle(nullptr, size * scale, 3, DX_FONTTYPE_NORMAL);
	FontHandleData* ds = GraphicText_Find(fs);
	FontHandleData* db = GraphicText_Find(fb);
	if (fs < 0 || fb < 0 || ds == nullptr || db == nullptr)
	{
		printf("%s: CreateFontToHandle         = NG\n", name);
		if (fs >= 0) DeleteFontToHandle(fs);
		if (fb >= 0) DeleteFontToHandle(fb);
		return;
	}
	const int smallX = 10 + index * 60, smallY = 120;
	const int bigX = 660 + index * 140;

	// 縮小方式( ALPHA で、黒い画面に白 )と、大きな 1bit( NOBLEND )
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
	DrawStringToHandle(smallX, smallY + ds->FontAddHeight / 2, "A", 0xFFFFFF, fs);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawStringToHandle(bigX, db->FontAddHeight / 2, "A", 0xFFFFFF, fb);
	const int sw = size + 12, sh = size + 12;
	const int bw = 128, bh = 192;
	std::vector<unsigned int> scaledPx, bigPx;
	ReadRegion(smallX, smallY, sw, sh, &scaledPx);
	ReadRegion(bigX, 0, bw, bh, &bigPx);

	auto bigBit = [&](int x, int y) -> int
	{
		if (x < 0 || x >= bw || y < 0 || y >= bh) return 0;
		return (bigPx[(size_t)y * bw + x] & 0xFFFFFF) == 0xFFFFFF ? 1 : 0;
	};

	int drawn = 0;
	for (int i = 0; i < sw * sh; i++) if ((scaledPx[(size_t)i] & 0xFFFFFF) != 0) drawn++;

	int bestMismatch = sw * sh + 1, bestQ = 0;
	for (int q = -2 * scale; q <= 2 * scale; q++)
	{
		int mismatch = 0;
		for (int ry = 0; ry < sh; ry++)
			for (int rx = 0; rx < sw; rx++)
			{
				int count = 0;
				for (int y = ry * scale; y < ry * scale + scale; y++)
					for (int x = rx * scale + q; x < rx * scale + q + scale; x++) count += bigBit(x, y);
				int v = count;
				if (scale == 4) v = count << 2;
				else if (scale == 16 && v > 255) v = 255;
				const int alpha = scale == 16 ? v : (v == 0 ? 0 : ((v - 1) << 2));
				const int got = (int)((scaledPx[(size_t)ry * sw + rx] >> 8) & 0xFF);
				if (std::abs(got - alpha) > 3) mismatch++;
			}
		if (mismatch < bestMismatch) { bestMismatch = mismatch; bestQ = q; }
	}
	printf("%s: pixels                     = %d (expected > 0)\n", name, drawn);
	printf("%s: mismatches                 = %d (expected 0, q = %d)\n", name, bestMismatch, bestQ);

	DeleteFontToHandle(fs);
	DeleteFontToHandle(fb);
}

// 斜体の確認：斜体の A は、上の方が右にずれる( 上 1/3 の重心の x - 下 1/3 の重心の x )。通常の A は、ほぼ 0
//   文字の絵が、キャッシュのマスで切れないことは、傾きの大きさ( 通常 0、斜体は 2 以上 )と、画素数が 0 でないことで見る
//   重心は、赤の濃さで重みをつける( 縁は緑なので、含まない )。値は 10 倍した整数で出す
static void CheckItalicFont(const char* name, int fontType, int edgeSize, int index, bool alphaBlend)
{
	const int fn = CreateFontToHandle(nullptr, 40, 3, fontType, -1, edgeSize, FALSE);
	const int fi = CreateFontToHandle(nullptr, 40, 3, fontType, -1, edgeSize, TRUE);
	FontHandleData* dn = GraphicText_Find(fn);
	FontHandleData* di = GraphicText_Find(fi);
	if (fn < 0 || fi < 0 || dn == nullptr || di == nullptr)
	{
		printf("%s: CreateFontToHandle         = NG\n", name);
		if (fn >= 0) DeleteFontToHandle(fn);
		if (fi >= 0) DeleteFontToHandle(fi);
		return;
	}
	const int x0 = 200 + index * 130, y0 = 120, rw = 60, rh = 60;
	if (alphaBlend) SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
	DrawStringToHandle(x0, y0 + dn->FontAddHeight / 2, "A", 0xFF0000, fn, 0x00FF00);
	DrawStringToHandle(x0 + rw + 2, y0 + di->FontAddHeight / 2, "A", 0xFF0000, fi, 0x00FF00);
	if (alphaBlend) SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

	struct Result { int pixels; int slant10; };
	auto measure = [&](int rx) -> Result
	{
		std::vector<unsigned int> px;
		ReadRegion(rx, y0, rw, rh, &px);
		int ymin = rh, ymax = -1, pixels = 0;
		for (int y = 0; y < rh; y++)
			for (int x = 0; x < rw; x++)
				if (((px[(size_t)y * rw + x] >> 16) & 0xFF) > 32) { ymin = (std::min)(ymin, y); ymax = (std::max)(ymax, y); pixels++; }
		Result r = { pixels, 0 };
		if (ymax < 0) return r;
		const int third = (ymax - ymin + 1) / 3;
		long long topSum = 0, topWeight = 0, botSum = 0, botWeight = 0;
		for (int y = ymin; y <= ymax; y++)
			for (int x = 0; x < rw; x++)
			{
				const int w = (int)((px[(size_t)y * rw + x] >> 16) & 0xFF);
				if (w <= 32) continue;
				if (y < ymin + third) { topSum += (long long)w * x; topWeight += w; }
				if (y > ymax - third) { botSum += (long long)w * x; botWeight += w; }
			}
		if (topWeight > 0 && botWeight > 0) r.slant10 = (int)((topSum * 10 / topWeight) - (botSum * 10 / botWeight));
		return r;
	};
	const Result normal = measure(x0);
	const Result italic = measure(x0 + rw + 2);
	printf("%s: pixels normal / italic     = %d / %d (expected both > 0)\n", name, normal.pixels, italic.pixels);
	printf("%s: slant x10 normal           = %d (expected -5..5)\n", name, normal.slant10);
	printf("%s: slant x10 italic           = %d (expected >= 20)\n", name, italic.slant10);
	DeleteFontToHandle(fn);
	DeleteFontToHandle(fi);
}

// フォント削除のタイミングの確認：描いた直後( まだ GPU に出ていない )にフォントを削除しても、文字が描かれるか
//   削除しない同じ設定のフォントを、双子として別の場所に描き、画素数を比べる
static int CountNonBlack(int x, int y, int w, int h)
{
	std::vector<unsigned int> px;
	ReadRegion(x, y, w, h, &px);
	int n = 0;
	for (size_t i = 0; i < px.size(); i++) if ((px[i] & 0xFFFFFF) != 0) n++;
	return n;
}

static void CheckFontDeleteTiming()
{
	const int y = 190;
	// 1. 通常のフォント：描いた直後に削除
	{
		const int kept = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
		const int gone = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
		DrawStringToHandle(10, y, "A", 0xFF0000, kept);
		DrawStringToHandle(60, y, "A", 0xFF0000, gone);
		DeleteFontToHandle(gone);
		const int a = CountNonBlack(10, y, 32, 32);
		const int b = CountNonBlack(60, y, 32, 32);
		printf("font delete (normal)        : pixels kept / deleted = %d / %d (expected equal, > 0)\n", a, b);
		DeleteFontToHandle(kept);
	}
	// 2. 縁つきのアンチエイリアス：描いた直後に削除し、続けて別のフォントを作って描く( 領域の使い回しを疑う )
	{
		const int kept = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_ANTIALIASING_EDGE, -1, 2);
		const int gone = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_ANTIALIASING_EDGE, -1, 2);
		SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
		DrawStringToHandle(110, y, "A", 0xFF0000, kept, 0x00FF00);
		DrawStringToHandle(160, y, "A", 0xFF0000, gone, 0x00FF00);
		DeleteFontToHandle(gone);
		const int next = CreateFontToHandle(nullptr, 20, 3, DX_FONTTYPE_ANTIALIASING_EDGE, -1, 2);
		DrawStringToHandle(210, y, "B", 0x0000FF, next, 0x00FF00);
		SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
		const int a = CountNonBlack(110, y, 32, 32);
		const int b = CountNonBlack(160, y, 32, 32);
		const int c = CountNonBlack(210, y, 32, 32);
		printf("font delete (aa edge + new) : pixels kept / deleted = %d / %d (expected equal, > 0)\n", a, b);
		printf("font delete (aa edge + new) : pixels of the new font = %d (expected > 0)\n", c);
		DeleteFontToHandle(kept);
		DeleteFontToHandle(next);
	}
}

// フォントの取得・設定の確認( 字間、行間、縁/本体のみ、\n 無視、消滅フラグ、キャッシュの初期化など )
static void CheckFontGetSet()
{
	const int f = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	FontHandleData* d = GraphicText_Find(f);
	if (f < 0 || d == nullptr) { printf("font get/set: CreateFontToHandle = NG\n"); return; }

	// 取得
	printf("font get: size / edge size          = %d / %d (expected 16 / 0)\n", GetFontSizeToHandle(f), GetFontEdgeSizeToHandle(f));
	printf("font get: max width / ascent        = %d / %d (expected %d / %d)\n", GetFontMaxWidthToHandle(f), GetFontAscentToHandle(f), d->MaxWidth, d->Ascent);
	printf("font get: max cache char num        = %d (expected >= 10)\n", GetFontMaxCacheCharNumToHandle(f));
	printf("font get: valid / bad               = %d / %d (expected 1 / 0)\n", CheckFontHandleValid(f), CheckFontHandleValid(123456789));
	printf("font get: size(bad)                 = %d (expected -1)\n", GetFontSizeToHandle(123456789));
	printf("font get: default handle / size     = %d / %d (expected > 0 / %d)\n", GetDefaultFontHandle(), GetFontSize(), GetFontSizeToHandle(DX_DEFAULT_FONT_HANDLE));

	// 字間
	const int w0 = GetDrawStringWidthToHandle("AB", -1, f);
	printf("font space: default                 = %d (expected 0)\n", GetFontSpaceToHandle(f));
	SetFontSpaceToHandle(3, f);
	printf("font space: set 3 -> get / width    = %d / %d (expected 3 / %d)\n", GetFontSpaceToHandle(f), GetDrawStringWidthToHandle("AB", -1, f), w0 + 6);
	SetFontSpaceToHandle(0, f);

	// 行間
	const int ls0 = GetFontLineSpaceToHandle(f);
	printf("font line space: default            = %d (expected %d)\n", ls0, d->FontHeight - d->FontAddHeight);
	SetFontLineSpaceToHandle(30, f);
	printf("font line space: set 30 -> get      = %d (expected 30)\n", GetFontLineSpaceToHandle(f));
	{
		// 行間 20 で、2 行目の A が、1 行目から 20 下に描かれるか( 小さいフォントで、画面の下の空き地に )
		const int fs = CreateFontToHandle(nullptr, 12, 3, DX_FONTTYPE_NORMAL);
		SetFontLineSpaceToHandle(20, fs);
		DrawStringToHandle(400, 190, "A\nA", 0xFF0000, fs);
		std::vector<unsigned int> px;
		ReadRegion(400, 190, 24, 48, &px);
		int firstTop = -1, secondTop = -1;
		bool inBlock = false;
		int blocks = 0;
		for (int y = 0; y < 48; y++)
		{
			bool any = false;
			for (int x = 0; x < 24; x++) if ((px[(size_t)y * 24 + x] & 0xFFFFFF) != 0) any = true;
			if (any && !inBlock) { blocks++; if (blocks == 1) firstTop = y; if (blocks == 2) secondTop = y; }
			inBlock = any;
		}
		printf("font line space: second A distance  = %d (expected 20, blocks %d)\n", (secondTop >= 0 && firstTop >= 0) ? secondTop - firstTop : -1, blocks);
		DeleteFontToHandle(fs);
	}

	// \n 無視
	const int wa = GetDrawStringWidthToHandle("A", -1, f);
	printf("font ignore LF: normal width        = %d (expected %d)\n", GetDrawStringWidthToHandle("A\nA", -1, f), wa);
	SetFontIgnoreLFFlag(1);
	printf("font ignore LF: set -> get / width  = %d / %d (expected 1 / %d)\n", GetFontIgnoreLFFlag(), GetDrawStringWidthToHandle("A\nA", -1, f), wa * 2);
	SetFontIgnoreLFFlag(0);

	// 縁のみ、本体のみ
	{
		const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 2);
		for (int only = 0; only <= 2; only++)
		{
			SetFontOnlyDrawType(only);
			const int x0 = 280 + only * 40;
			DrawStringToHandle(x0, 190, "A", 0xFF0000, fe, 0x00FF00);
			std::vector<unsigned int> px;
			ReadRegion(x0, 190, 32, 32, &px);
			int red = 0, green = 0;
			for (size_t i = 0; i < px.size(); i++)
			{
				if (((px[i] >> 16) & 0xFF) > 128) red++;
				if (((px[i] >> 8) & 0xFF) > 128) green++;
			}
			printf("font only type %d: red / green pixels = %d / %d (expected %s)\n", only, red, green, only == 0 ? "both > 0" : (only == 1 ? "> 0 / 0" : "0 / > 0"));
		}
		SetFontOnlyDrawType(0);
		printf("font only type: get after reset     = %d (expected 0)\n", GetFontOnlyDrawType());
		DeleteFontToHandle(fe);
	}

	// サイズの補正
	{
		SetFontUseAdjustSizeFlag(0);
		const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
		SetFontUseAdjustSizeFlag(1);
		FontHandleData* dn = GraphicText_Find(fn);
		printf("font adjust size: get / add height  = %d / %d (expected 1 / 0 for a font made with the flag off)\n", GetFontUseAdjustSizeFlag(), dn != nullptr ? dn->FontAddHeight : -1);
		DeleteFontToHandle(fn);
	}

	// キャッシュ
	{
		SetFontCacheCharNum(7);
		printf("font cache: char num                = %d (expected 7)\n", GetFontCacheCharNum());
		SetFontCacheCharNum(0);
		printf("font cache: premul flag             = %d (expected 0)\n", GetFontCacheUsePremulAlphaFlag());
		DrawStringToHandle(460, 190, "A", 0xFF0000, f);
		const int before = CountNonBlack(460, 190, 32, 32);
		printf("font cache: clear                   = %d (expected 0)\n", ClearFontCacheToHandle(f));
		DrawStringToHandle(500, 190, "A", 0xFF0000, f);
		printf("font cache: pixels before / after   = %d / %d (expected equal, > 0)\n", before, CountNonBlack(500, 190, 32, 32));
	}

	// 既定のフォントの字間・行間
	{
		const int space0 = GetFontSpace();
		const int line0 = GetFontLineSpace();
		SetFontSpace(2);
		SetFontLineSpace(25);
		printf("font default: space / line space    = %d / %d (expected 2 / 25)\n", GetFontSpace(), GetFontLineSpace());
		SetFontSpace(space0);
		SetFontLineSpace(line0);
	}

	// 消滅フラグ
	int lost = 1;
	SetFontLostFlag(f, &lost);
	const int lostAfterSet = lost;
	DeleteFontToHandle(f);
	printf("font lost flag: after set / delete  = %d / %d (expected 0 / 1)\n", lostAfterSet, lost);
	printf("font lost flag: valid after delete  = %d (expected 0)\n", CheckFontHandleValid(f));
}

// 縦書きの確認：横書きの A( 原点 ( bx, 40 ) )を 90° 回した形が、縦書きの A( 原点 ( bx + 40, 40 ) )と、画素ごとに同じか
//   文字 ( i, j ) は、横書きでは ( hx, hy )、縦書きでは ( FontHeight - 1 - 2a - ( hy - 40 ), hx - bx ) へ行く( a = FontAddHeight / 2 )
//   tolerance：アンチエイリアスは、拡大縮小の丸めで 1〜2 ずれるかもしれないので、各色 4 まで許す
static void CheckVerticalFont(const char* name, int fontHandle, int bx, unsigned int color, unsigned int edgeColor, int tolerance)
{
	FontHandleData* fd = GraphicText_Find(fontHandle);
	if (fd == nullptr) { printf("%s: font handle                = NG\n", name); return; }
	const int rw = 32, rh = 32;
	DrawStringToHandle(bx, 40, "A", color, fontHandle, edgeColor);
	DrawVStringToHandle(bx + 40, 40, "A", color, fontHandle, edgeColor);
	std::vector<unsigned int> hor, ver;
	ReadRegion(bx, 40, rw, rh, &hor);
	ReadRegion(bx + 40, 40, rw, rh, &ver);
	const int c = fd->FontHeight - 1 - 2 * (fd->FontAddHeight / 2);
	int mismatches = 0, drawn = 0;
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++)
		{
			const int hx = y;
			const int hy = c - x;
			const unsigned int expected = (hx >= 0 && hx < rw && hy >= 0 && hy < rh) ? hor[(size_t)hy * rw + hx] : 0xFF000000u;
			const unsigned int got = ver[(size_t)y * rw + x];
			if ((got & 0xFFFFFF) != 0) drawn++;
			for (int shift = 0; shift <= 16; shift += 8)
				if (std::abs((int)((got >> shift) & 0xFF) - (int)((expected >> shift) & 0xFF)) > tolerance) { mismatches++; break; }
		}
	printf("%s: vertical pixels            = %d (expected > 0)\n", name, drawn);
	printf("%s: rotation mismatches        = %d (expected 0)\n", name, mismatches);
}

// 2つの格子点の色が一致するか( 全部が真っ黒だと、確認にならないので NG にする )
// ------------------------------------------------------------------------------------------------
// 文字の確認の本体
// ------------------------------------------------------------------------------------------------
// float 座標版の確認：整数の座標で描いたとき、整数版と同じ絵になる( 横書き、縦書き )
//   場所：x = bx 〜 bx + 150、y = by 〜 by + 32
static void CheckFloatString(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	if (fn < 0) { printf("float string: font               = NG\n"); return; }
	const int rw = 32, rh = 32;
	const unsigned int color = 0xFF0000;
	// 他の確認の絵が残っていると、比べられないので、先に黒で塗りつぶす
	DrawBox(bx, by, bx + 200, by + rh, 0x000000, TRUE);
	DrawStringToHandle(bx, by, "AB", color, fn);
	DrawStringFToHandle((float)(bx + 40), (float)by, "AB", color, fn);
	DrawStringFToHandle((float)(bx + 80) + 0.5f, (float)by + 0.5f, "AB", color, fn);
	DrawVStringToHandle(bx + 120, by, "AB", color, fn);
	DrawVStringFToHandle((float)(bx + 160), (float)by, "AB", color, fn);
	// 戻り値( 空の文字列は 0、無効なフォントは -1 )
	const int retEmpty = DrawStringF(0.0f, 0.0f, "", color);
	const int retBad = DrawStringFToHandle(0.0f, 0.0f, "A", color, -1234);
	std::vector<unsigned int> a, b, c, v, vf;
	ReadRegion(bx, by, rw, rh, &a);
	ReadRegion(bx + 40, by, rw, rh, &b);
	ReadRegion(bx + 80, by, rw, rh, &c);
	ReadRegion(bx + 120, by, rw, rh, &v);
	ReadRegion(bx + 160, by, rw, rh, &vf);
	int drawn = 0, diffH = 0, diffFrac = 0, diffV = 0;
	int vInt = 0, vFloat = 0, vOnlyInt = 0, vOnlyFloat = 0, vValue = 0, vMaxDiff = 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		if ((a[i] & 0xFFFFFF) != 0) drawn++;
		if (a[i] != b[i]) diffH++;
		if (a[i] != c[i]) diffFrac++;
		if (v[i] != vf[i]) diffV++;
		// 縦書きの内訳：どちらかだけに描かれた画素と、両方に描かれたが色が違う画素
		const bool hasInt = (v[i] & 0xFFFFFF) != 0;
		const bool hasFloat = (vf[i] & 0xFFFFFF) != 0;
		if (hasInt) vInt++;
		if (hasFloat) vFloat++;
		if (hasInt && !hasFloat) vOnlyInt++;
		if (!hasInt && hasFloat) vOnlyFloat++;
		if (hasInt && hasFloat && v[i] != vf[i])
		{
			vValue++;
			for (int shift = 0; shift <= 16; shift += 8)
				vMaxDiff = (std::max)(vMaxDiff, std::abs((int)((v[i] >> shift) & 0xFF) - (int)((vf[i] >> shift) & 0xFF)));
		}
	}
	printf("float string: horizontal pixels  = %d (expected > 0)\n", drawn);
	printf("float string: horizontal diff    = %d (expected 0)\n", diffH);
	printf("float string: vertical diff      = %d (expected 0)\n", diffV);
	printf("float string: vertical int / float = %d / %d (pixels drawn)\n", vInt, vFloat);
	printf("float string: vertical only int / only float / value diff / max = %d / %d / %d / %d\n", vOnlyInt, vOnlyFloat, vValue, vMaxDiff);
	printf("float string: x.5 diff           = %d (information: > 0 if bilinear)\n", diffFrac);
	printf("float string: return empty / bad = %d / %d (expected 0 / -1)\n", retEmpty, retBad);
	DeleteFontToHandle(fn);
}

// 2つの描き方が、同じ絵になるか比べる( 場所：x = bx 〜 bx + 72、y = by 〜 by + 32 )
template <class A, class B>
static void CompareDraw(const char* name, int bx, int by, A drawA, B drawB)
{
	const int rw = 32, rh = 32;
	DrawBox(bx, by, bx + 80, by + rh, 0x000000, TRUE);
	drawA(bx, by);
	drawB(bx + 40, by);
	std::vector<unsigned int> a, b;
	ReadRegion(bx, by, rw, rh, &a);
	ReadRegion(bx + 40, by, rw, rh, &b);
	int diff = 0, drawn = 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		if (a[i] != b[i]) diff++;
		if ((a[i] & 0xFFFFFF) != 0) drawn++;
	}
	printf("string variants: %-30s diff = %d, pixels = %d (expected 0, > 0)\n", name, diff, drawn);
}

// N 付き( 長さ指定 )、縁の色つきの書式指定、それらの float 版が、基本の描画と同じ絵になる
static void CheckStringVariants(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 1, FALSE);
	if (fn < 0 || fe < 0) { printf("string variants: font = NG\n"); return; }
	const unsigned int c = 0xFF0000, e = 0x0000FF;
	CompareDraw("NStringToHandle", bx, by, [&](int x, int y) { DrawNStringToHandle(x, y, "ABC", 2, c, fn); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("NString (default font)", bx, by, [&](int x, int y) { DrawNString(x, y, "ABC", 2, c); }, [&](int x, int y) { DrawString(x, y, "AB", c); });
	CompareDraw("NVStringToHandle", bx, by, [&](int x, int y) { DrawNVStringToHandle(x, y, "ABC", 2, c, fn); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("NStringToHandle (vertical)", bx, by, [&](int x, int y) { DrawNStringToHandle(x, y, "ABC", 2, c, fn, 0, TRUE); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("NString (edge)", bx, by, [&](int x, int y) { DrawNStringToHandle(x, y, "ABC", 2, c, fe, e); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fe, e); });
	CompareDraw("FormatString2ToHandle (edge)", bx, by, [&](int x, int y) { DrawFormatString2ToHandle(x, y, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fe, e); });
	CompareDraw("FormatVString2ToHandle (edge)", bx, by, [&](int x, int y) { DrawFormatVString2ToHandle(x, y, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fe, e); });
	CompareDraw("FormatString2 (default font)", bx, by, [&](int x, int y) { DrawFormatString2(x, y, c, e, "%s", "AB"); }, [&](int x, int y) { DrawString(x, y, "AB", c, e); });
	CompareDraw("FormatVString2 (default font)", bx, by, [&](int x, int y) { DrawFormatVString2(x, y, c, e, "%s", "AB"); }, [&](int x, int y) { DrawVString(x, y, "AB", c, e); });
	CompareDraw("NStringF = NString", bx, by, [&](int x, int y) { DrawNStringF((float)x, (float)y, "ABC", 2, c); }, [&](int x, int y) { DrawNString(x, y, "ABC", 2, c); });
	CompareDraw("NVStringF = NVString", bx, by, [&](int x, int y) { DrawNVStringF((float)x, (float)y, "ABC", 2, c); }, [&](int x, int y) { DrawNVString(x, y, "ABC", 2, c); });
	CompareDraw("NStringFToHandle (edge)", bx, by, [&](int x, int y) { DrawNStringFToHandle((float)x, (float)y, "ABC", 2, c, fe, e); }, [&](int x, int y) { DrawNStringToHandle(x, y, "ABC", 2, c, fe, e); });
	CompareDraw("NVStringFToHandle", bx, by, [&](int x, int y) { DrawNVStringFToHandle((float)x, (float)y, "ABC", 2, c, fn); }, [&](int x, int y) { DrawNVStringToHandle(x, y, "ABC", 2, c, fn); });
	CompareDraw("FormatString2F = FormatString2", bx, by, [&](int x, int y) { DrawFormatString2F((float)x, (float)y, c, e, "%s", "AB"); }, [&](int x, int y) { DrawFormatString2(x, y, c, e, "%s", "AB"); });
	CompareDraw("FormatVString2F = FormatVString2", bx, by, [&](int x, int y) { DrawFormatVString2F((float)x, (float)y, c, e, "%s", "AB"); }, [&](int x, int y) { DrawFormatVString2(x, y, c, e, "%s", "AB"); });
	CompareDraw("FormatString2FToHandle (edge)", bx, by, [&](int x, int y) { DrawFormatString2FToHandle((float)x, (float)y, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawFormatString2ToHandle(x, y, c, e, fe, "%s", "AB"); });
	CompareDraw("FormatVString2FToHandle (edge)", bx, by, [&](int x, int y) { DrawFormatVString2FToHandle((float)x, (float)y, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawFormatVString2ToHandle(x, y, c, e, fe, "%s", "AB"); });
	// 長さ 0、NULL、無効なフォント
	const int r0 = DrawNString(0, 0, "ABC", 0, c);
	const int rNull = DrawNString(0, 0, nullptr, 3, c);
	const int rBad = DrawNStringToHandle(0, 0, "ABC", 2, c, -1234);
	printf("string variants: return len0 / NULL / bad font = %d / %d / %d (expected 0 / 0 / -1)\n", r0, rNull, rBad);
	DeleteFontToHandle(fn);
	DeleteFontToHandle(fe);
}

// 拡大描画( DrawExtend 系 32個 )。場所：x = bx 〜 bx + 80、y = by 〜 by + 40( CompareDraw が先に黒で塗りつぶす )
//   1. 等倍( 1.0 )は、通常の描画と同じ絵になる( 横書き、縦書き、縁つき )
//   2. 拡大した絵の大きさが、拡大率の倍になる
//   3. 各関数が、基準( DrawExtendStringToHandle )と同じ絵になる( 拡大率 2.0、1.5 )。float 版は、整数座標のとき、整数版と同じ
static void CheckExtendString(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 1, FALSE);
	if (fn < 0 || fe < 0) { printf("extend string: font = NG\n"); return; }
	const unsigned int c = 0xFF0000, e = 0x0000FF;
	const int fd = DX_DEFAULT_FONT_HANDLE;
	const double ex = 2.0, ey = 1.5;

	// 1. 等倍
	CompareDraw("Extend 1x = String", bx, by, [&](int x, int y) { DrawExtendStringToHandle(x, y, 1.0, 1.0, "AB", c, fn); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("Extend 1x = VString", bx, by, [&](int x, int y) { DrawExtendVStringToHandle(x, y, 1.0, 1.0, "AB", c, fn); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("Extend 1x = String (edge)", bx, by, [&](int x, int y) { DrawExtendStringToHandle(x, y, 1.0, 1.0, "AB", c, fe, e); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fe, e); });
	CompareDraw("Extend 1x = VString (edge)", bx, by, [&](int x, int y) { DrawExtendVStringToHandle(x, y, 1.0, 1.0, "AB", c, fe, e); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fe, e); });

	// 2. 大きさ( 「A」を描いて、色のついた画素が入る矩形の大きさ )
	auto boxSize = [&](double rx, double ry, int* w, int* h)
	{
		DrawBox(bx, by, bx + 40, by + 40, 0x000000, TRUE);
		DrawExtendStringToHandle(bx, by, rx, ry, "A", c, fn);
		std::vector<unsigned int> px;
		ReadRegion(bx, by, 40, 40, &px);
		int minX = 40, minY = 40, maxX = -1, maxY = -1;
		for (int j = 0; j < 40; j++)
			for (int i = 0; i < 40; i++)
				if ((px[(size_t)(j * 40 + i)] & 0xFFFFFF) != 0)
				{
					if (i < minX) minX = i;
					if (i > maxX) maxX = i;
					if (j < minY) minY = j;
					if (j > maxY) maxY = j;
				}
		*w = maxX >= minX ? maxX - minX + 1 : 0;
		*h = maxY >= minY ? maxY - minY + 1 : 0;
	};
	int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
	boxSize(1.0, 1.0, &w1, &h1);
	boxSize(ex, ey, &w2, &h2);
	printf("extend string: size 1x = %d x %d, %.1f x %.1f = %d x %d (expected %.1f x %.1f, error <= 2)\n", w1, h1, ex, ey, w2, h2, w1 * ex, h1 * ey);

	// 3. 基準と比べる
	auto base = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fn); };
	auto baseV = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fn, 0, TRUE); };
	auto baseE = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fe, e); };
	auto baseD = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fd); };
	auto baseDV = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fd, 0, TRUE); };
	auto baseDE = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fd, e); };
	auto baseDVE = [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fd, e, TRUE); };
	// フォントハンドル指定、整数座標
	CompareDraw("ExtendVStringToHandle", bx, by, [&](int x, int y) { DrawExtendVStringToHandle(x, y, ex, ey, "AB", c, fn); }, baseV);
	CompareDraw("ExtendNStringToHandle", bx, by, [&](int x, int y) { DrawExtendNStringToHandle(x, y, ex, ey, "ABC", 2, c, fn); }, base);
	CompareDraw("ExtendNVStringToHandle", bx, by, [&](int x, int y) { DrawExtendNVStringToHandle(x, y, ex, ey, "ABC", 2, c, fn); }, baseV);
	CompareDraw("ExtendFormatStringToHandle", bx, by, [&](int x, int y) { DrawExtendFormatStringToHandle(x, y, ex, ey, c, fn, "%s", "AB"); }, base);
	CompareDraw("ExtendFormatVStringToHandle", bx, by, [&](int x, int y) { DrawExtendFormatVStringToHandle(x, y, ex, ey, c, fn, "%s", "AB"); }, baseV);
	CompareDraw("ExtendFormatString2ToHandle (edge)", bx, by, [&](int x, int y) { DrawExtendFormatString2ToHandle(x, y, ex, ey, c, e, fe, "%s", "AB"); }, baseE);
	CompareDraw("ExtendFormatVString2ToHandle (edge)", bx, by, [&](int x, int y) { DrawExtendFormatVString2ToHandle(x, y, ex, ey, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fe, e, TRUE); });
	// 既定のフォント、整数座標
	CompareDraw("ExtendString (default font)", bx, by, [&](int x, int y) { DrawExtendString(x, y, ex, ey, "AB", c); }, baseD);
	CompareDraw("ExtendVString (default font)", bx, by, [&](int x, int y) { DrawExtendVString(x, y, ex, ey, "AB", c); }, baseDV);
	CompareDraw("ExtendNString (default font)", bx, by, [&](int x, int y) { DrawExtendNString(x, y, ex, ey, "ABC", 2, c); }, baseD);
	CompareDraw("ExtendNVString (default font)", bx, by, [&](int x, int y) { DrawExtendNVString(x, y, ex, ey, "ABC", 2, c); }, baseDV);
	CompareDraw("ExtendFormatString (default font)", bx, by, [&](int x, int y) { DrawExtendFormatString(x, y, ex, ey, c, "%s", "AB"); }, baseD);
	CompareDraw("ExtendFormatVString (default font)", bx, by, [&](int x, int y) { DrawExtendFormatVString(x, y, ex, ey, c, "%s", "AB"); }, baseDV);
	CompareDraw("ExtendFormatString2 (default font)", bx, by, [&](int x, int y) { DrawExtendFormatString2(x, y, ex, ey, c, e, "%s", "AB"); }, baseDE);
	CompareDraw("ExtendFormatVString2 (default font)", bx, by, [&](int x, int y) { DrawExtendFormatVString2(x, y, ex, ey, c, e, "%s", "AB"); }, baseDVE);
	// float 座標( 整数座標と同じ絵 )
	CompareDraw("ExtendStringFToHandle", bx, by, [&](int x, int y) { DrawExtendStringFToHandle((float)x, (float)y, ex, ey, "AB", c, fn); }, base);
	CompareDraw("ExtendVStringFToHandle", bx, by, [&](int x, int y) { DrawExtendVStringFToHandle((float)x, (float)y, ex, ey, "AB", c, fn); }, baseV);
	CompareDraw("ExtendNStringFToHandle", bx, by, [&](int x, int y) { DrawExtendNStringFToHandle((float)x, (float)y, ex, ey, "ABC", 2, c, fn); }, base);
	CompareDraw("ExtendNVStringFToHandle", bx, by, [&](int x, int y) { DrawExtendNVStringFToHandle((float)x, (float)y, ex, ey, "ABC", 2, c, fn); }, baseV);
	CompareDraw("ExtendFormatStringFToHandle", bx, by, [&](int x, int y) { DrawExtendFormatStringFToHandle((float)x, (float)y, ex, ey, c, fn, "%s", "AB"); }, base);
	CompareDraw("ExtendFormatVStringFToHandle", bx, by, [&](int x, int y) { DrawExtendFormatVStringFToHandle((float)x, (float)y, ex, ey, c, fn, "%s", "AB"); }, baseV);
	CompareDraw("ExtendFormatString2FToHandle (edge)", bx, by, [&](int x, int y) { DrawExtendFormatString2FToHandle((float)x, (float)y, ex, ey, c, e, fe, "%s", "AB"); }, baseE);
	CompareDraw("ExtendFormatVString2FToHandle (edge)", bx, by, [&](int x, int y) { DrawExtendFormatVString2FToHandle((float)x, (float)y, ex, ey, c, e, fe, "%s", "AB"); }, [&](int x, int y) { DrawExtendStringToHandle(x, y, ex, ey, "AB", c, fe, e, TRUE); });
	CompareDraw("ExtendStringF (default font)", bx, by, [&](int x, int y) { DrawExtendStringF((float)x, (float)y, ex, ey, "AB", c); }, baseD);
	CompareDraw("ExtendVStringF (default font)", bx, by, [&](int x, int y) { DrawExtendVStringF((float)x, (float)y, ex, ey, "AB", c); }, baseDV);
	CompareDraw("ExtendNStringF (default font)", bx, by, [&](int x, int y) { DrawExtendNStringF((float)x, (float)y, ex, ey, "ABC", 2, c); }, baseD);
	CompareDraw("ExtendNVStringF (default font)", bx, by, [&](int x, int y) { DrawExtendNVStringF((float)x, (float)y, ex, ey, "ABC", 2, c); }, baseDV);
	CompareDraw("ExtendFormatStringF (default font)", bx, by, [&](int x, int y) { DrawExtendFormatStringF((float)x, (float)y, ex, ey, c, "%s", "AB"); }, baseD);
	CompareDraw("ExtendFormatVStringF (default font)", bx, by, [&](int x, int y) { DrawExtendFormatVStringF((float)x, (float)y, ex, ey, c, "%s", "AB"); }, baseDV);
	CompareDraw("ExtendFormatString2F (default font)", bx, by, [&](int x, int y) { DrawExtendFormatString2F((float)x, (float)y, ex, ey, c, e, "%s", "AB"); }, baseDE);
	CompareDraw("ExtendFormatVString2F (default font)", bx, by, [&](int x, int y) { DrawExtendFormatVString2F((float)x, (float)y, ex, ey, c, e, "%s", "AB"); }, baseDVE);

	// 長さ 0、NULL、空、無効なフォント
	const int r0 = DrawExtendNString(0, 0, ex, ey, "ABC", 0, c);
	const int rNull = DrawExtendString(0, 0, ex, ey, nullptr, c);
	const int rEmpty = DrawExtendString(0, 0, ex, ey, "", c);
	const int rBad = DrawExtendStringToHandle(0, 0, ex, ey, "AB", c, -1234);
	printf("extend string: return len0 / NULL / empty / bad font = %d / %d / %d / %d (expected 0 / 0 / 0 / -1)\n", r0, rNull, rEmpty, rBad);
	DeleteFontToHandle(fn);
	DeleteFontToHandle(fe);
}

// 回転描画( DrawRota 系 12個 )。場所：x = bx 〜 bx + 80、y = by 〜 by + 40( CompareDraw が先に黒で塗りつぶす )
//   1. 角度 0、等倍は、通常の描画と同じ絵になる( 縁つきも )
//   2. 90°( 中心は、描画位置 )回すと、絵の幅と高さが入れ替わる
//   3. 各関数が、基準( DrawRotaStringToHandle )と同じ絵になる( 拡大率 1.5、角度 0.3 )。float 版は、整数座標のとき、整数版と同じ
static void CheckRotaString(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 1, FALSE);
	if (fn < 0 || fe < 0) { printf("rota string: font = NG\n"); return; }
	const unsigned int c = 0xFF0000, e = 0x0000FF;
	const int fd = DX_DEFAULT_FONT_HANDLE;
	const double pi = 3.14159265358979323846;

	// 1. 角度 0
	CompareDraw("Rota 0 deg = String", bx, by, [&](int x, int y) { DrawRotaStringToHandle(x, y, 1.0, 1.0, 0.0, 0.0, 0.0, c, fn, 0, FALSE, "AB"); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("Rota 0 deg = String (edge)", bx, by, [&](int x, int y) { DrawRotaStringToHandle(x, y, 1.0, 1.0, 0.0, 0.0, 0.0, c, fe, e, FALSE, "AB"); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fe, e); });
	CompareDraw("Rota 0 deg = ExtendString 2x", bx, by, [&](int x, int y) { DrawRotaStringToHandle(x, y, 2.0, 1.5, 0.0, 0.0, 0.0, c, fn, 0, FALSE, "AB"); }, [&](int x, int y) { DrawExtendStringToHandle(x, y, 2.0, 1.5, "AB", c, fn); });

	// 2. 90°( 画素のある矩形の大きさ )
	auto boxSize = [&](double angle, int* w, int* h)
	{
		DrawBox(bx, by, bx + 40, by + 40, 0x000000, TRUE);
		DrawRotaStringToHandle(bx + 20, by, 1.0, 1.0, 0.0, 0.0, angle, c, fn, 0, FALSE, "A");
		std::vector<unsigned int> px;
		ReadRegion(bx, by, 40, 40, &px);
		int minX = 40, minY = 40, maxX = -1, maxY = -1;
		for (int j = 0; j < 40; j++)
			for (int i = 0; i < 40; i++)
				if ((px[(size_t)(j * 40 + i)] & 0xFFFFFF) != 0)
				{
					if (i < minX) minX = i;
					if (i > maxX) maxX = i;
					if (j < minY) minY = j;
					if (j > maxY) maxY = j;
				}
		*w = maxX >= minX ? maxX - minX + 1 : 0;
		*h = maxY >= minY ? maxY - minY + 1 : 0;
	};
	int w0 = 0, h0 = 0, w90 = 0, h90 = 0;
	boxSize(0.0, &w0, &h0);
	boxSize(pi / 2.0, &w90, &h90);
	printf("rota string: size 0 deg = %d x %d, 90 deg = %d x %d (expected %d x %d, error <= 1)\n", w0, h0, h0, w0, h0, w0);

	// 3. 基準と比べる
	const double ex = 1.5, ey = 1.5, ang = 0.3;
	// 縦書きは、全体を 90° 余分に回すので、文字が描画位置の左へ伸びる。右下へずらして、比べる領域に入れる
	const int ox = 33, oy = 10;
	auto b = [&](int x, int y) { DrawRotaStringToHandle(x, y, ex, ey, 0.0, 0.0, ang, c, fn, 0, FALSE, "AB"); };
	auto bV = [&](int x, int y) { DrawRotaStringToHandle(x + ox, y + oy, ex, ey, 0.0, 0.0, ang, c, fn, 0, TRUE, "AB"); };
	auto bVE = [&](int x, int y) { DrawRotaStringToHandle(x + ox, y + oy, ex, ey, 0.0, 0.0, ang, c, fe, e, TRUE, "AB"); };
	auto bD = [&](int x, int y) { DrawRotaStringToHandle(x, y, ex, ey, 0.0, 0.0, ang, c, fd, 0, FALSE, "AB"); };
	auto bDV = [&](int x, int y) { DrawRotaStringToHandle(x + ox, y + oy, ex, ey, 0.0, 0.0, ang, c, fd, 0, TRUE, "AB"); };
	auto bDE = [&](int x, int y) { DrawRotaStringToHandle(x, y, ex, ey, 0.0, 0.0, ang, c, fd, e, FALSE, "AB"); };
	CompareDraw("RotaNStringToHandle", bx, by, [&](int x, int y) { DrawRotaNStringToHandle(x, y, ex, ey, 0.0, 0.0, ang, c, fn, 0, FALSE, "ABC", 2); }, b);
	CompareDraw("RotaFormatStringToHandle (V, edge)", bx, by, [&](int x, int y) { DrawRotaFormatStringToHandle(x + ox, y + oy, ex, ey, 0.0, 0.0, ang, c, fe, e, TRUE, "%s", "AB"); }, bVE);
	CompareDraw("RotaString (default font)", bx, by, [&](int x, int y) { DrawRotaString(x, y, ex, ey, 0.0, 0.0, ang, c, 0, FALSE, "AB"); }, bD);
	CompareDraw("RotaNString (default font, V)", bx, by, [&](int x, int y) { DrawRotaNString(x + ox, y + oy, ex, ey, 0.0, 0.0, ang, c, 0, TRUE, "ABC", 2); }, bDV);
	CompareDraw("RotaFormatString (default font, edge)", bx, by, [&](int x, int y) { DrawRotaFormatString(x, y, ex, ey, 0.0, 0.0, ang, c, e, FALSE, "%s", "AB"); }, bDE);
	CompareDraw("RotaStringFToHandle", bx, by, [&](int x, int y) { DrawRotaStringFToHandle((float)x, (float)y, ex, ey, 0.0, 0.0, ang, c, fn, 0, FALSE, "AB"); }, b);
	CompareDraw("RotaNStringFToHandle (V)", bx, by, [&](int x, int y) { DrawRotaNStringFToHandle((float)(x + ox), (float)(y + oy), ex, ey, 0.0, 0.0, ang, c, fn, 0, TRUE, "ABC", 2); }, bV);
	CompareDraw("RotaFormatStringFToHandle (V, edge)", bx, by, [&](int x, int y) { DrawRotaFormatStringFToHandle((float)(x + ox), (float)(y + oy), ex, ey, 0.0, 0.0, ang, c, fe, e, TRUE, "%s", "AB"); }, bVE);
	CompareDraw("RotaStringF (default font)", bx, by, [&](int x, int y) { DrawRotaStringF((float)x, (float)y, ex, ey, 0.0, 0.0, ang, c, 0, FALSE, "AB"); }, bD);
	CompareDraw("RotaNStringF (default font, V)", bx, by, [&](int x, int y) { DrawRotaNStringF((float)(x + ox), (float)(y + oy), ex, ey, 0.0, 0.0, ang, c, 0, TRUE, "ABC", 2); }, bDV);
	CompareDraw("RotaFormatStringF (default font, edge)", bx, by, [&](int x, int y) { DrawRotaFormatStringF((float)x, (float)y, ex, ey, 0.0, 0.0, ang, c, e, FALSE, "%s", "AB"); }, bDE);

	// 長さ 0、NULL、空、無効なフォント
	const int r0 = DrawRotaNString(0, 0, ex, ey, 0.0, 0.0, ang, c, 0, FALSE, "ABC", 0);
	const int rNull = DrawRotaString(0, 0, ex, ey, 0.0, 0.0, ang, c, 0, FALSE, nullptr);
	const int rEmpty = DrawRotaString(0, 0, ex, ey, 0.0, 0.0, ang, c, 0, FALSE, "");
	const int rBad = DrawRotaStringToHandle(0, 0, ex, ey, 0.0, 0.0, ang, c, -1234, 0, FALSE, "AB");
	printf("rota string: return len0 / NULL / empty / bad font = %d / %d / %d / %d (expected 0 / 0 / 0 / -1)\n", r0, rNull, rEmpty, rBad);
	DeleteFontToHandle(fn);
	DeleteFontToHandle(fe);
}

// 変形描画( DrawModi 系 12個 )。場所：x = bx 〜 bx + 80、y = by 〜 by + 40( CompareDraw が先に黒で塗りつぶす )
//   1. 文字列の大きさの矩形へ変形すると、通常の描画と同じ絵になる( 横書き、縦書き、縁つき )
//   2. 軸に平行な矩形で、2.0 倍、1.5 倍に変形すると、拡大描画と同じ絵になる
//   3. 各関数が、基準( DrawModiStringToHandle )と同じ絵になる( 平行四辺形でない 4 点 )。float 版は、整数座標のとき、整数版と同じ
static void CheckModiString(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	const int fe = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 1, FALSE);
	if (fn < 0 || fe < 0) { printf("modi string: font = NG\n"); return; }
	const unsigned int c = 0xFF0000, e = 0x0000FF;
	const int fd = DX_DEFAULT_FONT_HANDLE;

	// 1. 文字列の大きさの矩形 = 通常の描画
	int w = 0, h = 0, wv = 0, hv = 0, wd = 0, hd = 0, we = 0, he = 0;
	GetDrawStringSizeToHandle(&w, &h, nullptr, "AB", -1, fn, FALSE);
	GetDrawStringSizeToHandle(&wv, &hv, nullptr, "AB", -1, fn, TRUE);
	GetDrawStringSizeToHandle(&we, &he, nullptr, "AB", -1, fe, FALSE);
	GetDrawStringSizeToHandle(&wd, &hd, nullptr, "AB", -1, fd, FALSE);
	CompareDraw("Modi rect = String", bx, by, [&](int x, int y) { DrawModiStringToHandle(x, y, x + w, y, x + w, y + h, x, y + h, c, fn, 0, FALSE, "AB"); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("Modi rect = VString", bx, by, [&](int x, int y) { DrawModiStringToHandle(x, y, x + wv, y, x + wv, y + hv, x, y + hv, c, fn, 0, TRUE, "AB"); }, [&](int x, int y) { DrawVStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("Modi rect = String (edge)", bx, by, [&](int x, int y) { DrawModiStringToHandle(x, y, x + we, y, x + we, y + he, x, y + he, c, fe, e, FALSE, "AB"); }, [&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fe, e); });

	// 2. 軸に平行な矩形 = 拡大描画( 2.0 倍、1.5 倍 )
	CompareDraw("Modi rect 2x1.5 = ExtendString", bx, by, [&](int x, int y) { DrawModiStringToHandle(x, y, x + w * 2, y, x + w * 2, y + h * 3 / 2, x, y + h * 3 / 2, c, fn, 0, FALSE, "AB"); }, [&](int x, int y) { DrawExtendStringToHandle(x, y, 2.0, 1.5, "AB", c, fn); });

	// 3. 基準と比べる( 平行四辺形でない 4 点 )
	auto b = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fn, 0, FALSE, "AB"); };
	auto bV = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fn, 0, TRUE, "AB"); };
	auto bVE = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fe, e, TRUE, "AB"); };
	auto bD = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fd, 0, FALSE, "AB"); };
	auto bDV = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fd, 0, TRUE, "AB"); };
	auto bDE = [&](int x, int y) { DrawModiStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fd, e, FALSE, "AB"); };
	CompareDraw("ModiNStringToHandle", bx, by, [&](int x, int y) { DrawModiNStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fn, 0, FALSE, "ABC", 2); }, b);
	CompareDraw("ModiFormatStringToHandle (V, edge)", bx, by, [&](int x, int y) { DrawModiFormatStringToHandle(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, fe, e, TRUE, "%s", "AB"); }, bVE);
	CompareDraw("ModiString (default font)", bx, by, [&](int x, int y) { DrawModiString(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, 0, FALSE, "AB"); }, bD);
	CompareDraw("ModiNString (default font, V)", bx, by, [&](int x, int y) { DrawModiNString(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, 0, TRUE, "ABC", 2); }, bDV);
	CompareDraw("ModiFormatString (default font, edge)", bx, by, [&](int x, int y) { DrawModiFormatString(x + 2, y, x + 30, y + 4, x + 32, y + 26, x, y + 22, c, e, FALSE, "%s", "AB"); }, bDE);
	CompareDraw("ModiStringFToHandle", bx, by, [&](int x, int y) { DrawModiStringFToHandle((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, fn, 0, FALSE, "AB"); }, b);
	CompareDraw("ModiNStringFToHandle (V)", bx, by, [&](int x, int y) { DrawModiNStringFToHandle((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, fn, 0, TRUE, "ABC", 2); }, bV);
	CompareDraw("ModiFormatStringFToHandle (V, edge)", bx, by, [&](int x, int y) { DrawModiFormatStringFToHandle((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, fe, e, TRUE, "%s", "AB"); }, bVE);
	CompareDraw("ModiStringF (default font)", bx, by, [&](int x, int y) { DrawModiStringF((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, 0, FALSE, "AB"); }, bD);
	CompareDraw("ModiNStringF (default font, V)", bx, by, [&](int x, int y) { DrawModiNStringF((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, 0, TRUE, "ABC", 2); }, bDV);
	CompareDraw("ModiFormatStringF (default font, edge)", bx, by, [&](int x, int y) { DrawModiFormatStringF((float)(x + 2), (float)y, (float)(x + 30), (float)(y + 4), (float)(x + 32), (float)(y + 26), (float)x, (float)(y + 22), c, e, FALSE, "%s", "AB"); }, bDE);

	// 長さ 0、NULL、空、無効なフォント
	const int r0 = DrawModiNString(0, 0, 10, 0, 10, 10, 0, 10, c, 0, FALSE, "ABC", 0);
	const int rNull = DrawModiString(0, 0, 10, 0, 10, 10, 0, 10, c, 0, FALSE, nullptr);
	const int rEmpty = DrawModiString(0, 0, 10, 0, 10, 10, 0, 10, c, 0, FALSE, "");
	const int rBad = DrawModiStringToHandle(0, 0, 10, 0, 10, 10, 0, 10, c, -1234, 0, FALSE, "AB");
	printf("modi string: return len0 / NULL / empty / bad font = %d / %d / %d / %d (expected 0 / 0 / 0 / -1)\n", r0, rNull, rEmpty, rBad);
	DeleteFontToHandle(fn);
	DeleteFontToHandle(fe);
}

// 文字列の幅・高さ・行数( GetDrawStringSize 系 )
static void CheckStringSize()
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	if (fn < 0) { printf("string size: font = NG\n"); return; }
	const int base = GetFontLineSpaceToHandle(fn);              // 設定が無いときの行送り( = 文字の高さ - サイズ補正 )
	const int wAB = GetDrawStringWidthToHandle("AB", -1, fn, 0);
	int sx, sy, lc;
	int r = GetDrawStringSizeToHandle(&sx, &sy, &lc, "AB", -1, fn);
	printf("string size: AB          = %d,%d,%d ret %d (expected %d,%d,1 ret %d)\n", sx, sy, lc, r, wAB, base, wAB);
	GetDrawStringSizeToHandle(&sx, &sy, &lc, "AB\nA", -1, fn);
	printf("string size: AB LF A     = %d,%d,%d (expected %d,%d,2)\n", sx, sy, lc, wAB, base * 2);
	GetDrawStringSizeToHandle(&sx, &sy, &lc, "A\nB\nC", -1, fn);
	printf("string size: A LF B LF C = %d,%d,%d (expected %d,%d,3)\n", sx, sy, lc, GetDrawStringWidthToHandle("A", -1, fn, 0), base * 3);
	GetDrawStringSizeToHandle(&sx, &sy, &lc, "AB\nA", -1, fn, TRUE);
	printf("string size: vertical    = %d,%d,%d (expected %d,%d,2)\n", sx, sy, lc, base * 2, wAB);
	GetDrawNStringSizeToHandle(&sx, &sy, &lc, "ABC", 2, fn);
	printf("string size: N(ABC,2)    = %d,%d,%d (expected %d,%d,1)\n", sx, sy, lc, wAB, base);
	GetDrawFormatStringSizeToHandle(&sx, &sy, &lc, fn, "%s", "AB");
	printf("string size: format      = %d,%d,%d (expected %d,%d,1)\n", sx, sy, lc, wAB, base);
	GetDrawStringSize(&sx, &sy, &lc, "AB", -1);
	printf("string size: default fnt = %d,%d,%d (expected default font width %d, 1 line)\n", sx, sy, lc, GetDrawStringWidth("AB", -1, 0));
	SetFontLineSpaceToHandle(30, fn);
	GetDrawStringSizeToHandle(&sx, &sy, &lc, "A\nB", -1, fn);
	printf("string size: line space 30 = %d,%d,%d (expected %d,%d,2)\n", sx, sy, lc, GetDrawStringWidthToHandle("A", -1, fn, 0), 30 + base);
	sx = sy = lc = 99;
	const int rEmpty = GetDrawStringSizeToHandle(&sx, &sy, &lc, "", -1, fn);
	printf("string size: empty       = %d,%d,%d ret %d (expected 0,0,0 ret 0)\n", sx, sy, lc, rEmpty);
	sx = sy = lc = 99;
	const int rNull = GetDrawStringSizeToHandle(&sx, &sy, &lc, nullptr, -1, fn);
	printf("string size: NULL        = %d,%d,%d ret %d (expected 0,0,0 ret 0)\n", sx, sy, lc, rNull);
	const int rBad = GetDrawStringSizeToHandle(&sx, &sy, &lc, "AB", -1, -1234);
	printf("string size: bad font    = ret %d (expected -1)\n", rBad);
	const int rPtr = GetDrawStringSizeToHandle(nullptr, nullptr, nullptr, "AB", -1, fn);
	printf("string size: NULL ptrs   = ret %d (expected %d)\n", rPtr, wAB);
	DeleteFontToHandle(fn);
}

// 二つの文字のペアのカーニング量( GetDrawStringKerningPairInfo 系 )
static void CheckKerningPair()
{
	const int fn = CreateFontToHandle("Arial", 40, 3, DX_FONTTYPE_NORMAL);
	if (fn < 0) { printf("kerning: font (Arial) = NG\n"); return; }
	int kern = 99;
	int r = GetDrawStringKerningPairInfoToHandle("AV", &kern, fn);
	const int wAV = GetDrawStringWidthToHandle("AV", -1, fn, 0);
	const int wA = GetDrawStringWidthToHandle("A", -1, fn, 0);
	const int wV = GetDrawStringWidthToHandle("V", -1, fn, 0);
	printf("kerning: AV              = ret %d, amount %d (expected ret 0, amount < 0 when Arial has the pair)\n", r, kern);
	printf("kerning: width AV / A+V+kern = %d / %d (expected equal)\n", wAV, wA + wV + kern);
	int kern2 = 99;
	r = GetDrawStringKerningPairInfoToHandle("AVX", &kern2, fn);
	printf("kerning: AVX (3 chars)   = ret %d, amount %d (expected ret 0, amount %d)\n", r, kern2, kern);
	kern2 = 99;
	r = GetDrawStringKerningPairInfoToHandleWithStrLen("AVX", 2, &kern2, fn);
	printf("kerning: WithStrLen(AVX,2) = ret %d, amount %d (expected ret 0, amount %d)\n", r, kern2, kern);
	kern2 = 99;
	r = GetDrawStringKerningPairInfoToHandleWithStrLen("AV", 1, &kern2, fn);
	printf("kerning: WithStrLen(AV,1)  = ret %d, amount %d (expected ret -1, amount 0)\n", r, kern2);
	kern2 = 99;
	r = GetDrawStringKerningPairInfoToHandle("A", &kern2, fn);
	printf("kerning: one char        = ret %d, amount %d (expected ret -1, amount 0)\n", r, kern2);
	r = GetDrawStringKerningPairInfoToHandle(nullptr, &kern2, fn);
	printf("kerning: NULL            = ret %d (expected -1)\n", r);
	r = GetDrawStringKerningPairInfoToHandle("AV", &kern2, -1234);
	printf("kerning: bad font        = ret %d (expected -1)\n", r);
	r = GetDrawStringKerningPairInfoToHandle("AV", nullptr, fn);
	printf("kerning: NULL amount     = ret %d (expected 0)\n", r);
	kern2 = 99;
	r = GetDrawStringKerningPairInfoToHandle("AB", &kern2, fn);
	printf("kerning: AB (no pair?)   = ret %d, amount %d (expected ret 0, amount 0 when Arial has no AB pair)\n", r, kern2);
	kern2 = 99;
	r = GetDrawStringKerningPairInfo("AV", &kern2);
	printf("kerning: default font    = ret %d (expected 0, amount %d is whatever the default font has)\n", r, kern2);
	DeleteFontToHandle(fn);
}

// 文字列の1文字ごとの情報( GetDrawStringCharInfo 系 )
static void CheckCharInfo()
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	if (fn < 0) { printf("char info: font = NG\n"); return; }
	const int base = GetFontLineSpaceToHandle(fn);
	const int wA = GetDrawStringWidthToHandle("A", -1, fn, 0);
	const int wB = GetDrawStringWidthToHandle("B", -1, fn, 0);
	DRAWCHARINFO info[8];
	std::memset(info, 0, sizeof(info));
	int n = GetDrawStringCharInfoToHandle(info, 8, "AB\nA", -1, fn);
	printf("char info: count            = %d (expected 4)\n", n);
	printf("char info: [0] A            = '%s' bytes %d pos %.0f,%.0f size %.0f,%.0f (expected 'A' 1 pos 0,0 size %d,%d)\n", info[0].Char, (int)info[0].Bytes, info[0].DrawX, info[0].DrawY, info[0].SizeX, info[0].SizeY, wA, base);
	printf("char info: [1] B            = '%s' bytes %d pos %.0f,%.0f size %.0f,%.0f (expected 'B' 1 pos %d,0 size %d,%d)\n", info[1].Char, (int)info[1].Bytes, info[1].DrawX, info[1].DrawY, info[1].SizeX, info[1].SizeY, wA, wB, base);
	printf("char info: [2] LF           = bytes %d char %d pos %.0f,%.0f size %.0f,%.0f (expected 1 char 10 pos %d,0 size 0,%d)\n", (int)info[2].Bytes, (int)info[2].Char[0], info[2].DrawX, info[2].DrawY, info[2].SizeX, info[2].SizeY, wA + wB, base);
	printf("char info: [3] A (line 2)   = '%s' pos %.0f,%.0f size %.0f,%.0f (expected 'A' pos 0,%d size %d,%d)\n", info[3].Char, info[3].DrawX, info[3].DrawY, info[3].SizeX, info[3].SizeY, base, wA, base);

	// バッファが足りないとき( 数は返る。足りない分は触らない )
	std::memset(info, 0x55, sizeof(info));
	n = GetDrawStringCharInfoToHandle(info, 2, "AB\nA", -1, fn);
	printf("char info: small buffer     = count %d, [1].Char '%s', [2].Bytes %d (expected 4, 'B', 21845 = untouched)\n", n, info[1].Char, (int)info[2].Bytes);
	n = GetDrawStringCharInfoToHandle(nullptr, 0, "AB\nA", -1, fn);
	printf("char info: NULL buffer      = count %d (expected 4)\n", n);

	// 縦書き( X と Y が入れ替わる )
	std::memset(info, 0, sizeof(info));
	n = GetDrawStringCharInfoToHandle(info, 8, "AB", -1, fn, TRUE);
	printf("char info: vertical [0]     = count %d pos %.0f,%.0f size %.0f,%.0f (expected 2 pos 0,0 size %d,%d)\n", n, info[0].DrawX, info[0].DrawY, info[0].SizeX, info[0].SizeY, base, wA);
	printf("char info: vertical [1]     = pos %.0f,%.0f size %.0f,%.0f (expected pos 0,%d size %d,%d)\n", info[1].DrawX, info[1].DrawY, info[1].SizeX, info[1].SizeY, wA, base, wB);

	// 3バイトの文字( あ )
	std::memset(info, 0, sizeof(info));
	n = GetDrawStringCharInfoToHandle(info, 8, "\xE3\x81\x82" "A", -1, fn);
	const int wHira = GetDrawStringWidthToHandle("\xE3\x81\x82", -1, fn, 0);
	printf("char info: hiragana         = count %d, [0].Bytes %d, bytes ok %d, [1] pos %.0f (expected 2, 3, 1, %d)\n", n, (int)info[0].Bytes,
		(unsigned char)info[0].Char[0] == 0xE3 && (unsigned char)info[0].Char[1] == 0x81 && (unsigned char)info[0].Char[2] == 0x82 && info[0].Char[3] == 0, info[1].DrawX, wHira);

	// N 付き、書式指定、既定のフォント
	n = GetDrawNStringCharInfoToHandle(info, 8, "ABC", 2, fn);
	printf("char info: N(ABC,2)         = count %d (expected 2)\n", n);
	n = GetDrawFormatStringCharInfoToHandle(info, 8, fn, "%s", "AB");
	printf("char info: format           = count %d (expected 2)\n", n);
	n = GetDrawStringCharInfo(info, 8, "AB", -1);
	printf("char info: default font     = count %d (expected 2)\n", n);

	// 行間の設定
	SetFontLineSpaceToHandle(30, fn);
	n = GetDrawStringCharInfoToHandle(info, 8, "A\nB", -1, fn);
	printf("char info: line space 30    = count %d, [2] pos %.0f,%.0f size %.0f,%.0f (expected 3, pos 0,30 size %d,30)\n", n, info[2].DrawX, info[2].DrawY, info[2].SizeX, info[2].SizeY, wB);

	// 空、NULL、無効なフォント
	printf("char info: empty / NULL / bad font = %d / %d / %d (expected 0 / 0 / -1)\n",
		GetDrawStringCharInfoToHandle(info, 8, "", -1, fn), GetDrawStringCharInfoToHandle(info, 8, nullptr, -1, fn), GetDrawStringCharInfoToHandle(info, 8, "A", -1, -1234));
	DeleteFontToHandle(fn);
}

// 2つの領域が同じ絵か比べる( 描画可能領域が全体のときに使う )
static void CompareRegions(const char* name, int ax, int ay, int bx, int by, int w, int h)
{
	std::vector<unsigned int> a, b;
	ReadRegion(ax, ay, w, h, &a);
	ReadRegion(bx, by, w, h, &b);
	int diff = 0, drawn = 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		if (a[i] != b[i]) diff++;
		if ((a[i] & 0xFFFFFF) != 0) drawn++;
	}
	printf("obtains draw: %-34s diff = %d, pixels = %d (expected 0, > 0)\n", name, diff, drawn);
}

// 描画可能領域で折り返す DrawObtains 系、GetObtainsStringCharPosition 系、DrawObtainsBox、GetFontCharInfo 系
//   場所：x bx〜bx + 390、y by〜by + 135( 先に黒で塗りつぶして使う )。描画可能領域は、確認ごとに設定して、最後に全体へ戻す
//   フォントは 16 ドット( 半角 8、全角 16 )。領域の幅は 80( 半角 10 文字 )。折り返しで下がる量( AddY )は 20
static void CheckObtainsString(int bx, int by)
{
	const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	if (fn < 0) { printf("obtains: font = NG\n"); return; }
	const unsigned int c = 0xFF0000;
	const char* hira3 = "\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86";   // あいう

	DrawSetting_ResetDrawArea();
	DrawBox(bx, by, bx + 390, by + 135, 0x000000, TRUE);

	// ---- 末尾の位置( 描かない )。clip：0 通常、1 CharClip、2 WordClip ----
	SetDrawArea(bx, by, bx + 80, by + 100);
	auto pos = [&](int clip, int x, int y, const char* s, int len, int* px, int* py, int* lc) -> int
	{
		if (clip == 0) return GetObtainsStringCharPosition(x, y, 20, s, len, px, py, fn, lc);
		if (clip == 1) return GetObtainsStringCharPosition_CharClip(x, y, 20, s, len, px, py, fn, lc);
		return GetObtainsStringCharPosition_WordClip(x, y, 20, s, len, px, py, fn, lc);
	};
	auto check = [&](const char* name, int clip, int x, int y, const char* s, int len, int ex, int ey, int elc)
	{
		int px = -1, py = -1, lc = -1;
		const int r = pos(clip, x, y, s, len, &px, &py, &lc);
		printf("obtains pos: %-30s [%d] = %d,%d,%d ret %d (expected %d,%d,%d ret 0)\n", name, clip, px, py, lc, r, ex, ey, elc);
	};
	for (int clip = 0; clip < 3; clip++)
	{
		check("short (ABCDEFGH)", clip, bx, by, "ABCDEFGH", -1, bx + 64, by, 1);
		check("newline (AB LF CD)", clip, bx, by, "AB\nCD", -1, bx + 16, by + 20, 2);
		check("StrLen 3 (ABCDEFGH)", clip, bx, by, "ABCDEFGH", 3, bx + 24, by, 1);
		check("UTF-16 position (AIU, 2)", clip, bx, by, hira3, 2, bx + 32, by, 1);
		check("UTF-16 position (AIU, -1)", clip, bx, by, hira3, -1, bx + 48, by, 1);
		check("x beyond the right edge", clip, bx + 100, by, "A", -1, bx + 28, by + 20, 2);
		check("x, y before the left / top", clip, bx - 50, by - 30, "A", -1, bx + 8, by, 1);
	}
	// 12 文字( 96 ドット )：通常と CharClip は、10 文字で折り返す。WordClip は、単語の途中では折り返さない
	check("12 chars", 0, bx, by, "ABCDEFGHIJKL", -1, bx + 16, by + 20, 2);
	check("12 chars", 1, bx, by, "ABCDEFGHIJKL", -1, bx + 16, by + 20, 2);
	check("12 chars", 2, bx, by, "ABCDEFGHIJKL", -1, bx + 96, by, 1);
	// 単語ごと：AAAA BBBBBBBB CC
	check("words", 0, bx, by, "AAAA BBBBBBBB CC", -1, bx + 48, by + 20, 2);
	check("words", 1, bx, by, "AAAA BBBBBBBB CC", -1, bx + 48, by + 20, 2);
	check("words", 2, bx, by, "AAAA BBBBBBBB CC", -1, bx + 16, by + 40, 3);
	{
		// 既定のフォント( FontHandle = -1 )、NULL
		int px = -1, py = -1, lc = -1;
		const int r = GetObtainsStringCharPosition(bx, by, 20, "AB", -1, &px, &py, -1, &lc);
		printf("obtains pos: default font (AB)            = %d,%d,%d ret %d (expected %d,%d,1 ret 0)\n", px, py, lc, r, bx + GetDrawStringWidth("AB", -1), by);
		printf("obtains pos: NULL string                  = ret %d (expected -1)\n", GetObtainsStringCharPosition(bx, by, 20, nullptr, -1, &px, &py, fn, &lc));
		printf("obtains pos: NULL out pointers            = ret %d (expected 0)\n", GetObtainsStringCharPosition(bx, by, 20, "AB", -1, nullptr, nullptr, fn, nullptr));
	}
	// 領域の幅が 0：0 を返す。PosX、PosY は 0、LineCount は 1
	SetDrawArea(bx, by, bx, by + 100);
	for (int clip = 0; clip < 3; clip++)
	{
		int px = -1, py = -1, lc = -1;
		const int r = pos(clip, bx, by, "AB", -1, &px, &py, &lc);
		printf("obtains pos: zero width area          [%d] = %d,%d,%d ret %d (expected 0,0,1 ret 0)\n", clip, px, py, lc, r);
	}

	// ---- 描画：手で折り返して描いた絵と比べる ----
	// A は DrawObtains 系で、B は DrawStringToHandle で、行ごとに描く。1行は 20 ドット
	const int bw = 84;   // 領域の幅( 4 ドット余る：1文字が、行をまたぐ )
	auto drawA = [&](int clip, int ax, int ay, int areaW, int areaH, const char* s)
	{
		SetDrawArea(ax, ay, ax + areaW, ay + areaH);
		if (clip == 0) DrawObtainsString(ax, ay, 20, s, c, 0, fn);
		else if (clip == 1) DrawObtainsString_CharClip(ax, ay, 20, s, c, 0, fn);
		else DrawObtainsString_WordClip(ax, ay, 20, s, c, 0, fn);
	};
	auto line = [&](int ax, int ay, int areaW, const char* s, int dx)
	{
		SetDrawArea(ax, ay, ax + areaW, ay + 20);
		DrawStringToHandle(ax + dx, ay, s, c, fn);
	};
	// 通常：10 文字 + 折り返し( 幅 80 )
	drawA(0, bx, by, 80, 40, "ABCDEFGHIJKL");
	line(bx + 100, by, 80, "ABCDEFGHIJ", 0);
	line(bx + 100, by + 20, 80, "KL", 0);
	// CharClip：同じ
	drawA(1, bx + 200, by, 80, 40, "ABCDEFGHIJKL");
	line(bx + 300, by, 80, "ABCDEFGHIJ", 0);
	line(bx + 300, by + 20, 80, "KL", 0);
	// 単語( WordClip )：AAAA BBBBBBBB CC → 3 行
	drawA(2, bx, by + 45, 80, 60, "AAAA BBBBBBBB CC");
	line(bx + 100, by + 45, 80, "AAAA ", 0);
	line(bx + 100, by + 65, 80, "BBBBBBBB ", 0);
	line(bx + 100, by + 85, 80, "CC", 0);
	// 通常、幅 84：10 文字目の K が、行をまたぐ( 右の 4 ドットは、次の行の左へ、はみ出して描かれる )
	drawA(0, bx + 200, by + 45, bw, 40, "ABCDEFGHIJKL");
	line(bx + 300, by + 45, bw, "ABCDEFGHIJK", 0);
	line(bx + 300, by + 65, bw, "KL", -4);
	// 領域を全体に戻してから、画素を比べる
	DrawSetting_ResetDrawArea();
	CompareRegions("normal wrap (width 80)", bx, by, bx + 100, by, 80, 40);
	CompareRegions("CharClip wrap (width 80)", bx + 200, by, bx + 300, by, 80, 40);
	CompareRegions("WordClip wrap (3 lines)", bx, by + 45, bx + 100, by + 45, 80, 60);
	CompareRegions("normal wrap (K across the edge)", bx + 200, by + 45, bx + 300, by + 45, bw, 40);

	// ---- 選択範囲、N 付き：折り返さない短い文字列を、手で描いた絵と比べる ( 場所：bx + 200、by + 100 ) ----
	const int sx = bx + 200, sy = by + 100;
	CompareDraw("DrawObtainsString (select 1..3)", sx, sy,
		[&](int x, int y) { DrawObtainsString(x, y, 20, "ABCD", c, 0, fn, 0x00FF00, 0xFFFFFF, 0, 1, 3, nullptr); },
		[&](int x, int y)
		{
			DrawStringToHandle(x, y, "A", c, fn);
			DrawBox(x + 8, y, x + 24, y + GetFontSizeToHandle(fn), 0x00FF00, TRUE);
			DrawStringToHandle(x + 8, y, "BC", 0xFFFFFF, fn);
			DrawStringToHandle(x + 24, y, "D", c, fn);
		});
	CompareDraw("DrawObtainsString (select 3..1)", sx, sy,
		[&](int x, int y) { DrawObtainsString(x, y, 20, "ABCD", c, 0, fn, 0x00FF00, 0xFFFFFF, 0, 3, 1, nullptr); },
		[&](int x, int y)
		{
			DrawStringToHandle(x, y, "A", c, fn);
			DrawBox(x + 8, y, x + 24, y + GetFontSizeToHandle(fn), 0x00FF00, TRUE);
			DrawStringToHandle(x + 8, y, "BC", 0xFFFFFF, fn);
			DrawStringToHandle(x + 24, y, "D", c, fn);
		});
	CompareDraw("DrawObtainsNString (2 of ABCD)", sx, sy,
		[&](int x, int y) { DrawObtainsNString(x, y, 20, "ABCD", 2, c, 0, fn); },
		[&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("DrawObtainsNString_CharClip", sx, sy,
		[&](int x, int y) { DrawObtainsNString_CharClip(x, y, 20, "ABCD", 2, c, 0, fn); },
		[&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	CompareDraw("DrawObtainsNString_WordClip", sx, sy,
		[&](int x, int y) { DrawObtainsNString_WordClip(x, y, 20, "ABCD", 2, c, 0, fn); },
		[&](int x, int y) { DrawStringToHandle(x, y, "AB", c, fn); });
	{
		int lc = -1;
		const int r = DrawObtainsString(sx, sy, 20, "AB\nC", c, 0, fn, 0xFFFFFFFF, 0, 0xFFFFFFFF, -1, -1, &lc);
		printf("obtains draw: LineCount (AB LF C)              = %d, ret %d (expected 2, ret 0)\n", lc, r);
		printf("obtains draw: NULL string / bad font handle    = %d / %d (expected -1 / 0)\n", DrawObtainsString(sx, sy, 20, nullptr, c), DrawObtainsString(sx, sy, 20, "A", c, 0, -1234));
	}

	// ---- DrawObtainsBox：領域の右端を超える分は、次の行の左端から続く ( 場所：bx、by + 100 ) ----
	//   領域( 幅 80、高さ 32 )、矩形( 幅 40、高さ 10 )を x = 60 から。1行目は x 60〜80、次の行( AddY = 16 )は x 0〜20
	{
		const int ox = bx, oy = by + 100;
		// 描画輝度が 255 でないと、色が変わるので、ここだけ 255 にする
		int brR = 255, brG = 255, brB = 255;
		DrawSetting_GetBright(&brR, &brG, &brB);
		SetDrawBright(255, 255, 255);
		DrawBox(ox, oy, ox + 80, oy + 32, 0x000000, TRUE);
		SetDrawArea(ox, oy, ox + 80, oy + 32);
		const int r = DrawObtainsBox(ox + 60, oy, ox + 100, oy + 10, 16, 0x00FF00, TRUE);
		DrawSetting_ResetDrawArea();
		printf("obtains box: return                         = %d (expected 0)\n", r);
		printf("obtains box: first row, inside              = %08X (expected FF00FF00)\n", (unsigned int)GetPixel(ox + 70, oy + 5));
		printf("obtains box: first row, left part           = %08X (expected FF000000)\n", (unsigned int)GetPixel(ox + 10, oy + 5));
		printf("obtains box: second row, continued          = %08X (expected FF00FF00)\n", (unsigned int)GetPixel(ox + 10, oy + 16 + 5));
		printf("obtains box: second row, right part         = %08X (expected FF000000)\n", (unsigned int)GetPixel(ox + 70, oy + 16 + 5));
		SetDrawBright(brR, brG, brB);
	}

	// ---- GetFontCharInfo：描いた文字の外接矩形と比べる ( 場所：bx + 300、by + 100 ) ----
	{
		const int ox = bx + 300, oy = by + 100;
		int dx = -1, dy = -1, nx = -1, szx = -1, szy = -1;
		const int r = GetFontCharInfo(fn, "A", &dx, &dy, &nx, &szx, &szy);
		DrawBox(ox, oy, ox + 24, oy + 24, 0x000000, TRUE);
		DrawStringToHandle(ox, oy, "A", c, fn);
		int minX = 99, minY = 99, maxX = -1, maxY = -1;
		for (int y = 0; y < 24; y++)
			for (int x = 0; x < 24; x++)
				if (((unsigned int)GetPixel(ox + x, oy + y) & 0xFFFFFF) != 0)
				{
					minX = (std::min)(minX, x);
					minY = (std::min)(minY, y);
					maxX = (std::max)(maxX, x);
					maxY = (std::max)(maxY, y);
				}
		printf("char info: GetFontCharInfo(A)               = ret %d, draw %d,%d next %d size %d,%d (expected ret 0, next %d)\n", r, dx, dy, nx, szx, szy, GetDrawStringWidthToHandle("A", -1, fn));
		printf("char info: box of the drawn A               = %d,%d size %d,%d (expected %d,%d size %d,%d)\n", minX, minY, maxX - minX + 1, maxY - minY + 1, dx, dy, szx, szy);
		int dx2 = -1, dy2 = -1, nx2 = -1, szx2 = -1, szy2 = -1;
		const int r2 = GetFontCharInfoWithStrLen(fn, "AB", 1, &dx2, &dy2, &nx2, &szx2, &szy2);
		printf("char info: WithStrLen(AB, 1) = A            = ret %d, same %d (expected ret 0, same 1)\n", r2, (dx == dx2 && dy == dy2 && nx == nx2 && szx == szx2 && szy == szy2) ? 1 : 0);
		int nh = -1;
		const int r3 = GetFontCharInfo(fn, hira3, nullptr, nullptr, &nh, nullptr, nullptr);
		printf("char info: hiragana, NULL pointers          = ret %d, next %d (expected ret 0, next %d)\n", r3, nh, GetDrawStringWidthToHandle("\xE3\x81\x82", -1, fn));
		printf("char info: NULL / empty / bad font          = %d / %d / %d (expected -1 / -1 / -1)\n",
			GetFontCharInfo(fn, nullptr, &dx, &dy, &nx, &szx, &szy), GetFontCharInfo(fn, "", &dx, &dy, &nx, &szx, &szy), GetFontCharInfo(-1234, "A", &dx, &dy, &nx, &szx, &szy));
	}

	DrawSetting_ResetDrawArea();
	DeleteFontToHandle(fn);
}

static int g_FontCacheGraph = -1;   // キャッシュのテクスチャ( 画面の右に出す )

static void RunFontTest()
{
	int& fontCacheGraph = g_FontCacheGraph;
	// ---- 文字列の幅と、文字のキャッシュ ----
	// ( 期待値は、既定のフォントが「ＭＳ ゴシック」の 16 ドットで、半角 8、全角 16 の送り幅になる場合 )
	{
			// 既定のフォント
			printf("GetDrawStringWidth(ABC)           = %d (expected 24)\n", GetDrawStringWidth("ABC", -1));
			printf("GetDrawStringWidth(AIU, 3 chars)  = %d (expected 48)\n", GetDrawStringWidth("\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86", -1));
			printf("GetDrawStringWidth(ABC,2)         = %d (expected 16, StrLen)\n", GetDrawStringWidth("ABC", 2));
			printf("GetDrawStringWidth(ABC\\nA)        = %d (expected 24, widest line)\n", GetDrawStringWidth("ABC\nA", -1));
			printf("GetDrawNStringWidth(ABCD,3)       = %d (expected 24)\n", GetDrawNStringWidth("ABCD", 3));
			printf("GetDrawNStringWidth(ABCD,0)       = %d (expected 0)\n", GetDrawNStringWidth("ABCD", 0));
			printf("GetDrawStringWidth(empty)         = %d (expected 0)\n", GetDrawStringWidth("", -1));
			printf("GetDrawStringWidth(NULL)          = %d (expected 0)\n", GetDrawStringWidth(nullptr, -1));

			// フォントハンドル( アンチエイリアスの 20 ドット )
			const int fh = CreateFontToHandle(nullptr, 20, 3, DX_FONTTYPE_ANTIALIASING);
			printf("CreateFontToHandle(AA,20)         = %d (expected >= 0)\n", fh);
			printf("GetDrawStringWidthToHandle(AB)    = %d (expected 20)\n", GetDrawStringWidthToHandle("AB", -1, fh));
			printf("GetDrawNStringWidthToHandle(AB,1) = %d (expected 10)\n", GetDrawNStringWidthToHandle("AB", 1, fh));
			printf("GetDrawStringWidthToHandle(bad)   = %d (expected -1)\n", GetDrawStringWidthToHandle("AB", -1, -12345));

			// キャッシュのテクスチャ( 文字の絵が貯まっている )
			FontHandleData* fd = GraphicText_Find(fh);
			fontCacheGraph = fd != nullptr ? TextGlyph_GetCacheGraph(fd) : -1;
			printf("cache graph handle                = %d (expected >= 0)\n", fontCacheGraph);
			// 同じ文字を何度聞いても、キャッシュを使い回す( 結果が変わらない )
			printf("GetDrawStringWidthToHandle(AB)    = %d (expected 20, cached)\n", GetDrawStringWidthToHandle("AB", -1, fh));
	}

	// ---- 文字列の描画：専用の画面に描いて、GetPixel で比べる ----
	{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			int savedR = 255, savedG = 255, savedB = 255;
			DrawSetting_GetBright(&savedR, &savedG, &savedB);
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawBright(200, 100, 50);   // 文字色が、この明るさに影響されないことと、描いたあとに戻ることを確かめる

			const int scr = MakeScreen(1100, 240, FALSE);
			SetDrawScreen(scr);
			ClearDrawScreen();
			const int fn = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
			FontHandleData* fd = GraphicText_Find(fn);
			const int lineAdd = fd != nullptr ? fd->FontHeight - fd->FontAddHeight : 16;
			int others = 0;

			// 戻り値
			printf("DrawStringToHandle(A)          = %d (expected 0)\n", DrawStringToHandle(0, 0, "A", 0xFF0000, fn));
			printf("DrawStringToHandle(bad font)   = %d (expected -1)\n", DrawStringToHandle(0, 0, "A", 0xFF0000, -12345));
			printf("DrawStringToHandle(empty)      = %d (expected 0)\n", DrawStringToHandle(0, 0, "", 0xFF0000, fn));
			printf("DrawStringToHandle(NULL)       = %d (expected 0)\n", DrawStringToHandle(0, 0, nullptr, 0xFF0000, fn));
			printf("DrawStringToHandle(vertical)   = %d (expected 0)\n", DrawStringToHandle(0, 90, "A", 0xFF0000, fn, 0, TRUE));

			// 赤い A( 1bit の文字なので、画素は文字色そのものか、黒のどちらか )
			const int redCount = CountColorPixels(0, 0, 16, lineAdd, 0xFFFF0000, &others);
			printf("red A pixels                   = %d (expected > 0)\n", redCount);
			printf("red A other pixels             = %d (expected 0)\n", others);

			// 色違い、改行、書式付き
			DrawStringToHandle(40, 0, "A", 0x00FF00, fn);
			printf("green A pixels                 = %d (expected %d)\n", CountColorPixels(40, 0, 56, lineAdd, 0xFF00FF00, &others), redCount);
			printf("green A other pixels           = %d (expected 0)\n", others);
			DrawStringToHandle(80, 0, "A\nA", 0x0000FF, fn);
			printf("blue A line1 pixels            = %d (expected %d)\n", CountColorPixels(80, 0, 96, lineAdd, 0xFF0000FF, nullptr), redCount);
			printf("blue A line2 pixels            = %d (expected %d)\n", CountColorPixels(80, lineAdd, 96, lineAdd * 2, 0xFF0000FF, nullptr), redCount);
			printf("DrawFormatStringToHandle       = %d (expected 0)\n", DrawFormatStringToHandle(120, 0, 0xFFFF00, fn, "%c", 'A'));
			printf("yellow A pixels                = %d (expected %d)\n", CountColorPixels(120, 0, 136, lineAdd, 0xFFFFFF00, nullptr), redCount);

			// 既定のフォント( 絵が出るかだけ確かめる )
			printf("DrawString(default font)       = %d (expected 0)\n", DrawString(160, 0, "A", 0xFFFFFF));
			printf("DrawFormatString(default font) = %d (expected 0)\n", DrawFormatString(200, 0, 0xFFFFFF, "%d", 7));

			// 明るさが戻っている
			int brightR = 0, brightG = 0, brightB = 0;
			DrawSetting_GetBright(&brightR, &brightG, &brightB);
			printf("bright after draw              = %d,%d,%d (expected 200,100,50)\n", brightR, brightG, brightB);

			// 縁つき( 通常、太さ 1〜4 )：縁なしの A( 白 )を基準にして、縁つきの A( 本体：赤、縁：緑 )と比べる
			{
				const int rw = 32, rh = 32;
				DrawStringToHandle(400, 0, "A", 0xFFFFFF, fn);
				std::vector<unsigned int> refPixels;
				ReadRegion(400, 0, rw, rh, &refPixels);
				std::vector<unsigned char> ref(refPixels.size(), 0);
				for (size_t i = 0; i < refPixels.size(); i++) ref[i] = refPixels[i] == 0xFFFFFFFF ? 1 : 0;
				const int baseWidth = GetDrawStringWidthToHandle("A", -1, fn);
				for (int e = 1; e <= 6; e++) CheckEdgeFont(e, ref, rw, rh, 440 + (e - 1) * 32, baseWidth);
				// 縁つきのアンチエイリアス
				for (int e = 1; e <= 6; e++) CheckEdgeFontAA("aa edge", DX_FONTTYPE_ANTIALIASING, DX_FONTTYPE_ANTIALIASING_EDGE, e, 440 + (e - 1) * 32);
			}

			// 縦書き：横書きを 90° 回した形と同じか( 通常、縁つき、縁つきのアンチエイリアス )
			{
				CheckVerticalFont("vertical normal", fn, 10, 0xFF0000, 0, 0);
				const int fv = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_EDGE, -1, 2);
				CheckVerticalFont("vertical edge 2", fv, 110, 0xFF0000, 0x00FF00, 0);
				DeleteFontToHandle(fv);
				const int fa = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_ANTIALIASING_EDGE, -1, 2);
				SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
				CheckVerticalFont("vertical aa edge 2", fa, 210, 0xFF0000, 0x00FF00, 4);
				SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
				DeleteFontToHandle(fa);

				// 改行：2 行目の列は、lineAdd だけ左へ進む( 1 行目の列は、1 文字だけの縦書きと同じ )
				DrawVStringToHandle(160, 80, "A", 0xFF0000, fn);
				DrawVStringToHandle(60, 80, "A\nA", 0xFF0000, fn);
				std::vector<unsigned int> single, twice;
				ReadRegion(140, 80, 48, 32, &single);
				ReadRegion(40, 80, 48, 32, &twice);
				int lineMismatches = 0;
				for (int y = 0; y < 32; y++)
					for (int x = 0; x < 48; x++)
					{
						const bool first = x < 48 && (single[(size_t)y * 48 + x] & 0xFFFFFF) != 0;
						const bool second = x + lineAdd < 48 && (single[(size_t)y * 48 + x + lineAdd] & 0xFFFFFF) != 0;
						const bool got = (twice[(size_t)y * 48 + x] & 0xFFFFFF) != 0;
						if (got != (first || second)) lineMismatches++;
					}
				printf("vertical LF: column mismatches    = %d (expected 0)\n", lineMismatches);
			}

			// 縮小方式( 4×4、8×8、16×16 )
			{
				CheckScaledFont("scaled 4x4", DX_FONTTYPE_ANTIALIASING_4X4, 4, 16, 0);
				CheckScaledFont("scaled 8x8", DX_FONTTYPE_ANTIALIASING_8X8, 8, 12, 1);
				CheckScaledFont("scaled 16x16", DX_FONTTYPE_ANTIALIASING_16X16, 16, 8, 2);
				// 縁つきの縮小( 4×4、8×8 は、縁つきのアンチエイリアスと同じ確認。16×16 は、絵が出るかだけ )
				CheckEdgeFontAA("aa edge 4x4", DX_FONTTYPE_ANTIALIASING_4X4, DX_FONTTYPE_ANTIALIASING_EDGE_4X4, 2, 330);
				CheckEdgeFontAA("aa edge 8x8", DX_FONTTYPE_ANTIALIASING_8X8, DX_FONTTYPE_ANTIALIASING_EDGE_8X8, 2, 370);
				const int f16 = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_ANTIALIASING_EDGE_16X16, -1, 2);
				SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
				DrawStringToHandle(292, 40, "A", 0xFF0000, f16, 0x00FF00);
				SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
				std::vector<unsigned int> px16;
				ReadRegion(292, 40, 32, 32, &px16);
				int red16 = 0, green16 = 0;
				for (size_t i = 0; i < px16.size(); i++)
				{
					if (((px16[i] >> 16) & 0xFF) > 64) red16++;
					if (((px16[i] >> 8) & 0xFF) > 64) green16++;
				}
				printf("aa edge 16x16: red / green pixels  = %d / %d (expected both > 0)\n", red16, green16);
				DeleteFontToHandle(f16);
			}

			// 斜体( 通常、アンチエイリアス、縁つきのアンチエイリアス )
			{
				CheckItalicFont("italic normal", DX_FONTTYPE_NORMAL, 0, 0, false);
				CheckItalicFont("italic aa", DX_FONTTYPE_ANTIALIASING, 0, 1, true);
				CheckItalicFont("italic aa edge 2", DX_FONTTYPE_ANTIALIASING_EDGE, 2, 2, true);
			}

			// フォント削除のタイミング
			CheckFontDeleteTiming();

			// フォントの取得・設定
			CheckFontGetSet();

			// float 座標版( 場所：x 460〜、y 130〜 )
			CheckFloatString(460, 130);
			CheckStringVariants(460, 130);
			CheckExtendString(460, 130);
			CheckRotaString(460, 130);
			CheckModiString(460, 130);
			CheckStringSize();
			CheckKerningPair();
			CheckCharInfo();

			// 描画可能領域で折り返す DrawObtains 系、GetFontCharInfo 系( 場所：x 700〜1090、y 100〜235 )
			CheckObtainsString(700, 100);

			// キャッシュのマスが一周しても、今のフレームで描いた文字は、書き換わらない
			//   A を描き( 基準 )、続けて、キャッシュに入りきらない数の、別々の文字を描いてから、A がそのままか調べる
			DrawStringToHandle(300, 0, "A", 0xFF0000, fn);
			const int baseCount = CountColorPixels(300, 0, 316, lineAdd, 0xFFFF0000, nullptr);   // ここで、描画が実行される
			DrawStringToHandle(340, 0, "A", 0xFF0000, fn);
			std::string manyChars;
			for (unsigned int code = 0x4E00; code < 0x4E00 + 6000; code++)
			{
				manyChars += (char)(0xE0 | (code >> 12));
				manyChars += (char)(0x80 | ((code >> 6) & 0x3F));
				manyChars += (char)(0x80 | (code & 0x3F));
			}
			DrawStringToHandle(0, 60, manyChars.c_str(), 0x0000FF, fn);
			printf("A before/after ring            = %d / %d (expected equal)\n", baseCount,
				CountColorPixels(340, 0, 356, lineAdd, 0xFFFF0000, nullptr));
			printf("===== COMPLETE =====\n");

			// 後始末
			DeleteFontToHandle(fn);
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(scr);
			SetDrawBright(savedR, savedG, savedB);
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
	}
}

int main()
{
	SetGraphMode(1280, 720, 32);
	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}
	SetDrawMode(DX_DRAWMODE_BILINEAR);
	printf("font handles after init = %d (expected 1)\n", GetHandleNum(DX_HANDLETYPE_FONT));

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		// 最初の ClearDrawScreen の後( 3 フレーム目 )に実行する。W キーでも実行する
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (run) RunFontTest();
		if (g_FontCacheGraph >= 0)
		{
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			DrawBox(900, 100, 1156, 356, 0x202020, TRUE);
			SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
			DrawRectGraph(900, 100, 0, 0, 256, 256, g_FontCacheGraph, TRUE, FALSE, FALSE);
		}

		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}


