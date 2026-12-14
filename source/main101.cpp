// ================================================================================================
// DX12Lib の確認用プログラム( 垂直同期・FPS・ウインドウ、文字列の ToZBuffer 系 36 個 )
// 起動すると、垂直同期・FPS・ウインドウの確認を実行して、結果をコンソールに出す( 行頭は「time:」)。
// 続けて、3 フレーム目に文字列の ToZBuffer 系の確認を実行する( 行頭は「ztext:」)。W キーで、この確認だけをもう一度実行する。ESC で終了。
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
#include "system/system_internal.h"
#include <cstdio>
#include <cstring>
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
			printf("===== COMPLETE (main101) =====\n");
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}
