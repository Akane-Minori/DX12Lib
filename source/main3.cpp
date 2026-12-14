// ================================================================================================
// DX12Lib の確認用プログラム( 文字描画：DrawModi 系の確認だけ )
//   起動すると、すぐに確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
//   差のある画素は、位置と、2 つの色を出す。
// ================================================================================================
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include "graphic/text/text_internal.h"
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>


// 範囲の画素を読む( 左上から、1行ずつ )
static void ReadRegion(int x0, int y0, int w, int h, std::vector<unsigned int>* out)
{
	out->assign((size_t)w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) (*out)[(size_t)y * w + x] = (unsigned int)GetPixel(x0 + x, y0 + y);
}


// 2つの描き方が、同じ絵になるか比べる( 場所：x = bx 〜 bx + 80、y = by 〜 by + 32 )
template <class A, class B>
static void CompareDraw(const char* name, int bx, int by, A drawA, B drawB)
{
	const int rw = 32, rh = 32;
	// 確認用：A と B を、同じ位置( bx, by )に、順に描いて読む( 位置が違うと、補間の丸めがずれる、という仮説の確認 )
	std::vector<unsigned int> a, b;
	DrawBox(bx, by, bx + 80, by + rh, 0x000000, TRUE);
	drawA(bx, by);
	ReadRegion(bx, by, rw, rh, &a);
	DrawBox(bx, by, bx + 80, by + rh, 0x000000, TRUE);
	drawB(bx, by);
	ReadRegion(bx, by, rw, rh, &b);
	int diff = 0, drawn = 0, shown = 0;
	for (size_t i = 0; i < a.size(); i++)
	{
		if (a[i] != b[i])
		{
			diff++;
			if (shown < 12)
			{
				printf("    diff pixel (%d, %d): A = %08X, B = %08X\n", (int)(i % (size_t)rw), (int)(i / (size_t)rw), a[i], b[i]);
				shown++;
			}
		}
		if ((a[i] & 0xFFFFFF) != 0) drawn++;
	}
	printf("string variants: %-30s diff = %d, pixels = %d (expected 0, > 0)\n", name, diff, drawn);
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

// ------------------------------------------------------------------------------------------------
// 拡大率つきの取得( GetDrawExtend...Width / Size / CharInfo 18個 )
//   フォントは、既定のフォント( 16 ドット、行送り 18 )。拡大率は ( 2.0, 1.5 )
// ------------------------------------------------------------------------------------------------
static void Eq(const char* label, int got, int expected)
{
	printf("extend info: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
}

static int R(float v) { return (int)(v + (v < 0 ? -0.5f : 0.5f)); }

static void CheckExtendInfo()
{
	const int fh = DX_DEFAULT_FONT_HANDLE;
	const double rx = 2.0, ry = 1.5;

	// ---- 1.0 倍なら、拡大率なしと同じ ----
	{
		int bx = 0, by = 0, bl = 0, ex = 0, ey = 0, el = 0;
		Eq("width 1.0x = normal", GetDrawExtendStringWidth(1.0, "ABC\nA", -1), GetDrawStringWidth("ABC\nA", -1));
		GetDrawStringSize(&bx, &by, &bl, "ABC\nA", -1);
		GetDrawExtendStringSize(&ex, &ey, &el, 1.0, 1.0, "ABC\nA", -1);
		Eq("size 1.0x: x / y / lines", ex * 10000 + ey * 100 + el, bx * 10000 + by * 100 + bl);
		DRAWCHARINFO a[8], b[8];
		const int na = GetDrawStringCharInfo(a, 8, "AB\nA", -1);
		const int nb = GetDrawExtendStringCharInfo(b, 8, 1.0, 1.0, "AB\nA", -1);
		Eq("charinfo 1.0x: count", nb, na);
		Eq("charinfo 1.0x: [3] x / y / sx / sy", R(b[3].DrawX) * 1000000 + R(b[3].DrawY) * 10000 + R(b[3].SizeX) * 100 + R(b[3].SizeY),
			R(a[3].DrawX) * 1000000 + R(a[3].DrawY) * 10000 + R(a[3].SizeX) * 100 + R(a[3].SizeY));
	}

	// ---- 2.0 x 1.5 ----
	int baseW = GetDrawStringWidth("ABC\nA", -1);
	Eq("width 2.0x", GetDrawExtendStringWidth(rx, "ABC\nA", -1), (int)(baseW * rx));
	Eq("width vertical (ExRateY = 1, not scaled)", GetDrawExtendStringWidth(rx, "ABC", -1, TRUE), GetDrawStringWidth("ABC", -1, TRUE));

	int bx = 0, by = 0, bl = 0, ex = 0, ey = 0, el = 0;
	GetDrawStringSize(&bx, &by, &bl, "AB\nA", -1);
	const int ret = GetDrawExtendStringSize(&ex, &ey, &el, rx, ry, "AB\nA", -1);
	Eq("size 2.0 x 1.5: x", ex, (int)(bx * rx));
	Eq("size 2.0 x 1.5: y", ey, (int)(by * ry));
	Eq("size 2.0 x 1.5: lines / return( = width )", el * 1000 + ret, bl * 1000 + ex);

	GetDrawStringSize(&bx, &by, &bl, "AB\nA", -1, TRUE);
	GetDrawExtendStringSize(&ex, &ey, &el, rx, ry, "AB\nA", -1, TRUE);
	Eq("size vertical: x( line direction: ExRateX )", ex, (int)(bx * rx));
	Eq("size vertical: y( char direction: ExRateY )", ey, (int)(by * ry));

	DRAWCHARINFO a[8], b[8];
	const int na = GetDrawStringCharInfo(a, 8, "AB\nA", -1);
	const int nb = GetDrawExtendStringCharInfo(b, 8, rx, ry, "AB\nA", -1);
	Eq("charinfo 2.0 x 1.5: count", nb, na);
	Eq("charinfo: [1] DrawX = base x 2.0", R(b[1].DrawX), R(a[1].DrawX * (float)rx));
	Eq("charinfo: [0] SizeX = base x 2.0", R(b[0].SizeX), R(a[0].SizeX * (float)rx));
	Eq("charinfo: [0] SizeY = base x 1.5", R(b[0].SizeY), R(a[0].SizeY * (float)ry));
	Eq("charinfo: [3] DrawY( 2nd line ) = base x 1.5", R(b[3].DrawY - b[0].DrawY), R((a[3].DrawY - a[0].DrawY) * (float)ry));

	// ---- 18個が、同じ値を返す ----
	char same[8] = {};
	int k = 0;
	{
		const int w = GetDrawExtendStringWidthToHandle(rx, "ABC", -1, fh);
		same[k++] = GetDrawExtendStringWidth(rx, "ABC", -1) == w;
		same[k++] = GetDrawExtendNStringWidth(rx, "ABC", 3) == w;
		same[k++] = GetDrawExtendFormatStringWidth(rx, "%s", "ABC") == w;
		same[k++] = GetDrawExtendNStringWidthToHandle(rx, "ABC", 3, fh) == w;
		same[k++] = GetDrawExtendFormatStringWidthToHandle(rx, fh, "%s", "ABC") == w;
	}
	Eq("width variants (5) all equal", same[0] + same[1] + same[2] + same[3] + same[4], 5);

	int sx[6], sy[6], sl[6];
	GetDrawExtendStringSizeToHandle(&sx[0], &sy[0], &sl[0], rx, ry, "AB\nA", -1, fh);
	GetDrawExtendStringSize(&sx[1], &sy[1], &sl[1], rx, ry, "AB\nA", -1);
	GetDrawExtendNStringSize(&sx[2], &sy[2], &sl[2], rx, ry, "AB\nA", 4);
	GetDrawExtendFormatStringSize(&sx[3], &sy[3], &sl[3], rx, ry, "%s", "AB\nA");
	GetDrawExtendNStringSizeToHandle(&sx[4], &sy[4], &sl[4], rx, ry, "AB\nA", 4, fh);
	GetDrawExtendFormatStringSizeToHandle(&sx[5], &sy[5], &sl[5], rx, ry, fh, "%s", "AB\nA");
	int sizeSame = 0;
	for (int i = 0; i < 6; i++) sizeSame += sx[i] == sx[0] && sy[i] == sy[0] && sl[i] == sl[0];
	Eq("size variants (6) all equal", sizeSame, 6);

	DRAWCHARINFO c[6][8];
	int cn[6];
	cn[0] = GetDrawExtendStringCharInfoToHandle(c[0], 8, rx, ry, "AB\nA", -1, fh);
	cn[1] = GetDrawExtendStringCharInfo(c[1], 8, rx, ry, "AB\nA", -1);
	cn[2] = GetDrawExtendNStringCharInfo(c[2], 8, rx, ry, "AB\nA", 4);
	cn[3] = GetDrawExtendFormatStringCharInfo(c[3], 8, rx, ry, "%s", "AB\nA");
	cn[4] = GetDrawExtendNStringCharInfoToHandle(c[4], 8, rx, ry, "AB\nA", 4, fh);
	cn[5] = GetDrawExtendFormatStringCharInfoToHandle(c[5], 8, rx, ry, fh, "%s", "AB\nA");
	int infoSame = 0;
	for (int i = 0; i < 6; i++) infoSame += cn[i] == cn[0] && std::memcmp(c[i], c[0], sizeof(DRAWCHARINFO) * (size_t)cn[0]) == 0;
	Eq("charinfo variants (6) all equal", infoSame, 6);

	// ---- NULL / 空 / 無効なフォント ----
	int nx = 7, ny = 7, nl = 7;
	const int r0 = GetDrawExtendStringSize(&nx, &ny, &nl, rx, ry, "", -1);
	Eq("size empty: return / x / y / lines", r0 * 1000 + nx + ny + nl, 0);
	Eq("width NULL / empty", GetDrawExtendStringWidth(rx, nullptr, -1) + GetDrawExtendStringWidth(rx, "", -1), 0);
	Eq("charinfo NULL / empty", GetDrawExtendStringCharInfo(nullptr, 0, rx, ry, nullptr, -1) + GetDrawExtendStringCharInfo(nullptr, 0, rx, ry, "", -1), 0);
	Eq("width bad font", GetDrawExtendStringWidthToHandle(rx, "A", -1, -100), -1);
	Eq("size bad font", GetDrawExtendStringSizeToHandle(nullptr, nullptr, nullptr, rx, ry, "A", -1, -100), -1);
	Eq("charinfo bad font", GetDrawExtendStringCharInfoToHandle(nullptr, 0, rx, ry, "A", -1, -100), -1);
	Eq("charinfo NULL buffer = count", GetDrawExtendStringCharInfo(nullptr, 0, rx, ry, "AB\nA", -1), 4);
}

// ------------------------------------------------------------------------------------------------
// 文字数と位置、2 バイト文字の判定、書式付きの幅
//   文字列 "aあb"( UTF-8：1 + 3 + 1 バイト )
// ------------------------------------------------------------------------------------------------
static void CheckStringPoint()
{
	const char* s = "a\xE3\x81\x82" "b";
	auto eq = [](const char* label, int got, int expected)
	{
		printf("string point: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	eq("GetStringLength", GetStringLength(s), 3);
	eq("GetStringLength(empty / NULL)", GetStringLength("") + GetStringLength(nullptr), 0);
	eq("GetStringPoint(0, 1, 2, 3, 10)", GetStringPoint(s, 0) * 10000 + GetStringPoint(s, 1) * 1000 + GetStringPoint(s, 2) * 100 + GetStringPoint(s, 3) * 10 + GetStringPoint(s, 10), 0 * 10000 + 1 * 1000 + 4 * 100 + 5 * 10 + 5);
	eq("GetStringPoint2(0, 1, 2, 5, 10)", GetStringPoint2(s, 0) * 10000 + GetStringPoint2(s, 1) * 1000 + GetStringPoint2(s, 2) * 100 + GetStringPoint2(s, 5) * 10 + GetStringPoint2(s, 10), 0 * 10000 + 1 * 1000 + 2 * 100 + 3 * 10 + 3);
	eq("GetStringPointWithStrLen(len 4, point 10)", GetStringPointWithStrLen(s, 4, 10), 4);
	eq("GetStringPoint2WithStrLen(len 4, point 10)", GetStringPoint2WithStrLen(s, 4, 10), 2);
	eq("WithStrLen NULL", GetStringPointWithStrLen(nullptr, 1, 1) + GetStringPoint2WithStrLen(nullptr, 1, 1), -2);

	eq("MultiByteCharCheck(UTF-8 'あ' / 'a')", MultiByteCharCheck("\xE3\x81\x82", DX_CHARSET_UTF8) * 10 + MultiByteCharCheck("a", DX_CHARSET_UTF8), 10);
	eq("MultiByteCharCheck(SJIS 0x82A0 / 'a')", MultiByteCharCheck("\x82\xA0", DX_CHARSET_SHFTJIS) * 10 + MultiByteCharCheck("a", DX_CHARSET_SHFTJIS), 10);
	eq("MultiByteCharCheck(bad CharSet -1 / 100)", MultiByteCharCheck("a", -1) + MultiByteCharCheck("a", 100), -2);

	eq("GetDrawFormatStringWidth = GetDrawStringWidth", GetDrawFormatStringWidth("%s%d", "AB", 3), GetDrawStringWidth("AB3", -1));
	eq("GetDrawFormatStringWidthToHandle(default)", GetDrawFormatStringWidthToHandle(DX_DEFAULT_FONT_HANDLE, "%s%d", "AB", 3), GetDrawStringWidth("AB3", -1));
	eq("GetDrawFormatStringWidthToHandle(bad font)", GetDrawFormatStringWidthToHandle(-100, "AB"), -1);
}

// ------------------------------------------------------------------------------------------------
// フォントのキャッシュの、テクスチャの設定( 覚えて返すだけ )
// ------------------------------------------------------------------------------------------------
static void CheckFontCacheFlags()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("font cache flag: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	eq("Get default", GetFontCacheToTextureFlag(), 1);
	eq("Check default font", CheckFontCacheToTextureFlag(DX_DEFAULT_FONT_HANDLE), 1);

	SetFontCacheToTextureFlag(FALSE);
	const int f0 = CreateFontToHandle("Arial", 16, 3);
	SetFontCacheToTextureFlag(TRUE);
	const int f1 = CreateFontToHandle("Arial", 16, 3);
	const int gotTrue = GetFontCacheToTextureFlag();
	SetFontCacheToTextureFlag(FALSE);
	const int gotFalse = GetFontCacheToTextureFlag();
	SetFontCacheToTextureFlag(TRUE);
	eq("Get after Set(TRUE) / Set(FALSE)", gotTrue * 10 + gotFalse, 10);
	eq("Check: font made with FALSE / TRUE", CheckFontCacheToTextureFlag(f0) * 10 + CheckFontCacheToTextureFlag(f1), 1);
	eq("Chache( typo ) aliases: Get / Check", GetFontChacheToTextureFlag() * 10 + CheckFontChacheToTextureFlag(f0), 10);
	SetFontChacheToTextureFlag(FALSE);
	eq("Chache( typo ) Set(FALSE) -> Get", GetFontCacheToTextureFlag(), 0);
	SetFontCacheToTextureFlag(TRUE);
	eq("Check bad handle", CheckFontCacheToTextureFlag(-100), -1);
	DeleteFontToHandle(f0);
	DeleteFontToHandle(f1);

	eq("ColorBitDepth default", GetFontCacheTextureColorBitDepth(), 32);
	SetFontCacheTextureColorBitDepth(16);
	const int d16 = GetFontCacheTextureColorBitDepth();
	SetFontCacheTextureColorBitDepth(8);
	const int d8 = GetFontCacheTextureColorBitDepth();
	SetFontCacheTextureColorBitDepth(32);
	eq("ColorBitDepth Set(16) / Set(8) / Set(32)", d16 * 10000 + d8 * 100 + GetFontCacheTextureColorBitDepth(), 163232);
}

// ------------------------------------------------------------------------------------------------
// フォントごとの文字コード形式( 覚えて返す )
// ------------------------------------------------------------------------------------------------
static void CheckFontCharCodeFormat()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("font charcode: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	const int f = CreateFontToHandle("Arial", 16, 3);
	eq("Get default( = SetUseCharCodeFormat )", GetFontHandleCharCodeFormat(f), GetUseCharCodeFormat());
	eq("Set SHIFTJIS -> return", SetFontCharCodeFormatToHandle(DX_CHARCODEFORMAT_SHIFTJIS, f), 0);
	eq("Get after Set", GetFontHandleCharCodeFormat(f), DX_CHARCODEFORMAT_SHIFTJIS);
	eq("other font is not changed", GetFontHandleCharCodeFormat(DX_DEFAULT_FONT_HANDLE), GetUseCharCodeFormat());
	eq("Set -1 -> back to global", SetFontCharCodeFormatToHandle(-1, f) + GetFontHandleCharCodeFormat(f) * 10, GetUseCharCodeFormat() * 10);
	DeleteFontToHandle(f);
	eq("bad handle: Set", SetFontCharCodeFormatToHandle(DX_CHARCODEFORMAT_UTF8, -100), -1);
	eq("bad handle: Get", GetFontHandleCharCodeFormat(-100), -1);
	eq("default font: Set / Get", SetFontCharCodeFormat(DX_CHARCODEFORMAT_UTF8) * 1000 + GetFontHandleCharCodeFormat(DX_DEFAULT_FONT_HANDLE), DX_CHARCODEFORMAT_UTF8);

	// 文字列を、フォントの形式で読む( 同じ文字列を、別の形式で渡して、UTF-8 と同じ結果になるか )
	const int fu = CreateFontToHandle("Arial", 16, 3);
	const int fs = CreateFontToHandle("Arial", 16, 3);
	const int f16 = CreateFontToHandle("Arial", 16, 3);
	SetFontCharCodeFormatToHandle(DX_CHARCODEFORMAT_SHIFTJIS, fs);
	SetFontCharCodeFormatToHandle(DX_CHARCODEFORMAT_UTF16LE, f16);
	const char u8ai[] = "\xE3\x81\x82\xE3\x81\x84";            // あい
	const char sjisai[] = "\x82\xA0\x82\xA2";                  // あい( SJIS )
	const char u16ai[] = "\x42\x30\x44\x30\x00\x00";            // あい( UTF-16LE )
	const int w8 = GetDrawStringWidthToHandle(u8ai, -1, fu);
	eq("UTF-8 width > 0", w8 > 0, 1);
	eq("SJIS width = UTF-8 width", GetDrawStringWidthToHandle(sjisai, -1, fs) == w8, 1);
	eq("UTF-16LE width = UTF-8 width", GetDrawStringWidthToHandle(u16ai, -1, f16) == w8, 1);
	eq("UTF-16LE width, len 2 bytes = 1 char", GetDrawStringWidthToHandle(u16ai, 2, f16) == GetDrawStringWidthToHandle("\xE3\x81\x82", -1, fu), 1);
	eq("UTF-16LE first byte 0 ( U+0100 ) is not empty", GetDrawStringWidthToHandle("\x00\x01\x00\x00", -1, f16) == GetDrawStringWidthToHandle("\xC4\x80", -1, fu), 1);
	eq("UTF-16LE empty", GetDrawStringWidthToHandle("\x00\x00", -1, f16), 0);
	int x8 = 0, y8 = 0, l8 = 0, xs = 0, ys = 0, ls = 0, x16 = 0, y16 = 0, l16 = 0;
	GetDrawStringSizeToHandle(&x8, &y8, &l8, u8ai, -1, fu);
	GetDrawStringSizeToHandle(&xs, &ys, &ls, sjisai, -1, fs);
	GetDrawStringSizeToHandle(&x16, &y16, &l16, u16ai, -1, f16);
	eq("SJIS size = UTF-8 size", xs == x8 && ys == y8 && ls == l8 && x8 > 0, 1);
	eq("UTF-16LE size = UTF-8 size", x16 == x8 && y16 == y8 && l16 == l8, 1);
	int d8[5] = {}, ds[5] = {}, d16[5] = {};
	const int r8 = GetFontCharInfo(fu, "\xE3\x81\x82", &d8[0], &d8[1], &d8[2], &d8[3], &d8[4]);
	const int rs = GetFontCharInfo(fs, "\x82\xA0", &ds[0], &ds[1], &ds[2], &ds[3], &ds[4]);
	const int r16 = GetFontCharInfo(f16, "\x42\x30\x00\x00", &d16[0], &d16[1], &d16[2], &d16[3], &d16[4]);
	eq("CharInfo SJIS / UTF-16LE = UTF-8", r8 == 0 && rs == 0 && r16 == 0 && std::memcmp(d8, ds, sizeof(d8)) == 0 && std::memcmp(d8, d16, sizeof(d8)) == 0, 1);
	DeleteFontToHandle(fu);
	DeleteFontToHandle(fs);
	DeleteFontToHandle(f16);
}

// ------------------------------------------------------------------------------------------------
// フォント名( CreateFontToHandle、GetFontNameToHandle、GetFontStateToHandle、ChangeFontFromHandle、SetDefaultFontState )
// ------------------------------------------------------------------------------------------------
static void CheckFontName()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("font name: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	auto same = [](const char* a, const char* b) -> int
	{
		return (a != nullptr && b != nullptr && std::strcmp(a, b) == 0) ? 1 : 0;
	};

	const char u8name[] = "\xEF\xBC\xAD\xEF\xBC\xB3 \xE3\x82\xB4\xE3\x82\xB7\xE3\x83\x83\xE3\x82\xAF";   // ＭＳ ゴシック( UTF-8 )
	const char sjisname[] = "\x82\x6C\x82\x72 \x83\x53\x83\x56\x83\x62\x83\x4E";                         // ＭＳ ゴシック( SJIS )
	const char name16[] = "A\0r\0i\0a\0l\0\0";                                                           // Arial( UTF-16LE。12 バイト )
	char buf[256];

	// 既定( UTF-8 )
	const int fu = CreateFontToHandle(u8name, 16, 3);
	eq("UTF-8: GetFontNameToHandle = given name", same(GetFontNameToHandle(fu), u8name), 1);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, nullptr, nullptr, fu);
	eq("UTF-8: GetFontStateToHandle = given name", same(buf, u8name), 1);

	// フォントごとの形式( GetFontStateToHandle だけが変わる。GetFontNameToHandle は作成時のまま )
	SetFontCharCodeFormatToHandle(DX_CHARCODEFORMAT_SHIFTJIS, fu);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, nullptr, nullptr, fu);
	eq("font format SJIS: GetFontStateToHandle = SJIS name", same(buf, sjisname), 1);
	eq("font format SJIS: GetFontNameToHandle not changed", same(GetFontNameToHandle(fu), u8name), 1);

	// 全体設定が SJIS
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS);
	const int fs = CreateFontToHandle(sjisname, 16, 3);
	eq("global SJIS: GetFontNameToHandle = given name", same(GetFontNameToHandle(fs), sjisname), 1);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, nullptr, nullptr, fs);
	eq("global SJIS: GetFontStateToHandle = given name", same(buf, sjisname), 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	eq("back to UTF-8: GetFontNameToHandle not changed", same(GetFontNameToHandle(fs), sjisname), 1);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, nullptr, nullptr, fs);
	eq("back to UTF-8: GetFontStateToHandle = UTF-8 name", same(buf, u8name), 1);

	// 全体設定が UTF-16LE
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	const int f16 = CreateFontToHandle(name16, 16, 3);
	const char* n16 = GetFontNameToHandle(f16);
	eq("global UTF-16LE: GetFontNameToHandle = given name", (n16 != nullptr && std::memcmp(n16, name16, sizeof(name16)) == 0) ? 1 : 0, 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);

	// 無効なハンドル
	eq("bad handle: GetFontNameToHandle = NULL", GetFontNameToHandle(-100) == nullptr ? 1 : 0, 1);

	// ChangeFontFromHandle( 既定のフォントとして使うハンドルを変える )
	char defName[256];
	{
		const char* p = GetFontName();
		std::snprintf(defName, sizeof(defName), "%s", p != nullptr ? p : "");
	}
	const int fc = CreateFontToHandle("Arial", 24, 3);
	const int rc = ChangeFontFromHandle(fc);
	eq("ChangeFontFromHandle: return", rc, 0);
	eq("ChangeFontFromHandle: GetDefaultFontHandle", GetDefaultFontHandle() == fc ? 1 : 0, 1);
	eq("ChangeFontFromHandle: GetFontName", same(GetFontName(), "Arial"), 1);
	int sz = 0, th = 0, ft = 0, cs = 0, es = 0, it = 0;
	GetFontStateToHandle(nullptr, &sz, nullptr, DX_DEFAULT_FONT_HANDLE);
	eq("ChangeFontFromHandle: default font size", sz, 24);
	ChangeFontFromHandle(0);
	eq("ChangeFontFromHandle(0): GetFontName is back", same(GetFontName(), defName), 1);
	eq("ChangeFontFromHandle(0): GetDefaultFontHandle", GetDefaultFontHandle() != fc ? 1 : 0, 1);
	ChangeFontFromHandle(fc);
	ChangeFontFromHandle(-1);
	eq("ChangeFontFromHandle(-1): GetFontName is back", same(GetFontName(), defName), 1);

	// SetDefaultFontState( 設定して読み戻し、元に戻す )
	const int rs = SetDefaultFontState("Arial", 20, 4, -1, -1, 3, 1);
	eq("SetDefaultFontState: return", rs, 0);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, &sz, &th, DX_DEFAULT_FONT_HANDLE, &ft, &cs, &es, &it);
	eq("SetDefaultFontState: name", same(buf, "Arial"), 1);
	eq("SetDefaultFontState: size / thick", sz * 100 + th, 2004);
	eq("SetDefaultFontState: edge size / EDGE flag", es * 10 + ((ft & DX_FONTTYPE_EDGE) != 0 ? 1 : 0), 31);
	eq("SetDefaultFontState: italic", it, 1);
	SetDefaultFontState("", -1, -1, -1, DX_CHARSET_UTF8, -1, 0);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, &sz, &th, DX_DEFAULT_FONT_HANDLE, &ft, &cs, &es, &it);
	eq("SetDefaultFontState restore: name", same(buf, defName), 1);
	eq("SetDefaultFontState restore: size", sz, DEFAULT_FONT_SIZE);
	eq("SetDefaultFontState restore: thick", th, DEFAULT_FONT_THICKNESS);
	eq("SetDefaultFontState restore: italic", it, 0);

	DeleteFontToHandle(fu);
	DeleteFontToHandle(fs);
	DeleteFontToHandle(f16);
	DeleteFontToHandle(fc);
}

