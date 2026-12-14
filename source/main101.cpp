// ================================================================================================
// DX12Lib の確認用プログラム( 垂直同期・FPS・ウインドウ、文字列の ToZBuffer 系 36 個、公開関数 )
// 起動すると、垂直同期・FPS・ウインドウの確認を実行して、結果をコンソールに出す( 行頭は「time:」)。
// 続けて、3 フレーム目に文字列の ToZBuffer 系の確認を実行する( 行頭は「ztext:」)。W キーで、この確認だけをもう一度実行する。ESC で終了。
// ztext の確認のあとに、公開関数( SetDrawCustomBlendMode、ScreenCopy、LoadPauseGraph )の確認を実行する( 行頭は「pub:」)。
// ztext の確認のあとに、非公開_2 の確認を実行する( 行頭は「add:」。W キーでも一緒に実行する )。
// 以下は、文字列の ToZBuffer 系の説明。
// 期待値は、本家の DrawZBuffer_Pre / Post から出した：描く間は DrawZ が MASK で 0.0、CLEAR で 0.9、ブレンドは DESTCOLOR( 色は変わらない )、
//   アルファテストは GREATER 0、Z書き込み ON、比較 ALWAYS。文字は白で描く。描いたあとは設定が戻る。戻り値は常に 0。
// 確かめ方：同じ引数の通常の文字描画( 白、縁なし )で、文字の画素の位置を調べる。その位置が、ToZBuffer の MASK で深度 0.0( 後から描く z 0.5 の赤が隠れる )、
//   CLEAR で深度 0.9( z 0.5 の赤の上に、z 0.7 の青が通る )になっていて、文字の外は変わらない( MASK：赤、CLEAR：赤のまま )こと。
// 行頭は「ztext:」。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
// ================================================================================================
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include "graphic/screen/screen_internal.h"
#include "graphic/mask/mask.h"
#include "graphic/mask/mask_internal.h"
#include "window/input/input_internal.h"
#include "system/system_internal.h"
#include "graphic/image/image_internal.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static int g_NgCount = 0;
static int g_TimeNgCount = 0; // 垂直同期・FPS・ウインドウの確認の NG 数
static int FontHandle = -1; // 確認に使う、縁なしのフォント( 通常のフォント )

static const int RegionW = 128;
static const int RegionH = 64;