// ------------------------------------------------------------------------------------------------
// フォント名の長さ指定版( CreateFontToHandleWithStrLen、ChangeFontWithStrLen、SetDefaultFontStateWithStrLen )
//   長さは、SetUseCharCodeFormat の形式のコード単位の数( UTF-16LE なら 2 バイトで 1 )
// ------------------------------------------------------------------------------------------------
static void CheckFontNameWithStrLen()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("font name: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	auto same = [](const char* a, const char* b) -> int
	{
		return (a != nullptr && b != nullptr && std::strcmp(a, b) == 0) ? 1 : 0;
	};

	const char name16x[] = "A\0r\0i\0a\0l\0X\0Y\0\0";   // ArialXY( UTF-16LE )
	const char ari16[] = "A\0r\0i\0\0";                 // Ari( UTF-16LE。8 バイト )
	char buf[256];
	char defName[256];
	{
		const char* p = GetFontName();
		std::snprintf(defName, sizeof(defName), "%s", p != nullptr ? p : "");
	}

	// CreateFontToHandleWithStrLen
	const int h5 = CreateFontToHandleWithStrLen("ArialXYZ", 5, 16, 3);
	eq("Create: length 5 of ArialXYZ", same(GetFontNameToHandle(h5), "Arial"), 1);
	const int hLong = CreateFontToHandleWithStrLen("Arial", 100, 16, 3);
	eq("Create: length longer than the string", same(GetFontNameToHandle(hLong), "Arial"), 1);
	const int hRef = CreateFontToHandle(nullptr, 16, 3);
	const int h0 = CreateFontToHandleWithStrLen("Arial", 0, 16, 3);
	eq("Create: length 0 = system default font", same(GetFontNameToHandle(h0), GetFontNameToHandle(hRef)), 1);
	const int hNull = CreateFontToHandleWithStrLen(nullptr, 0, 16, 3);
	eq("Create: NULL name = system default font", same(GetFontNameToHandle(hNull), GetFontNameToHandle(hRef)), 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	const int h16 = CreateFontToHandleWithStrLen(name16x, 3, 16, 3);
	const char* n16 = GetFontNameToHandle(h16);
	eq("Create: UTF-16LE length 3 units = Ari", (n16 != nullptr && std::memcmp(n16, ari16, sizeof(ari16)) == 0) ? 1 : 0, 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);

	// ChangeFontWithStrLen
	const int rc = ChangeFontWithStrLen("ArialXYZ", 5, DX_CHARSET_UTF8);
	eq("Change: return", rc, 0);
	eq("Change: length 5 of ArialXYZ", same(GetFontName(), "Arial"), 1);
	ChangeFontWithStrLen("ArialXYZ", 0, DX_CHARSET_UTF8);
	eq("Change: length 0 = no change( empty name is the same )", same(GetFontName(), "Arial"), 1);
	ChangeFontWithStrLen("ArialXYZ", 5, DX_CHARSET_UTF8);
	ChangeFontWithStrLen(nullptr, 0, DX_CHARSET_UTF8);
	eq("Change: NULL name = no change( empty name is the same )", same(GetFontName(), "Arial"), 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	ChangeFontWithStrLen(name16x, 3, DX_CHARSET_UTF8);
	const char* d16 = GetFontName();
	eq("Change: UTF-16LE length 3 units = Ari", (d16 != nullptr && std::memcmp(d16, ari16, sizeof(ari16)) == 0) ? 1 : 0, 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	ChangeFont("", DX_CHARSET_UTF8);
	// 空の名前は「変えない」( 本家の RefreshDefaultFont：名前が空なら、同じ名前として扱う )。直前の UTF-16LE の Ari が、そのまま残る
	const char* e16 = GetFontName();
	eq("Change: empty name does not restore", (e16 != nullptr && std::memcmp(e16, ari16, sizeof(ari16)) == 0) ? 1 : 0, 1);

	// SetDefaultFontStateWithStrLen
	int sz = 0, th = 0, ft = 0, cs = 0, es = 0, it = 0;
	const int rs = SetDefaultFontStateWithStrLen("ArialXYZ", 5, 20, 4, -1, DX_CHARSET_UTF8, 3, 1);
	eq("State: return", rs, 0);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, &sz, &th, DX_DEFAULT_FONT_HANDLE, &ft, &cs, &es, &it);
	eq("State: length 5 of ArialXYZ", same(buf, "Arial"), 1);
	eq("State: size / thick", sz * 100 + th, 2004);
	eq("State: edge size / EDGE flag", es * 10 + ((ft & DX_FONTTYPE_EDGE) != 0 ? 1 : 0), 31);
	eq("State: italic", it, 1);
	SetDefaultFontStateWithStrLen(nullptr, 0, -1, -1, -1, DX_CHARSET_UTF8, -1, 0);
	std::memset(buf, 0, sizeof(buf));
	GetFontStateToHandle(buf, &sz, &th, DX_DEFAULT_FONT_HANDLE, &ft, &cs, &es, &it);
	eq("State: NULL name = system default font", same(buf, defName), 1);
	eq("State: restore size / thick", sz * 100 + th, DEFAULT_FONT_SIZE * 100 + DEFAULT_FONT_THICKNESS);

	DeleteFontToHandle(h5);
	DeleteFontToHandle(hLong);
	DeleteFontToHandle(hRef);
	DeleteFontToHandle(h0);
	DeleteFontToHandle(hNull);
	DeleteFontToHandle(h16);
}

// ------------------------------------------------------------------------------------------------
// システムのフォントの一覧と存在確認( EnumFontName 系、CheckFontName 系 )
//   期待値は、本家の式から出せるものだけ( 入っているフォントの数や順番は、環境で変わるので見ない )
// ------------------------------------------------------------------------------------------------
static void CheckFontList()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("font list: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};

	const char name16[] = "A\0r\0i\0a\0l\0\0";                // Arial( UTF-16LE )
	const char name16x[] = "A\0r\0i\0a\0l\0X\0Y\0\0";         // ArialXY( UTF-16LE )

	// 存在確認
	eq("CheckFontName( Arial )", CheckFontName("Arial"), 1);
	eq("CheckFontName( not exist )", CheckFontName("NoSuchFont_DxLibTest_12345"), 0);
	eq("CheckFontName( NULL ) = any font", CheckFontName(nullptr), 1);
	eq("CheckFontName( empty ) = any font", CheckFontName(""), 1);
	eq("CheckFontName( Arial, CharSet UTF8 )", CheckFontName("Arial", DX_CHARSET_UTF8), 1);
	eq("CheckFontNameWithStrLen( ArialXYZ, 5 )", CheckFontNameWithStrLen("ArialXYZ", 5), 1);
	eq("CheckFontNameWithStrLen( ArialXYZ, 8 )", CheckFontNameWithStrLen("ArialXYZ", 8), 0);
	eq("CheckFontNameWithStrLen( NULL )", CheckFontNameWithStrLen(nullptr, 0), 1);
	eq("CheckFontNameWithStrLen( Arial, 0 ) = any font", CheckFontNameWithStrLen("Arial", 0), 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	const int c5 = CheckFontNameWithStrLen(name16x, 5);
	const int c7 = CheckFontNameWithStrLen(name16x, 7);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	eq("CheckFontNameWithStrLen UTF-16LE: 5 / 7 units", c5 * 10 + c7, 10);

	// 一覧の件数
	const int all = EnumFontNameEx(nullptr, 0, -1);
	eq("EnumFontNameEx( NULL ): count > 0", all > 0 ? 1 : 0, 1);
	eq("EnumFontName( FALSE ) = EnumFontNameEx( -1 )", EnumFontName(nullptr, 0, FALSE) == all ? 1 : 0, 1);
	eq("EnumFontName( TRUE ) <= all", EnumFontName(nullptr, 0, TRUE) <= all ? 1 : 0, 1);
	eq("EnumFontName( JapanOnlyFlag 2 ) = 0", EnumFontName(nullptr, 0, 2), 0);
	eq("EnumFontNameEx( NULL, limit 3 )", EnumFontNameEx(nullptr, 3, -1), all >= 3 ? 3 : all);

	// 一覧の中身( 名前は 64 バイトごと )
	std::vector<char> names((size_t)all * 64 + 64, 0);
	const int got = EnumFontNameEx(names.data(), 0, -1);
	eq("EnumFontNameEx( buffer ): count = NULL count", got, all);
	int bad = 0;
	std::set<std::string> seen;
	for (int i = 0; i < got; i++)
	{
		const char* nm = &names[(size_t)i * 64];
		if (nm[0] == '\0' || nm[0] == '@') bad++;
		seen.insert(nm);
	}
	eq("EnumFontNameEx: no empty name, no @", bad, 0);
	eq("EnumFontNameEx: names are unique", (int)seen.size(), got);
	std::vector<char> few(3 * 64 + 64, 0);
	eq("EnumFontNameEx( buffer, limit 3 )", EnumFontNameEx(few.data(), 3, -1), all >= 3 ? 3 : all);

	// 名前の指定
	const int na = EnumFontNameEx2(nullptr, 0, "Arial", -1);
	eq("EnumFontNameEx2( Arial ): count > 0", na > 0 ? 1 : 0, 1);
	eq("EnumFontNameEx2WithStrLen( ArialXYZ, 5 )", EnumFontNameEx2WithStrLen(nullptr, 0, "ArialXYZ", 5, -1) == na ? 1 : 0, 1);
	eq("EnumFontNameEx2( not exist ) = 0", EnumFontNameEx2(nullptr, 0, "NoSuchFont_DxLibTest_12345", -1), 0);
	std::vector<char> arial((size_t)na * 64 + 64, 0);
	EnumFontNameEx2(arial.data(), 0, "Arial", -1);
	int hasArial = 0;
	for (int i = 0; i < na; i++)
	{
		if (std::strcmp(&arial[(size_t)i * 64], "Arial") == 0) hasArial = 1;
	}
	eq("EnumFontNameEx2( Arial ): has the name Arial", hasArial, 1);

	// 全体設定が UTF-16LE のとき( 名前は 64 バイトごと。UTF-8 に直すと、UTF-8 のときと同じ )
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	const int n16 = EnumFontNameEx2(nullptr, 0, name16, -1);
	std::vector<char> a16((size_t)na * 64 + 64, 0);
	EnumFontNameEx2(a16.data(), 0, name16, -1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	int diff = 0;
	char conv[256];
	for (int i = 0; i < na; i++)
	{
		conv[0] = '\0';
		ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE, &a16[(size_t)i * 64], DX_CHARCODEFORMAT_UTF8, conv);
		if (std::strcmp(conv, &arial[(size_t)i * 64]) != 0) diff++;
	}
	eq("UTF-16LE: count = UTF-8 count", n16 == na ? 1 : 0, 1);
	eq("UTF-16LE: names = UTF-8 names", diff, 0);
}

// ------------------------------------------------------------------------------------------------
// ConvString( 表を使わない組 )が、本家と同じ動きか( 期待値は、本家の ConvString_<元>_TO_<先> を読んで、手で出したもの )
// ------------------------------------------------------------------------------------------------
// 代替フォント( AddSubstitutionFontToHandle、SubSubstitutionFontToHandle )
//   Arial には、ひらがなが無い。代替フォント( システムの既定のフォント )を登録すると、ひらがなだけ、代替フォントで描かれる
//   本家の動き：文字が元のフォントに無いと、代替フォントを登録順に試す。幅、字間、カーニングは、使ったフォントのもの。
//   描く位置は、代替フォントのずれ + 登録時の DrawX、DrawY。ハンドルが無効な代替フォントは、使うときに外される
static void CheckFontSubstitute()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("substitute: %-44s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};

	const char hira[] = "\xE3\x81\x82";    // あ( UTF-8 )
	const char mixed[] = "A\xE3\x81\x82";   // Aあ
	const int bx = 960, by = 190;

	const int fa = CreateFontToHandle("Arial", 16, 3);      // 代替フォントを登録するフォント
	const int fRef = CreateFontToHandle("Arial", 16, 3);    // 代替フォントなしの、比較用
	const int fb = CreateFontToHandle(nullptr, 16, 3);      // 代替フォント( システムの既定のフォント )
	const int fc = CreateFontToHandle("Arial", 16, 3);      // ずれの確認用
	const int fd = CreateFontToHandle("Arial", 16, 3);      // 登録数の確認用
	const int fe = CreateFontToHandle(nullptr, 16, 3);      // 削除してしまう、代替フォント
	const int ff = CreateFontToHandle("Arial", 16, 3);      // 無効な代替フォントの確認用

	// 登録と解除の戻り値
	eq("Add( invalid handle )", AddSubstitutionFontToHandle(-12345, fb, 0, 0), -1);
	eq("Sub( invalid handle )", SubSubstitutionFontToHandle(-12345, fb), -1);
	eq("Sub( not registered )", SubSubstitutionFontToHandle(fa, fb), -1);

	// 代替フォントなしの幅
	const int widthB = GetDrawStringWidthToHandle(hira, -1, fb);
	const int widthRefA = GetDrawStringWidthToHandle("A", -1, fRef);
	const int widthRefHira = GetDrawStringWidthToHandle(hira, -1, fRef);

	// 登録すると、ひらがなは、代替フォントの幅になる。Arial にある文字は、変わらない
	eq("Add( fa, fb )", AddSubstitutionFontToHandle(fa, fb, 0, 0), 0);
	eq("width( hiragana ) = substitute font's", GetDrawStringWidthToHandle(hira, -1, fa), widthB);
	eq("width( A ) unchanged", GetDrawStringWidthToHandle("A", -1, fa), widthRefA);
	eq("width( A + hiragana ) = sum", GetDrawStringWidthToHandle(mixed, -1, fa), widthRefA + widthB);

	// 描いた絵：代替フォントだけで描いたものと同じ( 位置のずれ 0 )
	{
		std::vector<unsigned int> pa, pb;
		auto drawHira = [&](int font, int dx, int dy, std::vector<unsigned int>* out)
		{
			DrawBox(bx, by, bx + 32, by + 32, 0x000000, TRUE);
			DrawStringToHandle(bx + 4 + dx, by + 4 + dy, hira, 0xFFFFFF, font);
			ReadRegion(bx, by, 32, 32, out);
		};
		drawHira(fa, 0, 0, &pa);
		drawHira(fb, 0, 0, &pb);
		int diff = 0, drawn = 0;
		for (size_t i = 0; i < pa.size(); i++)
		{
			if (pa[i] != pb[i]) diff++;
			if ((pa[i] & 0xFFFFFF) != 0) drawn++;
		}
		eq("draw( hiragana ) = substitute font's: diff", diff, 0);
		eq("draw( hiragana ): pixels > 0", drawn > 0 ? 1 : 0, 1);

		// ずれ( 5, 7 )を付けて登録すると、代替フォントだけで、( 5, 7 )ずらして描いたものと同じ
		eq("Add( fc, fb, 5, 7 )", AddSubstitutionFontToHandle(fc, fb, 5, 7), 0);
		drawHira(fc, 0, 0, &pa);
		drawHira(fb, 5, 7, &pb);
		diff = 0;
		for (size_t i = 0; i < pa.size(); i++) if (pa[i] != pb[i]) diff++;
		eq("draw( offset 5, 7 ) = substitute font's: diff", diff, 0);

		// 文字情報の位置も、ずれ分だけ進む( 横書き：DrawX = ずれ X )
		DRAWCHARINFO info[2];
		std::memset(info, 0, sizeof(info));
		const int n = GetDrawStringCharInfoToHandle(info, 2, hira, -1, fc, FALSE);
		eq("CharInfo: count", n, 1);
		eq("CharInfo: DrawX = offset X", (int)info[0].DrawX, 5);
		eq("CharInfo: SizeX = substitute font's width", (int)info[0].SizeX, widthB);
	}

	// 解除すると、元のフォントだけに戻る
	eq("Sub( fa, fb )", SubSubstitutionFontToHandle(fa, fb), 0);
	eq("Sub( fa, fb ) again", SubSubstitutionFontToHandle(fa, fb), -1);
	eq("width( hiragana ) after Sub = Arial alone", GetDrawStringWidthToHandle(hira, -1, fa), widthRefHira);

	// 登録は 16 個まで
	int okCount = 0;
	for (int i = 0; i < 16; i++) if (AddSubstitutionFontToHandle(fd, fb, 0, 0) == 0) okCount++;
	eq("Add x16", okCount, 16);
	eq("Add 17th", AddSubstitutionFontToHandle(fd, fb, 0, 0), -1);
	eq("Sub then Add again", SubSubstitutionFontToHandle(fd, fb) + AddSubstitutionFontToHandle(fd, fb, 0, 0), 0);

	// 無効になった代替フォントは、使うときに外される( その 1 回は、描けず、幅は 0。次からは、元のフォントだけ )
	eq("Add( ff, fe )", AddSubstitutionFontToHandle(ff, fe, 0, 0), 0);
	DeleteFontToHandle(fe);
	eq("width( hiragana ), invalid substitute: first", GetDrawStringWidthToHandle(hira, -1, ff), 0);
	eq("width( hiragana ), invalid substitute: second", GetDrawStringWidthToHandle(hira, -1, ff), widthRefHira);
	eq("Sub( ff, fe ) = already removed", SubSubstitutionFontToHandle(ff, fe), -1);

	DeleteFontToHandle(fa);
	DeleteFontToHandle(fRef);
	DeleteFontToHandle(fb);
	DeleteFontToHandle(fc);
	DeleteFontToHandle(fd);
	DeleteFontToHandle(ff);
}

// 文字の画像置き換え( AddFontImageToHandle、SubFontImageToHandle )
//   本家の動き：最初の 1 文字だけを使う。同じ文字は上書き。256 文字まで。送り幅は AddX。カーニングは無い。
//   画像は、位置のずれ( DrawX、DrawY )だけずらして、そのまま描く。縁は描かない。元のフォントに無い文字は、代替フォントの画像も使える
static void CheckFontImage(const int g)    // g：置き換える画像( 8x8、赤で塗ってある。作り方は main のループ側を参照 )
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("image: %-52s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};

	const char hira[] = "\xE3\x81\x82";    // あ( UTF-8 )
	const int bx = 960, by = 190;

	const int f = CreateFontToHandle("Arial", 16, 3);       // 画像を登録するフォント
	const int fRef = CreateFontToHandle("Arial", 16, 3);    // 登録なしの、比較用

	// 登録と解除の戻り値
	eq("Add( invalid handle )", AddFontImageToHandle(-12345, "Q", g, 0, 0, 0), -1);
	eq("Sub( invalid handle )", SubFontImageToHandle(-12345, "Q"), -1);
	eq("Sub( not registered )", SubFontImageToHandle(f, "Q"), -1);

	// 送り幅は AddX
	const int widthRefQ = GetDrawStringWidthToHandle("Q", -1, fRef);
	eq("Add( f, Q, AddX 20 )", AddFontImageToHandle(f, "Q", g, 3, 2, 20), 0);
	eq("width( Q ) = AddX", GetDrawStringWidthToHandle("Q", -1, f), 20);
	eq("width( QQ ) = AddX x 2", GetDrawStringWidthToHandle("QQ", -1, f), 40);
	eq("width( Q ) of another font is not changed", GetDrawStringWidthToHandle("Q", -1, fRef), widthRefQ);

	// 同じ文字は上書き。WithStrLen は、最初の 1 文字( 長さはバイト数 )だけを使う
	eq("Add again( overwrite, AddX 25 )", AddFontImageToHandle(f, "Q", g, 3, 2, 25), 0);
	eq("width( Q ) after overwrite", GetDrawStringWidthToHandle("Q", -1, f), 25);
	eq("AddWithStrLen( QX, 1 byte, AddX 30 )", AddFontImageToHandleWithStrLen(f, "QX", 1, g, 3, 2, 30), 0);
	eq("width( Q ) after overwrite by WithStrLen", GetDrawStringWidthToHandle("Q", -1, f), 30);
	eq("width( X ) is not replaced", GetDrawStringWidthToHandle("X", -1, f), GetDrawStringWidthToHandle("X", -1, fRef));
	eq("SubWithStrLen( QX, 1 byte )", SubFontImageToHandleWithStrLen(f, "QX", 1), 0);
	eq("width( Q ) after Sub = Arial alone", GetDrawStringWidthToHandle("Q", -1, f), widthRefQ);
	eq("Sub again", SubFontImageToHandle(f, "Q"), -1);

	// 登録は 256 文字まで。満杯でも、登録済みの文字は上書きできる
	auto enc = [](int index, char* out)
	{
		const unsigned int c = 0x4E00u + (unsigned int)index;   // U+4E00 から( UTF-8 の 3 バイト )
		out[0] = (char)(0xE0 | (c >> 12));
		out[1] = (char)(0x80 | ((c >> 6) & 0x3F));
		out[2] = (char)(0x80 | (c & 0x3F));
		out[3] = 0;
	};
	char ch[4];
	int okCount = 0;
	for (int i = 0; i < 256; i++)
	{
		enc(i, ch);
		if (AddFontImageToHandle(f, ch, g, 0, 0, 1) == 0) okCount++;
	}
	eq("Add x256", okCount, 256);
	enc(256, ch);
	eq("Add 257th", AddFontImageToHandle(f, ch, g, 0, 0, 1), -1);
	enc(0, ch);
	eq("Add registered one when full( overwrite )", AddFontImageToHandle(f, ch, g, 0, 0, 2), 0);
	enc(5, ch);
	eq("Sub one", SubFontImageToHandle(f, ch), 0);
	enc(256, ch);
	eq("Add new one after Sub", AddFontImageToHandle(f, ch, g, 0, 0, 1), 0);

	// 描いた絵：( DrawX, DrawY ) = ( 8, 9 ) で描いたものは、( 3, 2 ) で、( 5, 7 ) ずらして描いたものと同じ
	{
		const int fa = CreateFontToHandle("Arial", 16, 3);
		const int fb = CreateFontToHandle("Arial", 16, 3);
		eq("Add( fa, Q, 8, 9 )", AddFontImageToHandle(fa, "Q", g, 8, 9, 20), 0);
		eq("Add( fb, Q, 3, 2 )", AddFontImageToHandle(fb, "Q", g, 3, 2, 20), 0);
		std::vector<unsigned int> pa, pb;
		auto drawQ = [&](int font, int dx, int dy, std::vector<unsigned int>* out)
		{
			DrawBox(bx, by, bx + 32, by + 32, 0x808080, TRUE);
			DrawStringToHandle(bx + 4 + dx, by + 4 + dy, "Q", 0xFFFFFF, font);
			ReadRegion(bx, by, 32, 32, out);
		};
		drawQ(fa, 0, 0, &pa);
		drawQ(fb, 5, 7, &pb);
		int diff = 0, changed = 0;
		for (size_t i = 0; i < pa.size(); i++)
		{
			if (pa[i] != pb[i]) diff++;
			if (pa[i] != pa[0]) changed++;   // pa[0] は、画像の外( 背景 )
		}
		eq("draw( image ) offset ( 8, 9 ) = ( 3, 2 ) + ( 5, 7 ): diff", diff, 0);
		eq("draw( image ): pixels changed > 0", changed > 0 ? 1 : 0, 1);
		DeleteFontToHandle(fa);
		DeleteFontToHandle(fb);
	}

	// 元のフォントに無い文字は、代替フォントの画像を使う。元のフォントにある文字は、代替フォントへ行かない
	{
		const int fm = CreateFontToHandle("Arial", 16, 3);
		const int fs = CreateFontToHandle(nullptr, 16, 3);
		eq("Add( fs, hiragana, AddX 30 )", AddFontImageToHandle(fs, hira, g, 0, 0, 30), 0);
		eq("Add( fm, fs )", AddSubstitutionFontToHandle(fm, fs, 0, 0), 0);
		eq("width( hiragana ) = image of the substitute font", GetDrawStringWidthToHandle(hira, -1, fm), 30);
		eq("width( Q ) = Arial's own", GetDrawStringWidthToHandle("Q", -1, fm), widthRefQ);
		DeleteFontToHandle(fm);
		DeleteFontToHandle(fs);
	}

	DeleteFontToHandle(f);
	DeleteFontToHandle(fRef);
	DeleteGraph(g);
}

static void CheckConvStringUnicode()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("conv string: %-52s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	char out[64];
	auto bytesEq = [&](const void* expected, size_t n) { return std::memcmp(out, expected, n) == 0 ? 1 : 0; };
	const int U8 = DX_CHARCODEFORMAT_UTF8, L16 = DX_CHARCODEFORMAT_UTF16LE, B16 = DX_CHARCODEFORMAT_UTF16BE;
	const int L32 = DX_CHARCODEFORMAT_UTF32LE, AS = DX_CHARCODEFORMAT_ASCII;

	std::memset(out, 0x7f, sizeof(out));
	int r = ConvString("a\xE3\x81\x82", -1, U8, out, 64, L16);
	eq("UTF-8 -> UTF-16LE: size", r, 6);
	eq("UTF-8 -> UTF-16LE: bytes", bytesEq("a\0\x42\x30\0\0", 6), 1);

	r = ConvString("a\x80" "b", -1, U8, out, 64, L16);
	eq("UTF-8 bad lead byte: stops there( size )", r, 4);
	eq("UTF-8 bad lead byte: bytes", bytesEq("a\0\0\0", 4), 1);

	r = ConvString("a\xE3\x81\x82" "b", -1, U8, out, 64, AS);
	eq("UTF-8 -> ASCII: unencodable char is skipped( size )", r, 3);
	eq("UTF-8 -> ASCII: bytes", bytesEq("ab\0", 3), 1);

	r = ConvString("\xF0\x9F\x98\x80", -1, U8, out, 64, L16);
	eq("UTF-8 U+1F600 -> UTF-16LE: size", r, 6);
	eq("UTF-8 U+1F600 -> UTF-16LE: bytes", bytesEq("\x3D\xD8\x00\xDE\0\0", 6), 1);
	r = ConvString("\xF0\x9F\x98\x80", -1, U8, out, 64, B16);
	eq("UTF-8 U+1F600 -> UTF-16BE: bytes", r == 6 && bytesEq("\xD8\x3D\xDE\x00\0\0", 6), 1);

	r = ConvString("\x00\x00\x11\x00", -1, L32, out, 64, L16);
	eq("UTF-32LE 0x110000 -> UTF-16: skipped( size )", r, 2);

	r = ConvString("abc", -1, U8, out, 6, L16);
	eq("small buffer 6: size", r, 6);
	eq("small buffer 6: bytes", bytesEq("a\0b\0\0\0", 6), 1);
	eq("buffer smaller than one unit -> 0", ConvString("abc", -1, U8, out, 1, L16), 0);
	eq("Dest NULL: size only", ConvString("abc", -1, U8, nullptr, 0, L16), 8);

	r = ConvString("\xE3\x81\x82", 1, U8, out, 64, L16);
	eq("length cuts inside a char: whole char is read( size )", r, 4);
	eq("length cuts inside a char: bytes", bytesEq("\x42\x30\0\0", 4), 1);

	r = ConvString("ab\0cd", 5, U8, out, 64, L16);
	eq("NUL stops even if length is longer", r, 6);

	// 文字の通り道が、ほかのフォント処理で崩れていないか( UTF-16 の入力 )
	r = ConvString("\x3D\xD8\x00\xDE\0\0", -1, L16, out, 64, U8);
	eq("UTF-16LE surrogate pair -> UTF-8: size", r, 5);
	eq("UTF-16LE surrogate pair -> UTF-8: bytes", bytesEq("\xF0\x9F\x98\x80\0", 5), 1);
}

// ------------------------------------------------------------------------------------------------
// ConvString( 表を使う形式、同じ形式どうし )が、本家と同じ動きか
//   期待値は、本家の ConvString を読んで手で出したもの( 文字の対応は、Windows の MultiByteToWideChar の結果 )
//   バイト列の期待値は、ヌル文字まで含む
// ------------------------------------------------------------------------------------------------
static void CheckConvStringTable()
{
	auto eq = [](const char* label, int got, int expected)
	{
		printf("conv table: %-52s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : "   <-- NG");
	};
	char out[64];
	// 文字列を変換して、サイズと、バイト列( 期待値の長さ分 )を確かめる
	auto check = [&](const char* label, const char* src, int srcFmt, int destFmt, const char* expected, size_t n)
	{
		std::memset(out, 0x7f, sizeof(out));
		const int r = ConvString(src, -1, srcFmt, out, 64, destFmt);
		char name[96];
		snprintf(name, sizeof(name), "%s: size", label);
		eq(name, r, (int)n);
		snprintf(name, sizeof(name), "%s: bytes", label);
		eq(name, std::memcmp(out, expected, n) == 0 ? 1 : 0, 1);
	};
	const int SJ = DX_CHARCODEFORMAT_SHIFTJIS, GB = DX_CHARCODEFORMAT_GB2312, UH = DX_CHARCODEFORMAT_UHC, B5 = DX_CHARCODEFORMAT_BIG5;
	const int W12 = DX_CHARCODEFORMAT_WINDOWS_1252, I15 = DX_CHARCODEFORMAT_ISO_IEC_8859_15;
	const int U8 = DX_CHARCODEFORMAT_UTF8, L16 = DX_CHARCODEFORMAT_UTF16LE, AS = DX_CHARCODEFORMAT_ASCII;

	// SJIS( 組ごとの関数がある組 )
	check("SJIS -> UTF-8", "A\x82\xA0\x83\x41", SJ, U8, "A\xE3\x81\x82\xE3\x82\xA2\0", 8);
	check("SJIS 0x8160 -> UTF-8 ( U+FF5E )", "\x81\x60", SJ, U8, "\xEF\xBD\x9E\0", 4);
	check("UTF-8 -> SJIS ( U+1F600 is skipped )", "A\xE3\x81\x82\xE3\x82\xA2\xF0\x9F\x98\x80", U8, SJ, "A\x82\xA0\x83\x41\0", 6);
	check("UTF-8 U+FF5E -> SJIS", "\xEF\xBD\x9E", U8, SJ, "\x81\x60\0", 3);
	check("UTF-8 U+301C -> SJIS ( not in the table, skipped )", "\xE3\x80\x9C", U8, SJ, "\0", 1);
	std::memset(out, 0x7f, sizeof(out));
	int r = ConvString("A\xE3\x81\x82\xE3\x82\xA2", -1, U8, out, 5, SJ);
	eq("UTF-8 -> SJIS, buffer 5: size", r, 4);
	eq("UTF-8 -> SJIS, buffer 5: bytes", std::memcmp(out, "A\x82\xA0\0", 4) == 0 ? 1 : 0, 1);

	// GB2312、UHC、BIG5( 共通の処理 )
	check("GB2312 -> UTF-8", "A\xD6\xD0", GB, U8, "A\xE4\xB8\xAD\0", 5);
	check("UTF-8 -> GB2312", "A\xE4\xB8\xAD", U8, GB, "A\xD6\xD0\0", 4);
	check("UHC -> UTF-8", "\xC7\xD1", UH, U8, "\xED\x95\x9C\0", 4);
	check("UTF-8 -> UHC", "\xED\x95\x9C", U8, UH, "\xC7\xD1\0", 3);
	check("BIG5 -> UTF-8", "\xA4\xA4", B5, U8, "\xE4\xB8\xAD\0", 4);
	check("UTF-8 -> BIG5", "\xE4\xB8\xAD", U8, B5, "\xA4\xA4\0", 3);
	check("SJIS -> GB2312", "\x82\xA0", SJ, GB, "\xA4\xA2\0", 3);
	check("GB2312 -> SJIS", "\xA4\xA2", GB, SJ, "\x82\xA0\0", 3);
	check("ASCII -> SJIS", "ab", AS, SJ, "ab\0", 3);
	check("GB2312 -> ASCII ( the kanji is skipped )", "A\xD6\xD0" "B", GB, AS, "AB\0", 3);

	// Windows-1252、ISO-8859-15
	check("Windows-1252 0x80 -> UTF-8", "\x80", W12, U8, "\xE2\x82\xAC\0", 4);
	check("ISO-8859-15 0xA4 -> UTF-8", "\xA4", I15, U8, "\xE2\x82\xAC\0", 4);
	check("UTF-8 euro -> Windows-1252", "\xE2\x82\xAC", U8, W12, "\x80\0", 2);
	check("UTF-8 euro -> ISO-8859-15", "\xE2\x82\xAC", U8, I15, "\xA4\0", 2);
	check("UTF-8 U+00A4 -> ISO-8859-15 ( old entry remains )", "\xC2\xA4", U8, I15, "\xA4\0", 2);
	check("UTF-8 U+00A4 -> Windows-1252", "\xC2\xA4", U8, W12, "\xA4\0", 2);

	// 共通の処理の、バッファの扱い
	std::memset(out, 0x7f, sizeof(out));
	r = ConvString("A\xE4\xB8\xAD", -1, U8, out, 3, GB);
	eq("UTF-8 -> GB2312, buffer 3: size", r, 2);
	eq("UTF-8 -> GB2312, buffer 3: bytes", std::memcmp(out, "A\0", 2) == 0 ? 1 : 0, 1);
	eq("GB2312 -> UTF-8, Dest NULL, buffer 64: size", ConvString("A\xD6\xD0", -1, GB, nullptr, 64, U8), 5);
	eq("ASCII -> SJIS, Dest NULL, buffer 0: size", ConvString("a", -1, AS, nullptr, 0, SJ), 0);

	// 同じ形式どうし( そのままコピー )
	check("SJIS -> SJIS", "A\x82\xA0", SJ, SJ, "A\x82\xA0\0", 4);
	std::memset(out, 0x7f, sizeof(out));
	r = ConvString("a\0b\0\0\0", -1, L16, out, 4, L16);
	eq("UTF-16LE -> UTF-16LE, buffer 4: size", r, 4);
	eq("UTF-16LE -> UTF-16LE, buffer 4: bytes", std::memcmp(out, "a\0\0\0", 4) == 0 ? 1 : 0, 1);
	eq("UTF-8 -> UTF-8, Dest NULL: size", ConvString("abc", -1, U8, nullptr, 0, U8), 4);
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

	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int frame = 0;
	while (ProcessMessage() == 0)
	{
		GetHitKeyStateAll(nowKeys);
		if (nowKeys[KEY_INPUT_ESCAPE]) break;
		const bool run = frame == 2 || (nowKeys[KEY_INPUT_W] && !prevKeys[KEY_INPUT_W]);
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));

		ClearDrawScreen();
		if (run)
		{
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawBright(200, 100, 50);
			// 文字の画像置き換え用の画像( 赤。描画先を切り替えたら ClearDrawScreen が要る。scr の表示を消さないよう、scr より先に作る )
			const int img = MakeScreen(8, 8, FALSE);
			SetDrawScreen(img);
			ClearDrawScreen();
			DrawBox(0, 0, 8, 8, 0xFF0000, TRUE);
			const int scr = MakeScreen(1100, 240, FALSE);
			SetDrawScreen(scr);
			ClearDrawScreen();
			CheckModiString(460, 130);
			CheckExtendInfo();
			CheckStringPoint();
			CheckFontCacheFlags();
			CheckFontCharCodeFormat();
			CheckFontName();
			CheckFontNameWithStrLen();
			CheckFontList();
			CheckFontSubstitute();
			CheckFontImage(img);
			CheckConvStringUnicode();
			CheckConvStringTable();
			printf("===== COMPLETE (main3) =====\n");
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(scr);
			SetDrawBright(255, 255, 255);
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}