static void CheckInt(const char* label, int got, int expected)
{
	if (got != expected) g_NgCount++;
	printf("ztext: %-60s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

static void ZFill(float z, unsigned int color)
{
	SetDrawZ(z);
	DrawBox(0, 0, RegionW, RegionH, color, TRUE);
}

// 描画先( scr )の全体を読む。1 画素 4 バイト( R、G、B、A )
static bool ReadAll(int scr, std::vector<unsigned char>& rgba)
{
	return Screen_ReadRect(scr, 0, 0, RegionW, RegionH, rgba);
}

static unsigned int RgbAt(const std::vector<unsigned char>& rgba, int i)
{
	return ((unsigned int)rgba[(size_t)i * 4] << 16) | ((unsigned int)rgba[(size_t)i * 4 + 1] << 8) | (unsigned int)rgba[(size_t)i * 4 + 2];
}

struct ZCase
{
	const char* Name;
	void (*Normal)();
	int (*ToZBuffer)(int);
};

#define CASE(NAME, NORMAL, ZB) { NAME, []() { (void)NORMAL; }, [](int m) -> int { return ZB; } }

static const ZCase g_Cases[] =
{
	CASE("DrawStringToZBuffer", (DrawString(8, 8, "AB", 0xFFFFFF, 0)), (DrawStringToZBuffer(8, 8, "AB", m))),
	CASE("DrawNStringToZBuffer", (DrawNString(8, 8, "ABCD", 2, 0xFFFFFF, 0)), (DrawNStringToZBuffer(8, 8, "ABCD", 2, m))),
	CASE("DrawVStringToZBuffer", (DrawVString(8, 8, "AB", 0xFFFFFF, 0)), (DrawVStringToZBuffer(8, 8, "AB", m))),
	CASE("DrawNVStringToZBuffer", (DrawNVString(8, 8, "ABCD", 2, 0xFFFFFF, 0)), (DrawNVStringToZBuffer(8, 8, "ABCD", 2, m))),
	CASE("DrawFormatStringToZBuffer", (DrawFormatString(8, 8, 0xFFFFFF, "%s%c", "A", 'B')), (DrawFormatStringToZBuffer(8, 8, m, "%s%c", "A", 'B'))),
	CASE("DrawFormatVStringToZBuffer", (DrawFormatVString(8, 8, 0xFFFFFF, "%s%c", "A", 'B')), (DrawFormatVStringToZBuffer(8, 8, m, "%s%c", "A", 'B'))),
	CASE("DrawExtendStringToZBuffer", (DrawExtendString(8, 8, 2.0, 1.5, "AB", 0xFFFFFF, 0)), (DrawExtendStringToZBuffer(8, 8, 2.0, 1.5, "AB", m))),
	CASE("DrawExtendNStringToZBuffer", (DrawExtendNString(8, 8, 2.0, 1.5, "ABCD", 2, 0xFFFFFF, 0)), (DrawExtendNStringToZBuffer(8, 8, 2.0, 1.5, "ABCD", 2, m))),
	CASE("DrawExtendVStringToZBuffer", (DrawExtendVString(8, 8, 2.0, 1.5, "AB", 0xFFFFFF, 0)), (DrawExtendVStringToZBuffer(8, 8, 2.0, 1.5, "AB", m))),
	CASE("DrawExtendNVStringToZBuffer", (DrawExtendNVString(8, 8, 2.0, 1.5, "ABCD", 2, 0xFFFFFF, 0)), (DrawExtendNVStringToZBuffer(8, 8, 2.0, 1.5, "ABCD", 2, m))),
	CASE("DrawExtendFormatStringToZBuffer", (DrawExtendFormatString(8, 8, 2.0, 1.5, 0xFFFFFF, "%s%c", "A", 'B')), (DrawExtendFormatStringToZBuffer(8, 8, 2.0, 1.5, m, "%s%c", "A", 'B'))),
	CASE("DrawExtendFormatVStringToZBuffer", (DrawExtendFormatVString(8, 8, 2.0, 1.5, 0xFFFFFF, "%s%c", "A", 'B')), (DrawExtendFormatVStringToZBuffer(8, 8, 2.0, 1.5, m, "%s%c", "A", 'B'))),
	CASE("DrawRotaStringToZBuffer", (DrawRotaString(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, 0, FALSE, "AB")), (DrawRotaStringToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, m, FALSE, "AB"))),
	CASE("DrawRotaNStringToZBuffer", (DrawRotaNString(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, 0, TRUE, "ABCD", 2)), (DrawRotaNStringToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, m, TRUE, "ABCD", 2))),
	CASE("DrawRotaFormatStringToZBuffer", (DrawRotaFormatString(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, 0, FALSE, "%s%c", "A", 'B')), (DrawRotaFormatStringToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, m, FALSE, "%s%c", "A", 'B'))),
	CASE("DrawModiStringToZBuffer", (DrawModiString(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, 0, FALSE, "AB")), (DrawModiStringToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, m, FALSE, "AB"))),
	CASE("DrawModiNStringToZBuffer", (DrawModiNString(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, 0, TRUE, "ABCD", 2)), (DrawModiNStringToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, m, TRUE, "ABCD", 2))),
	CASE("DrawModiFormatStringToZBuffer", (DrawModiFormatString(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, 0, FALSE, "%s%c", "A", 'B')), (DrawModiFormatStringToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, m, FALSE, "%s%c", "A", 'B'))),
	CASE("DrawStringToHandleToZBuffer", (DrawStringToHandle(8, 8, "AB", 0xFFFFFF, FontHandle, 0, FALSE)), (DrawStringToHandleToZBuffer(8, 8, "AB", FontHandle, m, FALSE))),
	CASE("DrawNStringToHandleToZBuffer", (DrawNStringToHandle(8, 8, "ABCD", 2, 0xFFFFFF, FontHandle, 0, TRUE)), (DrawNStringToHandleToZBuffer(8, 8, "ABCD", 2, FontHandle, m, TRUE))),
	CASE("DrawVStringToHandleToZBuffer", (DrawVStringToHandle(8, 8, "AB", 0xFFFFFF, FontHandle, 0)), (DrawVStringToHandleToZBuffer(8, 8, "AB", FontHandle, m))),
	CASE("DrawNVStringToHandleToZBuffer", (DrawNVStringToHandle(8, 8, "ABCD", 2, 0xFFFFFF, FontHandle, 0)), (DrawNVStringToHandleToZBuffer(8, 8, "ABCD", 2, FontHandle, m))),
	CASE("DrawFormatStringToHandleToZBuffer", (DrawFormatStringToHandle(8, 8, 0xFFFFFF, FontHandle, "%s%c", "A", 'B')), (DrawFormatStringToHandleToZBuffer(8, 8, FontHandle, m, "%s%c", "A", 'B'))),
	CASE("DrawFormatVStringToHandleToZBuffer", (DrawFormatVStringToHandle(8, 8, 0xFFFFFF, FontHandle, "%s%c", "A", 'B')), (DrawFormatVStringToHandleToZBuffer(8, 8, FontHandle, m, "%s%c", "A", 'B'))),
	CASE("DrawExtendStringToHandleToZBuffer", (DrawExtendStringToHandle(8, 8, 2.0, 1.5, "AB", 0xFFFFFF, FontHandle, 0, FALSE)), (DrawExtendStringToHandleToZBuffer(8, 8, 2.0, 1.5, "AB", FontHandle, m, FALSE))),
	CASE("DrawExtendNStringToHandleToZBuffer", (DrawExtendNStringToHandle(8, 8, 2.0, 1.5, "ABCD", 2, 0xFFFFFF, FontHandle, 0, TRUE)), (DrawExtendNStringToHandleToZBuffer(8, 8, 2.0, 1.5, "ABCD", 2, FontHandle, m, TRUE))),
	CASE("DrawExtendVStringToHandleToZBuffer", (DrawExtendVStringToHandle(8, 8, 2.0, 1.5, "AB", 0xFFFFFF, FontHandle, 0)), (DrawExtendVStringToHandleToZBuffer(8, 8, 2.0, 1.5, "AB", FontHandle, m))),
	CASE("DrawExtendNVStringToHandleToZBuffer", (DrawExtendNVStringToHandle(8, 8, 2.0, 1.5, "ABCD", 2, 0xFFFFFF, FontHandle, 0)), (DrawExtendNVStringToHandleToZBuffer(8, 8, 2.0, 1.5, "ABCD", 2, FontHandle, m))),
	CASE("DrawExtendFormatStringToHandleToZBuffer", (DrawExtendFormatStringToHandle(8, 8, 2.0, 1.5, 0xFFFFFF, FontHandle, "%s%c", "A", 'B')), (DrawExtendFormatStringToHandleToZBuffer(8, 8, 2.0, 1.5, FontHandle, m, "%s%c", "A", 'B'))),
	CASE("DrawExtendFormatVStringToHandleToZBuffer", (DrawExtendFormatVStringToHandle(8, 8, 2.0, 1.5, 0xFFFFFF, FontHandle, "%s%c", "A", 'B')), (DrawExtendFormatVStringToHandleToZBuffer(8, 8, 2.0, 1.5, FontHandle, m, "%s%c", "A", 'B'))),
	CASE("DrawRotaStringToHandleToZBuffer", (DrawRotaStringToHandle(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, FontHandle, 0, FALSE, "AB")), (DrawRotaStringToHandleToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, FontHandle, m, FALSE, "AB"))),
	CASE("DrawRotaNStringToHandleToZBuffer", (DrawRotaNStringToHandle(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, FontHandle, 0, TRUE, "ABCD", 2)), (DrawRotaNStringToHandleToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, FontHandle, m, TRUE, "ABCD", 2))),
	CASE("DrawRotaFormatStringToHandleToZBuffer", (DrawRotaFormatStringToHandle(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, 0xFFFFFF, FontHandle, 0, FALSE, "%s%c", "A", 'B')), (DrawRotaFormatStringToHandleToZBuffer(40, 30, 1.5, 1.2, 8.0, 8.0, 0.4, FontHandle, m, FALSE, "%s%c", "A", 'B'))),
	CASE("DrawModiStringToHandleToZBuffer", (DrawModiStringToHandle(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, FontHandle, 0, FALSE, "AB")), (DrawModiStringToHandleToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, FontHandle, m, FALSE, "AB"))),
	CASE("DrawModiNStringToHandleToZBuffer", (DrawModiNStringToHandle(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, FontHandle, 0, TRUE, "ABCD", 2)), (DrawModiNStringToHandleToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, FontHandle, m, TRUE, "ABCD", 2))),
	CASE("DrawModiFormatStringToHandleToZBuffer", (DrawModiFormatStringToHandle(10, 10, 90, 16, 84, 50, 14, 44, 0xFFFFFF, FontHandle, 0, FALSE, "%s%c", "A", 'B')), (DrawModiFormatStringToHandleToZBuffer(10, 10, 90, 16, 84, 50, 14, 44, FontHandle, m, FALSE, "%s%c", "A", 'B'))),
};

static void SetupState()
{
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	SetDrawAlphaTest(-1, 0);
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	SetZBufferCmpType(DX_CMP_LESSEQUAL);
	SetDrawZ(0.2f);
}

static void CheckOne(int scr, const ZCase& c)
{
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int blue = GetColor(0, 0, 200);
	char name[160];
	std::vector<unsigned char> px;
	const int total = RegionW * RegionH;

	// 通常の描画で、文字の画素の位置を調べる( Zバッファは使わない )
	SetupState();
	SetUseZBufferFlag(FALSE);
	ClearDrawScreen();
	c.Normal();
	std::vector<char> lit((size_t)total, 0);
	int litCount = 0;
	if (ReadAll(scr, px))
	{
		for (int i = 0; i < total; i++)
		{
			if (RgbAt(px, i) != 0) { lit[(size_t)i] = 1; litCount++; }
		}
	}
	std::snprintf(name, sizeof(name), "%s: normal draw has pixels", c.Name);
	CheckInt(name, litCount > 0 ? 1 : 0, 1);

	// MASK：色は変わらず、文字の位置の深度が 0.0 になる
	SetupState();
	ClearDrawScreen();
	const int ret = c.ToZBuffer(DX_ZWRITE_MASK);
	std::snprintf(name, sizeof(name), "%s( MASK ): return", c.Name);
	CheckInt(name, ret, 0);
	int colored = 0;
	if (ReadAll(scr, px))
	{
		for (int i = 0; i < total; i++) if (RgbAt(px, i) != 0) colored++;
	}
	std::snprintf(name, sizeof(name), "%s( MASK ): color kept( non black pixels )", c.Name);
	CheckInt(name, colored, 0);
	ZFill(0.5f, red);
	int bad = 0;
	if (ReadAll(scr, px))
	{
		for (int i = 0; i < total; i++)
		{
			const unsigned int expected = lit[(size_t)i] ? 0u : red;
			if (RgbAt(px, i) != expected) bad++;
		}
	}
	else bad = total;
	std::snprintf(name, sizeof(name), "%s( MASK ): mismatched pixels( text hidden, others pass )", c.Name);
	CheckInt(name, bad, 0);

	// CLEAR：z 0.5 で赤を敷いたあと、文字の位置の深度が 0.9 になる。z 0.7 の青が、文字の位置だけ通る
	SetupState();
	ClearDrawScreen();
	ZFill(0.5f, red);
	const int retClear = c.ToZBuffer(DX_ZWRITE_CLEAR);
	std::snprintf(name, sizeof(name), "%s( CLEAR ): return", c.Name);
	CheckInt(name, retClear, 0);
	ZFill(0.7f, blue);
	bad = 0;
	if (ReadAll(scr, px))
	{
		for (int i = 0; i < total; i++)
		{
			const unsigned int expected = lit[(size_t)i] ? blue : red;
			if (RgbAt(px, i) != expected) bad++;
		}
	}
	else bad = total;
	std::snprintf(name, sizeof(name), "%s( CLEAR ): mismatched pixels( text passes z 0.7 )", c.Name);
	CheckInt(name, bad, 0);
}

// 描く前に普段と違う設定にして、描いたあとで、すべて元に戻っているか( DrawStringToZBuffer と、フォントハンドル指定、書式指定で )
static void CheckState(const char* label, int which)
{
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(FALSE);
	SetZBufferCmpType(DX_CMP_GREATER);
	SetWriteZBuffer3D(TRUE);
	SetZBufferCmpType3D(DX_CMP_EQUAL);
	SetDrawZ(0.33f);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 77);
	SetDrawAlphaTest(DX_CMP_LESS, 50);

	int ret = -1;
	if (which == 0) ret = DrawStringToZBuffer(8, 8, "AB", DX_ZWRITE_MASK);
	else if (which == 1) ret = DrawFormatStringToHandleToZBuffer(8, 8, FontHandle, DX_ZWRITE_MASK, "%s", "AB");
	else ret = DrawRotaStringToHandleToZBuffer(40, 30, 1.0, 1.0, 8.0, 8.0, 0.3, FontHandle, DX_ZWRITE_MASK, FALSE, "AB");

	char name[160];
	std::snprintf(name, sizeof(name), "state %s: return", label);
	CheckInt(name, ret, 0);

	DrawSettingZBuffer z;
	DrawSetting_GetZBuffer(&z);
	std::snprintf(name, sizeof(name), "state %s: Enable2D / Enable3D kept", label);
	CheckInt(name, z.Enable2D * 10 + z.Enable3D, 11);
	std::snprintf(name, sizeof(name), "state %s: Write2D", label);
	CheckInt(name, z.Write2D, 0);
	std::snprintf(name, sizeof(name), "state %s: Write3D", label);
	CheckInt(name, z.Write3D, 1);
	std::snprintf(name, sizeof(name), "state %s: CmpType2D", label);
	CheckInt(name, z.CmpType2D, DX_CMP_GREATER);
	std::snprintf(name, sizeof(name), "state %s: CmpType3D", label);
	CheckInt(name, z.CmpType3D, DX_CMP_EQUAL);
	std::snprintf(name, sizeof(name), "state %s: DrawZ x1000", label);
	CheckInt(name, (int)(z.DrawZ * 1000.0f + 0.5f), 330);
	std::snprintf(name, sizeof(name), "state %s: BlendMode", label);
	CheckInt(name, DrawSetting_GetBlendMode(), DX_BLENDMODE_ALPHA);
	std::snprintf(name, sizeof(name), "state %s: BlendParam", label);
	CheckInt(name, DrawSetting_GetBlendParam(), 77);
	int testMode = 0, testParam = 0;
	GetDrawAlphaTest(&testMode, &testParam);
	std::snprintf(name, sizeof(name), "state %s: AlphaTestMode", label);
	CheckInt(name, testMode, DX_CMP_LESS);
	std::snprintf(name, sizeof(name), "state %s: AlphaTestParam", label);
	CheckInt(name, testParam, 50);
	SetupState();
}

static void CheckTextToZBuffer()
{
	SetFontCacheToTextureFlag(FALSE);
	FontHandle = CreateFontToHandle(nullptr, 16, 3, DX_FONTTYPE_NORMAL);
	SetFontCacheToTextureFlag(TRUE);
	CheckInt("setup: font created", FontHandle >= 0 ? 1 : 0, 1);

	// 描画先は、専用のZバッファを持つ画面( 描画先を切り替えたら、ClearDrawScreen で反映する )
	const int scr = MakeScreen(RegionW, RegionH, FALSE);
	SetDrawScreen(scr);
	ClearDrawScreen();

	for (const ZCase& c : g_Cases) CheckOne(scr, c);

	CheckState("DrawStringToZBuffer", 0);
	CheckState("DrawFormatStringToHandleToZBuffer", 1);
	CheckState("DrawRotaStringToHandleToZBuffer", 2);

	// 本家は、中の描画の結果にかかわらず、常に 0 を返す
	CheckInt("invalid font: return( always 0 )", DrawStringToHandleToZBuffer(8, 8, "AB", -1, DX_ZWRITE_MASK), 0);
	CheckInt("empty string: return( always 0 )", DrawStringToZBuffer(8, 8, "", DX_ZWRITE_MASK), 0);
	CheckInt("length 0: return( always 0 )", DrawNStringToZBuffer(8, 8, "AB", 0, DX_ZWRITE_MASK), 0);

	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetDrawZ(0.2f);
	SetDrawScreen(DX_SCREEN_BACK);
	ClearDrawScreen();
	DeleteGraph(scr);
	DeleteFontToHandle(FontHandle);
}

static void Check(const char* label, double got, bool ok, const char* expected)
{
	if (!ok) g_TimeNgCount++;
	printf("time: %-40s = %.2f (expected %s)%s\n", label, got, expected, ok ? "" : " <-- NG");
}

static void CheckWaitVSyncFlag()
{
	Check("GetWaitVSyncFlag: default", GetWaitVSyncFlag(), GetWaitVSyncFlag() == TRUE, "1");
	SetWaitVSyncFlag(FALSE);
	Check("GetWaitVSyncFlag: after FALSE", GetWaitVSyncFlag(), GetWaitVSyncFlag() == FALSE, "0");
	SetWaitVSyncFlag(TRUE);
	Check("GetWaitVSyncFlag: after TRUE", GetWaitVSyncFlag(), GetWaitVSyncFlag() == TRUE, "1");
}

static void CheckWaitVSync()
{
	Check("WaitVSync(0): return", WaitVSync(0), WaitVSync(0) == 0, "0");

	WaitVSync(1); // 垂直同期の直後に揃える
	const long long start = GetNowHiPerformanceCount();
	const int result = WaitVSync(6);
	const double ms = (GetNowHiPerformanceCount() - start) / 1000.0;
	Check("WaitVSync(6): return", result, result == 0, "0");
	Check("WaitVSync(6): time (ms)", ms, ms > 10.0, "> 10。60Hz なら約 100");
}

static void CheckFPS()
{
	for (int i = 0; i < 10; i++)
	{
		ClearDrawScreen();
		ScreenFlip();
	}
	const float fps = GetFPS();
	Check("GetFPS: vsync on", fps, fps > 0.0f, "> 0。60Hz なら約 60");

	// 間に 100 ミリ秒を挟むと、10 以下になる
	ScreenFlip();
	WaitTimer(100);
	ScreenFlip();
	const float slow = GetFPS();
	Check("GetFPS: 100ms interval", slow, slow > 0.0f && slow < 10.5f, "0 - 10.5");
}

static void CheckClientSize(const char* label, int width, int height)
{
	ProcessMessage();
	ClearDrawScreen();
	ScreenFlip();
	RECT rect = {};
	GetClientRect(g_MainWindowHandle, &rect);
	Check(label, rect.right, rect.right == width && rect.bottom == height, "window size");
	if (rect.right != width || rect.bottom != height) printf("time:   size %ld x %ld (expected %d x %d)\n", rect.right, rect.bottom, width, height);
}

static void CheckWindow()
{
	int w = 0, h = 0;
	GetDrawScreenSize(&w, &h);
	CheckClientSize("window: at init", w, h);
	SetWindowSizeExtendRate(0.5);
	CheckClientSize("window: SetWindowSizeExtendRate(0.5)", w / 2, h / 2);
	SetWindowSizeExtendRate(1.0);
	CheckClientSize("window: SetWindowSizeExtendRate(1.0)", w, h);

	SetChangeScreenModeGraphicsSystemResetFlag(FALSE);
	int screen = MakeScreen(16, 16, FALSE);
	ChangeWindowMode(FALSE);
	CheckClientSize("window: full screen", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
	int gw = 0, gh = 0;
	Check("window: handle kept (flag FALSE)", GetGraphSize(screen, &gw, &gh), GetGraphSize(screen, &gw, &gh) == 0, "0");
	SetChangeScreenModeGraphicsSystemResetFlag(TRUE);
	ChangeWindowMode(TRUE);
	CheckClientSize("window: back to window", w, h);
	Check("window: handle deleted (flag TRUE)", GetGraphSize(screen, &gw, &gh), GetGraphSize(screen, &gw, &gh) == -1, "-1");
}

// ================================================================================================
// 公開関数の確認( SetDrawCustomBlendMode、ScreenCopy、LoadPauseGraph )。行頭は「pub:」
// ================================================================================================
static int g_PubNgCount = 0;

static void PubInt(const char* label, int got, int expected)
{
	if (got != expected) g_PubNgCount++;
	printf("pub: %-52s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

static void PubPixel(const char* label, int x, int y, unsigned int expected)
{
	const unsigned int got = GetPixel(x, y) & 0xFFFFFF;
	if (got != expected) g_PubNgCount++;
	printf("pub: %-52s = %06X (expected %06X)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

// 1 つの確認に使う場所( 8x8 の箱。cell ごとに、重ならない位置 )
static void PubCell(int cell, int* x, int* y)
{
	*x = 8 + (cell % 12) * 24;
	*y = 8 + (cell / 12) * 24;
}

static void PubBegin()
{
	SetDrawArea(0, 0, 1280, 720);
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
}

// 24bit の BMP を書く( 4x2 の画素。px は RGBA の並び )
static bool WriteTestBmp(const char* path, int w, int h, const unsigned char* rgba)
{
	const int rowSize = (w * 3 + 3) & ~3;
	const int dataSize = rowSize * h;
	std::vector<unsigned char> f(54 + dataSize, 0);
	auto put32 = [&](int pos, unsigned int v) { for (int i = 0; i < 4; i++) f[pos + i] = (unsigned char)(v >> (8 * i)); };
	f[0] = 'B'; f[1] = 'M';
	put32(2, 54 + dataSize); put32(10, 54); put32(14, 40); put32(18, w); put32(22, h);
	f[26] = 1; f[28] = 24; put32(34, dataSize);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
		{
			const unsigned char* p = rgba + (y * w + x) * 4;
			unsigned char* q = &f[54 + (h - 1 - y) * rowSize + x * 3];
			q[0] = p[2]; q[1] = p[1]; q[2] = p[0];
		}
	FILE* fp = std::fopen(path, "wb");
	if (fp == nullptr) return false;
	std::fwrite(f.data(), 1, f.size(), fp);
	std::fclose(fp);
	return true;
}

// カスタムブレンド：描画先の色 dest を敷いてから、設定して、src の箱を描き、中央の画素を調べる
static void CustomTest(const char* label, int cell, unsigned int dest, int enable, int srcRGB, int destRGB, int opRGB, int srcA, int destA, int opA, int param, unsigned int src, unsigned int expected)
{
	int x = 0, y = 0;
	PubCell(cell, &x, &y);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(x, y, x + 8, y + 8, dest, TRUE);
	SetDrawCustomBlendMode(enable, srcRGB, destRGB, opRGB, srcA, destA, opA, param);
	DrawBox(x, y, x + 8, y + 8, src, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	PubPixel(label, x + 4, y + 4, expected);
}

// 公開関数：SetDrawCustomBlendMode、ScreenCopy、LoadPauseGraph
static void CheckPublic()
{
	PubBegin();
	const int A = DX_BLEND_SRC_ALPHA, IA = DX_BLEND_INV_SRC_ALPHA, ONE = DX_BLEND_ONE, ZERO = DX_BLEND_ZERO;
	int c = 0;

	// 設定と取得
	PubInt("custom: return", SetDrawCustomBlendMode(TRUE, A, IA, DX_BLENDOP_ADD, ONE, IA, DX_BLENDOP_ADD, 300), 0);
	int mode = -1, param = -1;
	GetDrawBlendMode(&mode, &param);
	PubInt("custom: mode", mode, DX_BLENDMODE_CUSTOM);
	PubInt("custom: param clamps at 255", param, 255);
	int e = -1, sr = -1, dr = -1, orgb = -1, sa = -1, da = -1, oa = -1, p = -1;
	PubInt("custom: get return", GetDrawCustomBlendMode(&e, &sr, &dr, &orgb, &sa, &da, &oa, &p), 0);
	PubInt("custom: get enable", e, TRUE);
	PubInt("custom: get SrcRGB", sr, A);
	PubInt("custom: get DestRGB", dr, IA);
	PubInt("custom: get OpRGB", orgb, DX_BLENDOP_ADD);
	PubInt("custom: get SrcA", sa, ONE);
	PubInt("custom: get DestA", da, IA);
	PubInt("custom: get OpA", oa, DX_BLENDOP_ADD);
	PubInt("custom: get param", p, 255);
	SetDrawCustomBlendMode(TRUE, A, IA, DX_BLENDOP_ADD, A, IA, DX_BLENDOP_ADD, -5);
	GetDrawBlendMode(&mode, &param);
	PubInt("custom: param clamps at 0", param, 0);
	PubInt("custom: get null", GetDrawCustomBlendMode(nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr), 0);

	// 描画：本家の表と同じ組み合わせは、同じ結果になる
	CustomTest("custom: ALPHA-like 128", c++, GetColor(0, 0, 0), TRUE, A, IA, DX_BLENDOP_ADD, A, IA, DX_BLENDOP_ADD, 128, GetColor(200, 200, 200), GetColor(100, 100, 100));
	CustomTest("custom: ADD-like 128", c++, GetColor(50, 60, 70), TRUE, A, ONE, DX_BLENDOP_ADD, A, ONE, DX_BLENDOP_ADD, 128, GetColor(100, 100, 100), GetColor(100, 110, 120));
	CustomTest("custom: SUB-like 255 (REV_SUBTRACT)", c++, GetColor(200, 200, 200), TRUE, A, ONE, DX_BLENDOP_REV_SUBTRACT, A, ONE, DX_BLENDOP_REV_SUBTRACT, 255, GetColor(100, 50, 0), GetColor(100, 150, 200));
	CustomTest("custom: MUL-like 255", c++, GetColor(255, 128, 0), TRUE, ZERO, DX_BLEND_SRC_COLOR, DX_BLENDOP_ADD, ZERO, A, DX_BLENDOP_ADD, 255, GetColor(128, 255, 255), GetColor(128, 128, 0));
	// ブレンドしない：描く色がそのまま入る( param は効かない )
	CustomTest("custom: disabled", c++, GetColor(9, 9, 9), FALSE, A, IA, DX_BLENDOP_ADD, A, IA, DX_BLENDOP_ADD, 128, GetColor(200, 100, 50), GetColor(200, 100, 50));
	// ONE と ONE の加算：α( param )は効かない
	CustomTest("custom: ONE + ONE, param 10", c++, GetColor(50, 60, 70), TRUE, ONE, ONE, DX_BLENDOP_ADD, ONE, ONE, DX_BLENDOP_ADD, 10, GetColor(100, 100, 100), GetColor(150, 160, 170));
	CustomTest("custom: SUBTRACT ( Src - Dest )", c++, GetColor(50, 60, 70), TRUE, ONE, ONE, DX_BLENDOP_SUBTRACT, ONE, ONE, DX_BLENDOP_SUBTRACT, 255, GetColor(100, 100, 100), GetColor(50, 40, 30));
	CustomTest("custom: MAX", c++, GetColor(50, 200, 70), TRUE, ONE, ONE, DX_BLENDOP_MAX, ONE, ONE, DX_BLENDOP_MAX, 255, GetColor(100, 100, 100), GetColor(100, 200, 100));
	CustomTest("custom: MIX ( min )", c++, GetColor(50, 200, 70), TRUE, ONE, ONE, DX_BLENDOP_MIX, ONE, ONE, DX_BLENDOP_MIX, 255, GetColor(100, 100, 100), GetColor(50, 100, 70));
	CustomTest("custom: DEST_COLOR x SRC_COLOR", c++, GetColor(100, 100, 100), TRUE, DX_BLEND_DEST_COLOR, ZERO, DX_BLENDOP_ADD, ONE, ZERO, DX_BLENDOP_ADD, 255, GetColor(128, 255, 0), GetColor(50, 100, 0));
	CustomTest("custom: INV_DEST_COLOR", c++, GetColor(100, 150, 200), TRUE, DX_BLEND_INV_DEST_COLOR, ZERO, DX_BLENDOP_ADD, ONE, ZERO, DX_BLENDOP_ADD, 255, GetColor(255, 255, 255), GetColor(155, 105, 55));

	// 画像の描画にも効く
	{
		int x = 0, y = 0;
		PubCell(c++, &x, &y);
		const int img = MakeScreen(8, 8, FALSE);
		SetDrawScreen(img);
		ClearDrawScreen();
		DrawBox(0, 0, 8, 8, GetColor(100, 150, 200), TRUE);
		SetDrawScreen(DX_SCREEN_BACK);
		SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
		DrawBox(x, y, x + 8, y + 8, GetColor(50, 60, 70), TRUE);
		SetDrawCustomBlendMode(TRUE, ONE, ONE, DX_BLENDOP_ADD, ONE, ONE, DX_BLENDOP_ADD, 255);
		DrawGraph(x, y, img, FALSE);
		SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
		PubPixel("custom: image ONE + ONE", x + 4, y + 4, GetColor(150, 210, 255));
		DeleteGraph(img);
	}

	// 別のモードに切り替えたら、そのモードで描く( 設定は残る )
	{
		int x = 0, y = 0;
		PubCell(c++, &x, &y);
		SetDrawCustomBlendMode(TRUE, ONE, ONE, DX_BLENDOP_ADD, ONE, ONE, DX_BLENDOP_ADD, 255);
		SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
		DrawBox(x, y, x + 8, y + 8, GetColor(9, 9, 9), TRUE);
		DrawBox(x, y, x + 8, y + 8, GetColor(200, 100, 50), TRUE);
		PubPixel("custom: back to NOBLEND", x + 4, y + 4, GetColor(200, 100, 50));
		GetDrawBlendMode(&mode, &param);
		PubInt("custom: mode after switching", mode, DX_BLENDMODE_NOBLEND);
		GetDrawCustomBlendMode(&e, &sr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
		PubInt("custom: kept setting after switching", sr, ONE);
	}

	// 同じ設定を繰り返し使う、違う設定に変える、を続けても描ける( PSO は設定ごとに作る )
	for (int i = 0; i < 4; i++)
	{
		char label[64];
		std::snprintf(label, sizeof(label), "custom: repeat %d", i);
		CustomTest(label, c++, GetColor(50, 60, 70), TRUE, A, ONE, DX_BLENDOP_ADD, A, ONE, DX_BLENDOP_ADD, 128 + (i & 1) * 127, GetColor(100, 100, 100),
			(i & 1) ? GetColor(150, 160, 170) : GetColor(100, 110, 120));
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

	// ScreenCopy：ScreenFlip と同じように、0 を返す
	PubInt("copy: ScreenCopy return", ScreenCopy(), 0);
	// 時間も同じ：垂直同期を待たない設定なら、続けて呼んでも速い
	SetWaitVSyncFlag(FALSE);
	std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 20; i++) ScreenCopy();
	const double msCopyOff = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	SetWaitVSyncFlag(TRUE);
	t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 20; i++) ScreenCopy();
	const double msCopyOn = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	printf("blend: copy: 20 copies: off = %.1f ms, on = %.1f ms\n", msCopyOff, msCopyOn);
	PubInt("copy: vsync off is faster than on", msCopyOff < msCopyOn ? 1 : 0, 1);

	// LoadPauseGraph
	PubInt("pause: NULL", LoadPauseGraph(nullptr), 0);
	PubInt("pause: missing file", LoadPauseGraph("main101_no_such_file.bmp"), -1);
	const unsigned int col[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00 };
	unsigned char px[4 * 2 * 4];
	for (int y = 0; y < 2; y++)
	{
		for (int x = 0; x < 4; x++)
		{
			unsigned char* q = px + (y * 4 + x) * 4;
			q[0] = (col[x] >> 16) & 0xff; q[1] = (col[x] >> 8) & 0xff; q[2] = col[x] & 0xff; q[3] = 255;
		}
	}
	const char* path = "main101_tmp_pause.bmp";
	if (!WriteTestBmp(path, 4, 2, px)) { PubInt("pause: write bmp", 0, 1); return; }
	PubBegin();
	DrawBox(0, 0, 40, 40, GetColor(10, 20, 30), TRUE);
	PubInt("pause: load", LoadPauseGraph(path), 0);
	const int graphNum = GetGraphNum();
	PubInt("pause: load again", LoadPauseGraph(path), 0);
	PubInt("pause: graph count does not grow", GetGraphNum(), graphNum);
	// 画像を出す( 非アクティブのときに ScreenFlip の代わりに出る )。出したあとも、裏画面は元のまま
	PubInt("pause: draw", GraphicImage_DrawPauseGraph(), 0);
	PubPixel("pause: back screen is kept", 20, 20, GetColor(10, 20, 30));
	PubInt("pause: flip is not cancelled while active", GraphicImage_PauseGraphFlipCancel(), FALSE);
	std::remove(path);
}

// ================================================================================================
// 非公開_2( 画面の保存、マスク、MP3 タグ、タッチの履歴 )。行頭は「add:」
// ================================================================================================
static int g_AddNgCount = 0;

static void AddInt(const char* label, int got, int expected)
{
	if (got != expected) g_AddNgCount++;
	printf("add: %-60s = %d (expected %d)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

// ---- テスト用の最小の PNG を書き出す( main.cpp の WriteTestPng と同じ。無圧縮。透明な画素を持つ画像を作るために使う ) ----
static unsigned int TestPngCrc32(const unsigned char* data, size_t len)
{
	unsigned int crc = 0xffffffffu;
	for (size_t i = 0; i < len; i++)
	{
		crc ^= data[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc ^ 0xffffffffu;
}

static void TestPngPutU32(std::vector<unsigned char>& v, unsigned int x)
{
	v.push_back((unsigned char)(x >> 24)); v.push_back((unsigned char)(x >> 16));
	v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x);
}

static void TestPngPutChunk(std::vector<unsigned char>& out, const char type[4], const std::vector<unsigned char>& data)
{
	TestPngPutU32(out, (unsigned int)data.size());
	const size_t start = out.size();
	out.insert(out.end(), type, type + 4);
	out.insert(out.end(), data.begin(), data.end());
	const unsigned int crc = TestPngCrc32(&out[start], 4 + data.size());
	TestPngPutU32(out, crc);
}

// channels は 3( RGB )か 4( RGBA )。画像全体のサイズは 65535 バイト以下であること
static bool WriteTestPng(const char* path, int w, int h, int channels, const unsigned char* pixels)
{
	std::vector<unsigned char> raw;
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0); // フィルタなし
		raw.insert(raw.end(), pixels + y * w * channels, pixels + (y + 1) * w * channels);
	}
	if (raw.size() > 65535) return false;

	// zlib( 無圧縮ブロック1つ )
	std::vector<unsigned char> z;
	z.push_back(0x78); z.push_back(0x01);
	const unsigned int len = (unsigned int)raw.size();
	z.push_back(1);
	z.push_back((unsigned char)(len & 0xff)); z.push_back((unsigned char)(len >> 8));
	z.push_back((unsigned char)(~len & 0xff)); z.push_back((unsigned char)((~len >> 8) & 0xff));
	z.insert(z.end(), raw.begin(), raw.end());
	unsigned int a = 1, b = 0;
	for (size_t i = 0; i < raw.size(); i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
	TestPngPutU32(z, (b << 16) | a);

	std::vector<unsigned char> ihdr;
	TestPngPutU32(ihdr, (unsigned int)w); TestPngPutU32(ihdr, (unsigned int)h);
	ihdr.push_back(8); ihdr.push_back(channels == 4 ? 6 : 2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);

	std::vector<unsigned char> file = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
	TestPngPutChunk(file, "IHDR", ihdr);
	TestPngPutChunk(file, "IDAT", z);
	TestPngPutChunk(file, "IEND", std::vector<unsigned char>());

	std::ofstream ofs(path, std::ios::binary);
	if (!ofs) return false;
	ofs.write((const char*)file.data(), (std::streamsize)file.size());
	return (bool)ofs;
}

static int MaskAt(int x, int y)
{
	int pitch = 0, sx = 0, sy = 0;
	const unsigned char* buf = GraphicMask_GetBuffer(&pitch, &sx, &sy);
	if (buf == nullptr || x < 0 || y < 0 || x >= sx || y >= sy) return -1;
	return buf[y * pitch + x];
}

// マスク画面の ( x, y ) の w x h( 8x8 まで )を、v で埋める( メモリ版で書く )
static void MaskPutRect(int x, int y, int w, int h, unsigned char v)
{
	unsigned char data[64];
	std::memset(data, v, sizeof(data));
	DrawMaskToDirectData(x, y, w, h, data, DX_MASKTRANS_NONE);
}

// 8x8 の PNG( 画素 ( x, y ) の青が x + y * 8 + 1、赤 200、緑 100 )を書く
static bool WriteMaskTestPng(const char* path)
{
	unsigned char px[8 * 8 * 3];
	for (int y = 0; y < 8; y++)
	{
		for (int x = 0; x < 8; x++)
		{
			unsigned char* p = px + (y * 8 + x) * 3;
			p[0] = 200; p[1] = 100; p[2] = (unsigned char)(x + y * 8 + 1);
		}
	}
	return WriteTestPng(path, 8, 8, 3, px);
}

// 画面の保存の WithStrLen 版( 長さより後ろの "###" は、ファイル名に含めない )
static void CheckSavedFile(const char* label, int result, const char* path)
{
	AddInt(label, result, 0);
	const int g = LoadGraph(path);
	int w = 0, h = 0;
	GetGraphSize(g, &w, &h);
	AddInt(label, w, 8);
	DeleteGraph(g);
	std::remove(path);
}

static void CheckSaveStrLen()
{
	const char* names[4] = { "main101_tmp_save.bmp", "main101_tmp_save2.bmp", "main101_tmp_save.jpg", "main101_tmp_save.dds" };
	std::string padded[4];
	for (int i = 0; i < 4; i++) padded[i] = std::string(names[i]) + "###";

	DrawBox(10, 10, 18, 18, GetColor(255, 0, 0), TRUE);
	CheckSavedFile("save BMPWithStrLen", SaveDrawScreenToBMPWithStrLen(10, 10, 18, 18, padded[0].c_str(), std::strlen(names[0])), names[0]);
	CheckSavedFile("save SaveDrawScreenWithStrLen", SaveDrawScreenWithStrLen(10, 10, 18, 18, padded[1].c_str(), std::strlen(names[1])), names[1]);
	CheckSavedFile("save JPEGWithStrLen", SaveDrawScreenToJPEGWithStrLen(10, 10, 18, 18, padded[2].c_str(), std::strlen(names[2])), names[2]);
	AddInt("save BMP( no strlen )", SaveDrawScreenToBMP(10, 10, 18, 18, names[0]), 0);
	std::remove(names[0]);
	AddInt("save DDSWithStrLen", SaveDrawScreenToDDSWithStrLen(10, 10, 18, 18, padded[3].c_str(), std::strlen(names[3])), 0);
	AddInt("save DDSWithStrLen: file exists", std::remove(names[3]), 0);
}

// WithStrLen、メモリからの作成、マスク画面からの取り出し( path は WriteMaskTestPng の画像 )
static void CheckMaskMemory(const char* path)
{
	const std::string padded = std::string(path) + "###";
	const size_t length = std::strlen(path);
	std::ifstream file(path, std::ios::binary);
	const std::vector<char> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	const int size = (int)image.size();
	int w = 0, h = 0;

	FillMaskScreen(FALSE);
	const int lw = LoadMaskWithStrLen(padded.c_str(), length);
	AddInt("mask LoadMaskWithStrLen: valid", lw != -1 ? 1 : 0, 1);
	DrawMask(30, 60, lw, DX_MASKTRANS_NONE);
	AddInt("mask LoadMaskWithStrLen: pixel( 7, 7 )", MaskAt(37, 67), 64);
	int dv[4] = { -1, -1, -1, -1 };
	AddInt("mask LoadDivMaskWithStrLen: return", LoadDivMaskWithStrLen(padded.c_str(), length, 4, 2, 2, 4, 4, dv), 0);
	DrawMask(40, 60, dv[1], DX_MASKTRANS_NONE);
	AddInt("mask LoadDivMaskWithStrLen: 2nd block pixel( 0, 0 )", MaskAt(40, 60), 5);

	const int cm = CreateMaskFromMem(image.data(), size);
	AddInt("mask CreateMaskFromMem: valid", cm != -1 ? 1 : 0, 1);
	AddInt("mask CreateMaskFromMem: GetMaskSize return", GetMaskSize(&w, &h, cm), 0);
	AddInt("mask CreateMaskFromMem: width", w, 8);
	DrawMask(50, 60, cm, DX_MASKTRANS_NONE);
	AddInt("mask CreateMaskFromMem: pixel( 7, 7 )", MaskAt(57, 67), 64);
	AddInt("mask CreateMaskFromMem( bad data ): return", CreateMaskFromMem("abcd", 4), -1);
	int cd[4] = { -1, -1, -1, -1 };
	AddInt("mask CreateDivMaskFromMem: return", CreateDivMaskFromMem(image.data(), size, 4, 2, 2, 4, 4, cd), 0);
	DrawMask(60, 60, cd[3], DX_MASKTRANS_NONE);
	AddInt("mask CreateDivMaskFromMem: 4th block pixel( 0, 0 )", MaskAt(60, 60), 37);

	MaskPutRect(70, 60, 4, 4, 0x55);
	const int get = MakeMask(4, 4);
	AddInt("mask GetMaskScreenData: return", GetMaskScreenData(70, 60, 74, 64, get), 0);
	DrawMask(80, 60, get, DX_MASKTRANS_NONE);
	AddInt("mask GetMaskScreenData: pixel( 0, 0 )", MaskAt(80, 60), 0x55);
	AddInt("mask GetMaskScreenData: 2nd row is not written( same as DxLib )", MaskAt(80, 61), 0);
	AddInt("mask GetMaskScreenData( size differs ): return", GetMaskScreenData(70, 60, 75, 64, get), -1);
	AddInt("mask GetMaskScreenData( invalid ): return", GetMaskScreenData(70, 60, 74, 64, -1), -1);

	SetUseMaskScreenFlag(FALSE);
	AddInt("mask GetMaskUseFlag( FALSE )", GetMaskUseFlag(), FALSE);
	SetUseMaskScreenFlag(TRUE);
	AddInt("mask GetMaskUseFlag( TRUE )", GetMaskUseFlag(), TRUE);
}

// MP3 のタグ( ID3v2.3 のタイトル、アーティスト、コメント、画像 と、ID3v1 のアルバム )
static void PutId3Frame(std::string* tag, const char* id, const std::string& body)
{
	const unsigned int n = (unsigned int)body.size();
	const char size[4] = { (char)(n >> 24), (char)(n >> 16), (char)(n >> 8), (char)n };
	tag->append(id, 4);
	tag->append(size, 4);
	tag->append(2, '\0');
	*tag += body;
}

static void CheckMp3TagApi()
{
	const char* path = "main4_test_tag.mp3";

	// 2x2 の 24 ビット BMP
	unsigned char bmp[70] = { 'B', 'M', 70, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 1, 0, 24, 0 };

	std::string frames;
	PutId3Frame(&frames, "TIT2", std::string("\x03Title2", 7));
	PutId3Frame(&frames, "TPE1", std::string("\x01\xff\xfe" "A\0r\0\0\0", 9));
	// 本家は、コメントの「短い説明」の欄を返す( 本文ではない )
	PutId3Frame(&frames, "COMM", std::string("\x00jpnMemo\0Text", 13));
	PutId3Frame(&frames, "APIC", std::string("\x00image/bmp\0\x03\0", 13) + std::string((const char*)bmp, sizeof(bmp)));
	const unsigned int n = (unsigned int)frames.size();
	std::string data("ID3\x03\x00\x00", 6);
	data += (char)((n >> 21) & 0x7f);
	data += (char)((n >> 14) & 0x7f);
	data += (char)((n >> 7) & 0x7f);
	data += (char)(n & 0x7f);
	data += frames;
	std::string v1(128, '\0');
	v1.replace(0, 3, "TAG");
	v1.replace(3, 6, "Title1");
	v1.replace(63, 6, "Album1");
	v1.replace(93, 4, "2024");
	data += v1;

	FILE* fp = fopen(path, "wb");
	if (fp == nullptr) { AddInt("mp3 write test file", 0, 1); return; }
	fwrite(data.data(), 1, data.size(), fp);
	fclose(fp);

	char title[64] = {}, artist[64] = {}, album[64] = {}, year[64] = {}, comment[64] = {};
	int picture = -1;
	AddInt("mp3 GetMP3TagInfo return", GetMP3TagInfo(path, title, sizeof(title), artist, sizeof(artist),
		album, sizeof(album), year, sizeof(year), comment, sizeof(comment), nullptr, 0, nullptr, 0, &picture), 0);
	AddInt("mp3 title( v2 wins )", std::strcmp(title, "Title2") == 0, 1);
	AddInt("mp3 artist( UTF-16 )", std::strcmp(artist, "Ar") == 0, 1);
	AddInt("mp3 album( v1 )", std::strcmp(album, "Album1") == 0, 1);
	AddInt("mp3 year( v1 )", std::strcmp(year, "2024") == 0, 1);
	AddInt("mp3 comment", std::strcmp(comment, "Memo") == 0, 1);
	int w = 0, h = 0;
	AddInt("mp3 picture: GetGraphSize return", GetGraphSize(picture, &w, &h), 0);
	AddInt("mp3 picture: width", w, 2);
	DeleteGraph(picture);

	char shortTitle[64] = {};
	const std::string padded = std::string(path) + "###";
	AddInt("mp3 WithStrLen return", GetMP3TagInfoWithStrLen(padded.c_str(), std::strlen(path), shortTitle, sizeof(shortTitle),
		nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr), 0);
	AddInt("mp3 WithStrLen title", std::strcmp(shortTitle, "Title2") == 0, 1);
	AddInt("mp3 no file", GetMP3TagInfo("main4_no_such.mp3", nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0,
		nullptr, 0, nullptr, 0, nullptr, 0, nullptr), -1);
	std::remove(path);
}

// タッチの履歴( 本家の AddTouchInputData の決まり )
static TOUCHINPUTDATA MakeTouch(int num, unsigned long id0, unsigned long id1)
{
    TOUCHINPUTDATA data = {};
    data.PointNum = num;
    data.Point[0].ID = id0;
    data.Point[1].ID = id1;
    data.Point[0].PositionX = (int)id0 * 10;
    data.Point[1].PositionX = (int)id1 * 10;
    return data;
}

static void CheckTouchLog()
{
    ClearTouchInputLog();
    ClearTouchInputDownLog();
    ClearTouchInputUpLog();
    Input_AddTouchData(MakeTouch(1, 1, 0));
    Input_AddTouchData(MakeTouch(2, 1, 2));
    Input_AddTouchData(MakeTouch(1, 2, 0));
    Input_AddTouchData(MakeTouch(0, 0, 0));
    AddInt("touch GetTouchInputLogNum", GetTouchInputLogNum(), 4);
    AddInt("touch GetTouchInputDownLogNum", GetTouchInputDownLogNum(), 2);
    AddInt("touch GetTouchInputUpLogNum", GetTouchInputUpLogNum(), 2);
    AddInt("touch LogOne( peek ) PointNum", GetTouchInputLogOne(TRUE).PointNum, 1);
    AddInt("touch LogNum after peek", GetTouchInputLogNum(), 4);
    TOUCHINPUTDATA log[8];
    AddInt("touch GetTouchInputLog( 8 )", GetTouchInputLog(log, 8), 4);
    AddInt("touch 2nd PointNum", log[1].PointNum, 2);
    AddInt("touch LogNum after get", GetTouchInputLogNum(), 0);
    AddInt("touch LogOne( empty ) PointNum", GetTouchInputLogOne().PointNum, 0);
    AddInt("touch DownLogOne ID", (int)GetTouchInputDownLogOne().ID, 1);
    TOUCHINPUTPOINT points[8];
    AddInt("touch GetTouchInputDownLog", GetTouchInputDownLog(points, 8), 1);
    AddInt("touch Down PositionX", points[0].PositionX, 20);
    AddInt("touch UpLogOne ID", (int)GetTouchInputUpLogOne().ID, 1);
    AddInt("touch GetTouchInputUpLog", GetTouchInputUpLog(points, 8), 1);
    AddInt("touch Up ID", (int)points[0].ID, 2);

    // 満杯( 120 件 )なら、古いものから捨てる
    for (int i = 0; i < 130; i++) Input_AddTouchData(MakeTouch(1, (unsigned long)i, 0));
    AddInt("touch LogNum is capped", GetTouchInputLogNum(), 120);
    AddInt("touch oldest after overflow", (int)GetTouchInputLogOne().Point[0].ID, 10);
    ClearTouchInputLog();
    AddInt("touch ClearTouchInputLog", GetTouchInputLogNum(), 0);
    ClearTouchInputDownLog();
    AddInt("touch ClearTouchInputDownLog", GetTouchInputDownLogNum(), 0);
    ClearTouchInputUpLog();
    AddInt("touch ClearTouchInputUpLog", GetTouchInputUpLogNum(), 0);
    Input_AddTouchData(MakeTouch(0, 0, 0));
    ClearTouchInputLog();
    ClearTouchInputUpLog();
}

// 振動は、偽のパッドに送られた値で調べる
static unsigned int g_VibTime = 0;
static int g_VibActive = 1;
static int g_VibLeft = -1;
static int g_VibRight = -1;
static int g_VibXInput = 1;

static int VibIsPresent(int Id) { return Id == 0 ? 1 : 0; }
static const char* VibGetGUID(int) { return g_VibXInput ? "78696e70757401000000000000000000" : "030000004c050000c405000000000000"; }
static const float* VibGetAxes(int, int* Count) { *Count = 0; return nullptr; }
static const unsigned char* VibGetButtons(int, int* Count) { *Count = 0; return nullptr; }
static const unsigned char* VibGetHats(int, int* Count) { *Count = 0; return nullptr; }
static unsigned int VibGetTimeMs(void) { return g_VibTime; }
static void VibSet(int, unsigned short Left, unsigned short Right) { g_VibLeft = Left; g_VibRight = Right; }
static int VibIsActive(void) { return g_VibActive; }

static void CheckVibration()
{
	InputJoypadBackend saved;
	const int hasSaved = Input_GetJoypadBackend(&saved);
	const InputJoypadBackend fake = { VibIsPresent, VibGetGUID, VibGetAxes, VibGetButtons, VibGetHats, VibGetTimeMs,
		nullptr, VibSet, VibIsActive, nullptr };
	g_VibTime = 10000;
	g_VibActive = 1;
	g_VibXInput = 1;
	Input_SetJoypadBackend(&fake);

	AddInt("vib start 300", StartJoypadVibration(DX_INPUT_PAD1, 300, -1), 0);
	AddInt("vib 300 left", g_VibLeft, 39321);
	AddInt("vib 300 right", g_VibRight, 0);
	StartJoypadVibration(DX_INPUT_PAD1, 1000, -1);
	AddInt("vib 1000 left", g_VibLeft, 65535);
	AddInt("vib 1000 right", g_VibRight, 65535);
	AddInt("vib stop", StopJoypadVibration(DX_INPUT_PAD1), 0);
	AddInt("vib stop left", g_VibLeft, 0);
	AddInt("vib stop right", g_VibRight, 0);

	StartJoypadVibration(DX_INPUT_PAD1, 500, 100, 0);
	g_VibTime += 50;
	Input_ProcessJoypadVibration();
	AddInt("vib time 50ms", g_VibLeft, 32767);
	g_VibTime += 60;
	Input_ProcessJoypadVibration();
	AddInt("vib time 110ms", g_VibLeft, 0);

	StartJoypadVibration(DX_INPUT_PAD1, 500, -1, 1);
	SetUseJoypadVibrationFlag(FALSE);
	AddInt("vib flag FALSE", g_VibRight, 0);
	SetUseJoypadVibrationFlag(TRUE);
	AddInt("vib flag TRUE", g_VibRight, 32767);
	g_VibActive = 0;
	Input_ProcessJoypadVibration();
	AddInt("vib inactive", g_VibRight, 0);
	g_VibActive = 1;
	Input_ProcessJoypadVibration();
	AddInt("vib active again", g_VibRight, 32767);
	StopJoypadVibration(DX_INPUT_PAD1);

	AddInt("vib start no pad", StartJoypadVibration(DX_INPUT_PAD2, 500, -1), -1);
	AddInt("vib stop no pad", StopJoypadVibration(DX_INPUT_PAD2), 0);
	g_VibXInput = 0;
	Input_SetJoypadBackend(&fake);
	AddInt("vib start not XInput", StartJoypadVibration(DX_INPUT_PAD1, 500, -1), -1);

	Input_SetJoypadBackend(hasSaved ? &saved : nullptr);
}

static void CheckPrivate2()
{
	g_AddNgCount = 0;
	const char* path = "main101_tmp_mask.png";
	const int scr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(scr);
	ClearDrawScreen();

	CheckSaveStrLen();

	DeleteMaskScreen();
	CreateMaskScreen();
	AddInt("mask setup: PNG written", WriteMaskTestPng(path) ? 1 : 0, 1);
	CheckMaskMemory(path);
	std::remove(path);
	InitMask();
	DeleteMaskScreen();

	CheckMp3TagApi();
	CheckTouchLog();
	CheckVibration();

	SetDrawScreen(DX_SCREEN_BACK);
	DeleteGraph(scr);
	printf("add: NG count = %d (expected 0)\n", g_AddNgCount);
}

int main()
{
	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	SetGraphMode(1280, 720, 32);
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	// 垂直同期、FPS、ウインドウの確認( 起動直後に実行する )
	const float first = GetFPS();
	Check("GetFPS: just after init", first, first > 0.0f, "> 0");
	CheckWaitVSyncFlag();
	CheckWaitVSync();
	CheckFPS();
	CheckWindow();
	printf("time: NG = %d\n", g_TimeNgCount);

	// 文字列の ToZBuffer 系の確認( 3 フレーム目と、W キー )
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
			g_NgCount = 0;
			CheckTextToZBuffer();
			printf("ztext: NG count = %d (expected 0)\n", g_NgCount);
			g_PubNgCount = 0;
			SetDrawScreen(DX_SCREEN_BACK);
			CheckPublic();
			printf("pub: NG count = %d (expected 0)\n", g_PubNgCount);
			CheckPrivate2();
			printf("===== COMPLETE (main101) =====\n");
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}

