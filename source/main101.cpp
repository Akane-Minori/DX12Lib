// ================================================================================================
// DX12Lib の確認用プログラム( 垂直同期・FPS・ウインドウ、文字列の ToZBuffer 系 36 個、公開関数 )
// 起動すると、垂直同期・FPS・ウインドウの確認を実行して、結果をコンソールに出す( 行頭は「time:」)。
// 続けて、3 フレーム目に文字列の ToZBuffer 系の確認を実行する( 行頭は「ztext:」)。W キーで、この確認だけをもう一度実行する。ESC で終了。
// ztext の確認のあとに、公開関数( SetDrawCustomBlendMode、ScreenCopy、LoadPauseGraph )の確認を実行する( 行頭は「pub:」)。
// ztext の確認のあとに、非公開_2 の確認を実行する( 行頭は「add:」。W キーでも一緒に実行する )。
// 「add:」には、Load 系の WithStrLen 版と LoadBmpToGraph、SaveDrawValidGraph 系、docs に無い関数( リソースからの読み込み、GetMainWindowHandle、SetNotWinFlag )の確認も含む。
// 「add:」には、文字列の引数の既定の文字コード、ウインドウモードでのニアレスト拡縮( SetFullScreenScalingMode )、Ogg Vorbis の読み込みと再生の確認も含む。
// 「add:」には、GetWindowPosition、SetScreenFlipTargetWindow( 枠なしの小さなウインドウを作って、写った色を画面から読む )、SetIgnoreDrawGraphColor / GetIgnoreDrawGraphColor の確認も含む。
// 以下は、文字列の ToZBuffer 系の説明。
// 期待値は、本家の DrawZBuffer_Pre / Post から出した：描く間は DrawZ が MASK で 0.0、CLEAR で 0.9、ブレンドは DESTCOLOR( 色は変わらない )、
//   アルファテストは GREATER 0、Z書き込み ON、比較 ALWAYS。文字は白で描く。描いたあとは設定が戻る。戻り値は常に 0。
// 確かめ方：同じ引数の通常の文字描画( 白、縁なし )で、文字の画素の位置を調べる。その位置が、ToZBuffer の MASK で深度 0.0( 後から描く z 0.5 の赤が隠れる )、
//   CLEAR で深度 0.9( z 0.5 の赤の上に、z 0.7 の青が通る )になっていて、文字の外は変わらない( MASK：赤、CLEAR：赤のまま )こと。
// 行頭は「ztext:」。行末の「(expected ...)」と合わない行には「<-- NG」が付く。
// ================================================================================================
#include "DxLib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include "graphic/screen/screen_internal.h"
#include "graphic/mask/mask_internal.h"
#include "window/input/input_internal.h"
#include "system/system_internal.h"
#include "graphic/image/image_internal.h"
#include <chrono>
#include <cmath>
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
	// 本家と同じく、DPI が 96 以外なら、初期の大きさに DPI の比率が掛かる( 150% なら 1.5 倍 )
	const double dpiRate = 1.0 * GetDpiForSystem() / 96;
	CheckClientSize("window: at init", (int)(w * dpiRate), (int)(h * dpiRate));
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

	// SetGraphMode：初期化のあとで大きさを変えると、ウインドウも裏画面も、その大きさになる( 本家と同じ )
	int keep = MakeScreen(16, 16, FALSE);
	SetGraphMode(w + 160, h + 120, 32);
	CheckClientSize("window: SetGraphMode bigger", w + 160, h + 120);
	int nw = 0, nh = 0;
	GetDrawScreenSize(&nw, &nh);
	Check("window: SetGraphMode bigger, draw size", nw, nw == w + 160 && nh == h + 120, "w + 160");
	// 新しい裏画面の、一番右下まで描ける
	ClearDrawScreen();
	DrawBox(0, 0, nw, nh, GetColor(255, 0, 0), TRUE);
	const unsigned int lastPixel = GetPixel(nw - 1, nh - 1) & 0xFFFFFF;
	Check("window: SetGraphMode bigger, last pixel", lastPixel, lastPixel == 0xFF0000, "16711680");
	Check("window: SetGraphMode handle deleted (flag TRUE)", GetGraphSize(keep, &gw, &gh), GetGraphSize(keep, &gw, &gh) == -1, "-1");

	SetGraphMode(w, h, 32);
	CheckClientSize("window: SetGraphMode back", w, h);
	GetDrawScreenSize(&nw, &nh);
	Check("window: SetGraphMode back, draw size", nw, nw == w && nh == h, "w");

	// フラグが FALSE なら、ハンドルは残る
	SetChangeScreenModeGraphicsSystemResetFlag(FALSE);
	keep = MakeScreen(16, 16, FALSE);
	SetGraphMode(w / 2, h / 2, 32);
	CheckClientSize("window: SetGraphMode smaller", w / 2, h / 2);
	Check("window: SetGraphMode handle kept (flag FALSE)", GetGraphSize(keep, &gw, &gh), GetGraphSize(keep, &gw, &gh) == 0, "0");
	SetChangeScreenModeGraphicsSystemResetFlag(TRUE);
	SetGraphMode(w, h, 32);
	CheckClientSize("window: SetGraphMode restored", w, h);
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

// ---- 非公開_1：Load 系の WithStrLen 版、LoadBmpToGraph、SaveDrawValidGraph 系 ----
static void AddPixel(const char* label, int x, int y, unsigned int expected)
{
	const unsigned int got = GetPixel(x, y) & 0xFFFFFF;
	if (got != expected) g_AddNgCount++;
	printf("add: %-60s = %06X (expected %06X)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

// 4x2 の画像( 左から赤、緑、青、黄。2 行とも同じ )を読んで、描いた画素を調べる( 描画先は scr )
static void CheckLoadStrLen()
{
	const unsigned int col[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00 };
	unsigned char px[4 * 2 * 3];
	for (int y = 0; y < 2; y++)
	{
		for (int x = 0; x < 4; x++)
		{
			unsigned char* p = px + (y * 4 + x) * 3;
			p[0] = (col[x] >> 16) & 0xff; p[1] = (col[x] >> 8) & 0xff; p[2] = col[x] & 0xff;
		}
	}
	const char* path = "main101_tmp_load.png";
	AddInt("load: write png", WriteTestPng(path, 4, 2, 3, px) ? 1 : 0, 1);
	const std::string padded = std::string(path) + "###";  // 長さより後ろの「###」は、ファイル名に含めない
	const size_t len = std::strlen(path);

	// 1 枚の読み込み
	const int bmp = LoadBmpToGraph(path, TRUE, FALSE);
	const int bmpRev = LoadBmpToGraph(path, TRUE, TRUE);
	const int rev = LoadReverseGraphWithStrLen(padded.c_str(), len);
	DrawGraph(10, 10, bmp, FALSE);
	DrawGraph(20, 10, bmpRev, FALSE);
	DrawGraph(30, 10, rev, FALSE);
	AddPixel("LoadBmpToGraph( reverse FALSE ) x0 = A", 10, 10, col[0]);
	AddPixel("LoadBmpToGraph( reverse FALSE ) x3 = D", 13, 11, col[3]);
	AddPixel("LoadBmpToGraph( reverse TRUE ) x0 = D", 20, 10, col[3]);
	AddPixel("LoadBmpToGraph( reverse TRUE ) x3 = A", 23, 11, col[0]);
	AddPixel("LoadReverseGraphWithStrLen x0 = D", 30, 10, col[3]);
	AddPixel("LoadReverseGraphWithStrLen x3 = A", 33, 11, col[0]);
	AddInt("LoadReverseGraphWithStrLen( null )", LoadReverseGraphWithStrLen(nullptr, 0), -1);
	AddInt("LoadBmpToGraph( no file )", LoadBmpToGraph("main101_no_such_file.png", TRUE, FALSE), -1);

	// 分割して読み込む( 2 x 1 に分けて、1 つが 2x2 )
	int div[2] = { -1, -1 };
	int divRev[2] = { -1, -1 };
	int divBmp[2] = { -1, -1 };
	int divBmpRev[2] = { -1, -1 };
	AddInt("LoadDivGraphWithStrLen", LoadDivGraphWithStrLen(padded.c_str(), len, 2, 2, 1, 2, 2, div), 0);
	AddInt("LoadReverseDivGraphWithStrLen", LoadReverseDivGraphWithStrLen(padded.c_str(), len, 2, 2, 1, 2, 2, divRev), 0);
	AddInt("LoadDivBmpToGraphWithStrLen( reverse FALSE )", LoadDivBmpToGraphWithStrLen(padded.c_str(), len, 2, 2, 1, 2, 2, divBmp, TRUE, FALSE), 0);
	AddInt("LoadDivBmpToGraphWithStrLen( reverse TRUE )", LoadDivBmpToGraphWithStrLen(padded.c_str(), len, 2, 2, 1, 2, 2, divBmpRev, TRUE, TRUE), 0);
	DrawGraph(40, 10, div[0], FALSE);
	DrawGraph(50, 10, div[1], FALSE);
	DrawGraph(60, 10, divRev[0], FALSE);
	DrawGraph(70, 10, divRev[1], FALSE);
	DrawGraph(80, 10, divBmp[0], FALSE);
	DrawGraph(90, 10, divBmp[1], FALSE);
	DrawGraph(100, 10, divBmpRev[0], FALSE);
	DrawGraph(110, 10, divBmpRev[1], FALSE);
	AddPixel("LoadDivGraphWithStrLen [0] x0 = A", 40, 10, col[0]);
	AddPixel("LoadDivGraphWithStrLen [0] x1 = B", 41, 10, col[1]);
	AddPixel("LoadDivGraphWithStrLen [1] x0 = C", 50, 10, col[2]);
	AddPixel("LoadDivGraphWithStrLen [1] x1 = D", 51, 10, col[3]);
	AddPixel("LoadReverseDivGraphWithStrLen [0] x0 = B", 60, 10, col[1]);
	AddPixel("LoadReverseDivGraphWithStrLen [0] x1 = A", 61, 10, col[0]);
	AddPixel("LoadReverseDivGraphWithStrLen [1] x0 = D", 70, 10, col[3]);
	AddPixel("LoadReverseDivGraphWithStrLen [1] x1 = C", 71, 10, col[2]);
	AddPixel("LoadDivBmpToGraphWithStrLen( FALSE ) [0] x0 = A", 80, 10, col[0]);
	AddPixel("LoadDivBmpToGraphWithStrLen( FALSE ) [1] x1 = D", 91, 10, col[3]);
	AddPixel("LoadDivBmpToGraphWithStrLen( TRUE ) [0] x0 = B", 100, 10, col[1]);
	AddPixel("LoadDivBmpToGraphWithStrLen( TRUE ) [1] x1 = C", 111, 10, col[2]);
	int ng[2] = { -1, -1 };
	AddInt("LoadDivBmpToGraphWithStrLen( too large )", LoadDivBmpToGraphWithStrLen(padded.c_str(), len, 2, 2, 1, 3, 2, ng, TRUE, FALSE), -1);
	AddInt("LoadDivGraphWithStrLen( null )", LoadDivGraphWithStrLen(nullptr, 0, 2, 2, 1, 2, 2, ng), -1);
	AddInt("LoadReverseDivGraphWithStrLen( null )", LoadReverseDivGraphWithStrLen(nullptr, 0, 2, 2, 1, 2, 2, ng), -1);

	// 読み込んで、そのまま描く
	AddInt("LoadGraphScreenWithStrLen", LoadGraphScreenWithStrLen(120, 10, padded.c_str(), len, FALSE), 0);
	AddPixel("LoadGraphScreenWithStrLen x0 = A", 120, 10, col[0]);
	AddPixel("LoadGraphScreenWithStrLen x3 = D", 123, 11, col[3]);
	AddInt("LoadGraphScreenWithStrLen( no file )", LoadGraphScreenWithStrLen(0, 0, "main101_no_such_file.png", 24, TRUE), -1);
	AddInt("LoadGraphScreenWithStrLen( null )", LoadGraphScreenWithStrLen(0, 0, nullptr, 0, TRUE), -1);

	DeleteGraph(bmp);
	DeleteGraph(bmpRev);
	DeleteGraph(rev);
	for (int i = 0; i < 2; i++)
	{
		DeleteGraph(div[i]);
		DeleteGraph(divRev[i]);
		DeleteGraph(divBmp[i]);
		DeleteGraph(divBmpRev[i]);
	}
	std::remove(path);
}

// ---- Reload 系：既存のハンドルへ、画像を読み直す ----
// 4x2 の画像( 左から col[0]〜col[3]。2 行とも同じ )を書き出す
static bool WriteColorPng4x2(const char* path, const unsigned int* col)
{
	unsigned char px[4 * 2 * 3];
	for (int y = 0; y < 2; y++)
	{
		for (int x = 0; x < 4; x++)
		{
			unsigned char* p = px + (y * 4 + x) * 3;
			p[0] = (col[x] >> 16) & 0xff; p[1] = (col[x] >> 8) & 0xff; p[2] = col[x] & 0xff;
		}
	}
	return WriteTestPng(path, 4, 2, 3, px);
}

// ---- LoadDivGraphF 系：分割の大きさと間隔を float で指定する ----
static void AddFloat(const char* label, float got, float expected)
{
	const bool ok = std::fabs(got - expected) < 0.0001f;
	if (!ok) g_AddNgCount++;
	printf("add: %-60s = %.3f (expected %.3f)%s\n", label, got, expected, ok ? "" : " <-- NG");
}

static void CheckLoadDivF()
{
	const unsigned int col[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00 };
	const char* path = "main101_tmp_divf.png";
	AddInt("divF: write png", WriteColorPng4x2(path, col) ? 1 : 0, 1);
	const std::string padded = std::string(path) + "###";  // 長さより後ろの「###」は、ファイル名に含めない
	const size_t len = std::strlen(path);

	// 整数の版と同じ大きさ( 2.0 )で分けたとき、整数の版と同じ画素になる
	int divF[2] = { -1, -1 }, divFS[2] = { -1, -1 }, divRevF[2] = { -1, -1 }, divRevFS[2] = { -1, -1 }, divBmpF[2] = { -1, -1 }, divBmpFS[2] = { -1, -1 };
	AddInt("LoadDivGraphF", LoadDivGraphF(path, 2, 2, 1, 2.0f, 2.0f, divF), 0);
	AddInt("LoadDivGraphFWithStrLen", LoadDivGraphFWithStrLen(padded.c_str(), len, 2, 2, 1, 2.0f, 2.0f, divFS), 0);
	AddInt("LoadReverseDivGraphF", LoadReverseDivGraphF(path, 2, 2, 1, 2.0f, 2.0f, divRevF), 0);
	AddInt("LoadReverseDivGraphFWithStrLen", LoadReverseDivGraphFWithStrLen(padded.c_str(), len, 2, 2, 1, 2.0f, 2.0f, divRevFS), 0);
	AddInt("LoadDivBmpToGraphF( reverse FALSE )", LoadDivBmpToGraphF(path, 2, 2, 1, 2.0f, 2.0f, divBmpF, TRUE, FALSE), 0);
	AddInt("LoadDivBmpToGraphFWithStrLen( reverse TRUE )", LoadDivBmpToGraphFWithStrLen(padded.c_str(), len, 2, 2, 1, 2.0f, 2.0f, divBmpFS, TRUE, TRUE), 0);
	const int* sets[6] = { divF, divFS, divRevF, divRevFS, divBmpF, divBmpFS };
	const char* names[6] = { "LoadDivGraphF", "LoadDivGraphFWithStrLen", "LoadReverseDivGraphF", "LoadReverseDivGraphFWithStrLen", "LoadDivBmpToGraphF( FALSE )", "LoadDivBmpToGraphFWithStrLen( TRUE )" };
	const bool reversed[6] = { false, false, true, true, false, true };
	for (int k = 0; k < 6; k++)
	{
		const int bx = 10 + 30 * k;
		DrawGraph(bx, 30, sets[k][0], FALSE);
		DrawGraph(bx + 10, 30, sets[k][1], FALSE);
		char label[96];
		snprintf(label, sizeof(label), "%s [0] x0", names[k]);
		AddPixel(label, bx, 30, reversed[k] ? col[1] : col[0]);
		snprintf(label, sizeof(label), "%s [1] x1", names[k]);
		AddPixel(label, bx + 11, 30, reversed[k] ? col[2] : col[3]);
	}

	// 大きさが小数のとき：GetGraphSizeF は小数のまま、GetGraphSize は整数( 切り捨て )
	int frac[2] = { -1, -1 };
	AddInt("LoadDivGraphF( 1.5 x 2 )", LoadDivGraphF(path, 2, 2, 1, 1.5f, 2.0f, frac, FALSE, 2.0f, 0.0f), 0);
	float fw = 0.0f, fh = 0.0f;
	int iw = 0, ih = 0;
	AddInt("GetGraphSizeF( float 1.5 x 2 )", GetGraphSizeF(frac[0], &fw, &fh), 0);
	AddInt("GetGraphSize( float 1.5 x 2 )", GetGraphSize(frac[0], &iw, &ih), 0);
	AddFloat("GetGraphSizeF width( float 1.5 x 2 )", fw, 1.5f);
	AddFloat("GetGraphSizeF height( float 1.5 x 2 )", fh, 2.0f);
	AddInt("GetGraphSize width( float 1.5 x 2 )", iw, 1);
	AddInt("GetGraphSize height( float 1.5 x 2 )", ih, 2);
	// 整数で分けたハンドルは、整数の大きさを、そのまま float で返す
	AddInt("GetGraphSizeF( int 2 x 2 )", GetGraphSizeF(divF[0], &fw, &fh), 0);
	AddFloat("GetGraphSizeF width( int 2 x 2 )", fw, 2.0f);
	AddFloat("GetGraphSizeF height( int 2 x 2 )", fh, 2.0f);

	// 失敗するもの
	int ng[2] = { -1, -1 };
	AddInt("LoadDivBmpToGraphF( too large )", LoadDivBmpToGraphF(path, 2, 2, 1, 3.0f, 2.0f, ng, TRUE, FALSE), -1);
	AddInt("LoadDivGraphF( size 0 )", LoadDivGraphF(path, 2, 2, 1, 0.0f, 2.0f, ng), -1);
	AddInt("LoadDivGraphF( no file )", LoadDivGraphF("main101_no_such_file.png", 2, 2, 1, 2.0f, 2.0f, ng), -1);
	AddInt("LoadDivGraphFWithStrLen( null )", LoadDivGraphFWithStrLen(nullptr, 0, 2, 2, 1, 2.0f, 2.0f, ng), -1);
	AddInt("LoadReverseDivGraphFWithStrLen( null )", LoadReverseDivGraphFWithStrLen(nullptr, 0, 2, 2, 1, 2.0f, 2.0f, ng), -1);
	AddInt("LoadDivBmpToGraphFWithStrLen( null )", LoadDivBmpToGraphFWithStrLen(nullptr, 0, 2, 2, 1, 2.0f, 2.0f, ng, TRUE, FALSE), -1);

	for (int k = 0; k < 6; k++) { DeleteGraph(sets[k][0]); DeleteGraph(sets[k][1]); }
	DeleteGraph(frac[0]);
	DeleteGraph(frac[1]);
	std::remove(path);
}

// 読み直した 1 枚を描いて、左端と右端の画素を調べる( 次の読み直しの前に、描いた直後に調べる )
static void CheckReloadOne(const char* label, int handle, int x, int y, unsigned int left, unsigned int right)
{
	DrawGraph(x, y, handle, FALSE);
	char buf[128];
	std::snprintf(buf, sizeof(buf), "%s x0", label);
	AddPixel(buf, x, y, left);
	std::snprintf(buf, sizeof(buf), "%s x3", label);
	AddPixel(buf, x + 3, y + 1, right);
}

// 読み直した分割の 2 枚( 2x2 )を描いて、各コマの左の列と右の列を調べる
static void CheckReloadDiv(const char* label, const int* handle, int x, int y, unsigned int a0, unsigned int a1, unsigned int b0, unsigned int b1)
{
	DrawGraph(x, y, handle[0], FALSE);
	DrawGraph(x + 10, y, handle[1], FALSE);
	char buf[128];
	std::snprintf(buf, sizeof(buf), "%s [0] x0", label);
	AddPixel(buf, x, y, a0);
	std::snprintf(buf, sizeof(buf), "%s [0] x1", label);
	AddPixel(buf, x + 1, y, a1);
	std::snprintf(buf, sizeof(buf), "%s [1] x0", label);
	AddPixel(buf, x + 10, y, b0);
	std::snprintf(buf, sizeof(buf), "%s [1] x1", label);
	AddPixel(buf, x + 11, y, b1);
}

// 画像 A( 赤、緑、青、黄 )と画像 B( 水色、赤紫、白、灰 )を交互に読み直して、画素を調べる
static void CheckReload()
{
	const unsigned int colA[4] = { 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFF00 };
	const unsigned int colB[4] = { 0x00FFFF, 0xFF00FF, 0xFFFFFF, 0x808080 };
	const char* pathA = "main101_tmp_reload_a.png";
	const char* pathB = "main101_tmp_reload_b.png";
	const char* pathC = "main101_tmp_reload_c.png";
	AddInt("reload: write png A", WriteColorPng4x2(pathA, colA) ? 1 : 0, 1);
	AddInt("reload: write png B", WriteColorPng4x2(pathB, colB) ? 1 : 0, 1);
	// 大きさが違う画像( 2x2 )
	const unsigned char pixelsC[2 * 2 * 3] = {};
	AddInt("reload: write png C", WriteTestPng(pathC, 2, 2, 3, pixelsC) ? 1 : 0, 1);
	const std::string paddedA = std::string(pathA) + "###";  // 長さより後ろの「###」は、ファイル名に含めない
	const std::string paddedB = std::string(pathB) + "###";
	const size_t lenA = std::strlen(pathA);
	const size_t lenB = std::strlen(pathB);

	// 1 枚の読み直し( 毎回、直前と違う画像にする )
	const int h = LoadGraph(pathA);
	AddInt("ReloadGraph( B, reverse FALSE )", ReloadGraph(pathB, h, FALSE), 0);
	CheckReloadOne("ReloadGraph( B, FALSE )", h, 10, 30, colB[0], colB[3]);
	AddInt("ReloadGraph( A, reverse TRUE )", ReloadGraph(pathA, h, TRUE), 0);
	CheckReloadOne("ReloadGraph( A, TRUE )", h, 20, 30, colA[3], colA[0]);
	AddInt("ReloadReverseGraph( B )", ReloadReverseGraph(pathB, h), 0);
	CheckReloadOne("ReloadReverseGraph( B )", h, 30, 30, colB[3], colB[0]);
	AddInt("ReloadGraphWithStrLen( A, FALSE )", ReloadGraphWithStrLen(paddedA.c_str(), lenA, h, FALSE), 0);
	CheckReloadOne("ReloadGraphWithStrLen( A, FALSE )", h, 40, 30, colA[0], colA[3]);
	AddInt("ReloadReverseGraphWithStrLen( A )", ReloadReverseGraphWithStrLen(paddedA.c_str(), lenA, h), 0);
	CheckReloadOne("ReloadReverseGraphWithStrLen( A )", h, 50, 30, colA[3], colA[0]);

	// 読み直せない場合は -1 で、中身は変わらない
	AddInt("ReloadGraph( size differs )", ReloadGraph(pathC, h, FALSE), -1);
	AddInt("ReloadGraph( null )", ReloadGraph(nullptr, h, FALSE), -1);
	AddInt("ReloadGraph( no file )", ReloadGraph("main101_no_such_file.png", h, FALSE), -1);
	AddInt("ReloadGraph( bad handle )", ReloadGraph(pathB, -1, FALSE), -1);
	AddInt("ReloadGraphWithStrLen( null )", ReloadGraphWithStrLen(nullptr, 0, h, FALSE), -1);
	CheckReloadOne("ReloadGraph( after NG )", h, 60, 30, colA[3], colA[0]);

	// 分割の読み直し( 2 x 1 に分けて、1 つが 2x2 )
	int div[2] = { -1, -1 };
	AddInt("reload: LoadDivGraph", LoadDivGraph(pathA, 2, 2, 1, 2, 2, div), 0);
	AddInt("ReloadDivGraph( B )", ReloadDivGraph(pathB, 2, 2, 1, 2, 2, div, FALSE), 0);
	CheckReloadDiv("ReloadDivGraph( B )", div, 10, 50, colB[0], colB[1], colB[2], colB[3]);
	AddInt("ReloadReverseDivGraph( A )", ReloadReverseDivGraph(pathA, 2, 2, 1, 2, 2, div), 0);
	CheckReloadDiv("ReloadReverseDivGraph( A )", div, 50, 50, colA[1], colA[0], colA[3], colA[2]);
	AddInt("ReloadDivGraphF( B )", ReloadDivGraphF(pathB, 2, 2, 1, 2.0f, 2.0f, div, FALSE), 0);
	CheckReloadDiv("ReloadDivGraphF( B )", div, 90, 50, colB[0], colB[1], colB[2], colB[3]);
	AddInt("ReloadReverseDivGraphF( A )", ReloadReverseDivGraphF(pathA, 2, 2, 1, 2.0f, 2.0f, div), 0);
	CheckReloadDiv("ReloadReverseDivGraphF( A )", div, 130, 50, colA[1], colA[0], colA[3], colA[2]);
	AddInt("ReloadDivGraphWithStrLen( B )", ReloadDivGraphWithStrLen(paddedB.c_str(), lenB, 2, 2, 1, 2, 2, div, FALSE), 0);
	CheckReloadDiv("ReloadDivGraphWithStrLen( B )", div, 170, 50, colB[0], colB[1], colB[2], colB[3]);
	AddInt("ReloadReverseDivGraphWithStrLen( A )", ReloadReverseDivGraphWithStrLen(paddedA.c_str(), lenA, 2, 2, 1, 2, 2, div), 0);
	CheckReloadDiv("ReloadReverseDivGraphWithStrLen( A )", div, 210, 50, colA[1], colA[0], colA[3], colA[2]);
	AddInt("ReloadDivGraphFWithStrLen( B )", ReloadDivGraphFWithStrLen(paddedB.c_str(), lenB, 2, 2, 1, 2.0f, 2.0f, div, FALSE), 0);
	CheckReloadDiv("ReloadDivGraphFWithStrLen( B )", div, 250, 50, colB[0], colB[1], colB[2], colB[3]);
	AddInt("ReloadReverseDivGraphFWithStrLen( A )", ReloadReverseDivGraphFWithStrLen(paddedA.c_str(), lenA, 2, 2, 1, 2.0f, 2.0f, div), 0);
	CheckReloadDiv("ReloadReverseDivGraphFWithStrLen( A )", div, 290, 50, colA[1], colA[0], colA[3], colA[2]);

	// 読み直せない場合は -1 で、中身は変わらない
	const int badDiv[2] = { -1, -1 };
	AddInt("ReloadDivGraph( size differs )", ReloadDivGraph(pathB, 2, 2, 1, 3, 2, div, FALSE), -1);
	AddInt("ReloadDivGraph( null file )", ReloadDivGraph(nullptr, 2, 2, 1, 2, 2, div, FALSE), -1);
	AddInt("ReloadDivGraph( null array )", ReloadDivGraph(pathB, 2, 2, 1, 2, 2, nullptr, FALSE), -1);
	AddInt("ReloadDivGraph( bad handles )", ReloadDivGraph(pathB, 2, 2, 1, 2, 2, badDiv, FALSE), -1);
	AddInt("ReloadDivGraphWithStrLen( null )", ReloadDivGraphWithStrLen(nullptr, 0, 2, 2, 1, 2, 2, div, FALSE), -1);
	CheckReloadDiv("ReloadDivGraph( after NG )", div, 10, 80, colA[1], colA[0], colA[3], colA[2]);

	DeleteGraph(h);
	DeleteGraph(div[0]);
	DeleteGraph(div[1]);
	std::remove(pathA);
	std::remove(pathB);
	std::remove(pathC);
}

// 保存して、読み直す( 結果が 0、幅 8。exactPixel が TRUE なら、画素が赤のまま )
static void CheckSavedValid(const char* label, int result, const char* path, bool exactPixel)
{
	AddInt(label, result, 0);
	const int g = LoadGraph(path);
	int w = 0, h = 0;
	GetGraphSize(g, &w, &h);
	AddInt(label, w, 8);
	if (exactPixel)
	{
		DrawGraph(150, 100, g, FALSE);
		AddPixel(label, 151, 101, 0xFF0000);
	}
	DeleteGraph(g);
	std::remove(path);
}

// SaveDrawValidGraph 系( scr：いまの描画先。画面の一部を保存する )
static void CheckSaveValidGraph(int scr)
{
	const char* names[8] = {
		"main101_tmp_v1.bmp", "main101_tmp_v2.bmp", "main101_tmp_v3.jpg", "main101_tmp_v4.jpg",
		"main101_tmp_v5.png", "main101_tmp_v6.bmp", "main101_tmp_v7.dds", "main101_tmp_v8.dds" };
	std::string padded[8];
	for (int i = 0; i < 8; i++) padded[i] = std::string(names[i]) + "###";

	DrawBox(10, 10, 18, 18, GetColor(255, 0, 0), TRUE);
	CheckSavedValid("saveV BMP", SaveDrawValidGraphToBMP(scr, 10, 10, 18, 18, names[0]), names[0], true);
	CheckSavedValid("saveV BMPWithStrLen", SaveDrawValidGraphToBMPWithStrLen(scr, 10, 10, 18, 18, padded[1].c_str(), std::strlen(names[1])), names[1], true);
	CheckSavedValid("saveV JPEG", SaveDrawValidGraphToJPEG(scr, 10, 10, 18, 18, names[2]), names[2], false);
	CheckSavedValid("saveV JPEGWithStrLen", SaveDrawValidGraphToJPEGWithStrLen(scr, 10, 10, 18, 18, padded[3].c_str(), std::strlen(names[3])), names[3], false);
	CheckSavedValid("saveV PNGWithStrLen", SaveDrawValidGraphToPNGWithStrLen(scr, 10, 10, 18, 18, padded[4].c_str(), std::strlen(names[4])), names[4], true);
	CheckSavedValid("saveV WithStrLen( BMP type )", SaveDrawValidGraphWithStrLen(scr, 10, 10, 18, 18, padded[5].c_str(), std::strlen(names[5]), DX_IMAGESAVETYPE_BMP), names[5], true);
	AddInt("saveV DDS", SaveDrawValidGraphToDDS(scr, 10, 10, 18, 18, names[6]), 0);
	AddInt("saveV DDS: file exists", std::remove(names[6]), 0);
	AddInt("saveV DDSWithStrLen", SaveDrawValidGraphToDDSWithStrLen(scr, 10, 10, 18, 18, padded[7].c_str(), std::strlen(names[7])), 0);
	AddInt("saveV DDSWithStrLen: file exists", std::remove(names[7]), 0);
}

// DrawCircle の画素が、本家の手順どおりかを調べる( 半径 5。# が塗られる画素 )
static void CheckCircleShape()
{
	static const char* const fill[13] = {
		".............",
		"....#####....",
		"...#######...",
		"..#########..",
		".###########.",
		".###########.",
		".###########.",
		".###########.",
		".###########.",
		"..#########..",
		"...#######...",
		"....#####....",
		".............",
	};
	static const char* const line[13] = {
		".............",
		"....#####....",
		"...#.....#...",
		"..#.......#..",
		".#.........#.",
		".#.........#.",
		".#.........#.",
		".#.........#.",
		".#.........#.",
		"..#.......#..",
		"...#.....#...",
		"....#####....",
		".............",
	};
	for (int flag = 0; flag < 2; flag++)
	{
		ClearDrawScreen();
		DrawCircle(20, 20, 5, GetColor(255, 255, 255), flag);
		int wrong = 0;
		for (int y = 0; y < 13; y++)
			for (int x = 0; x < 13; x++)
			{
				const bool on = (GetPixel(14 + x, 14 + y) & 0xFFFFFF) != 0;
				if (on != ((flag ? fill : line)[y][x] == '#')) wrong++;
			}
		AddInt(flag ? "DrawCircle fill pixels" : "DrawCircle line pixels", wrong, 0);
	}
}

// ---- DrawQuadrangleAA、DrawRoundRectAA、BeginAADraw、EndAADraw、DrawQuadrangleToZBuffer、DrawRoundRectToZBuffer ----
// 縁のぼかしの画素は、ここでは調べない。内側と外側の画素、戻り値、設定が戻ること、縁に画素があることを調べる。
static int CountLit(int x1, int y1, int x2, int y2)
{
	int n = 0;
	for (int y = y1; y <= y2; y++)
		for (int x = x1; x <= x2; x++)
			if ((GetPixel(x, y) & 0xFFFFFF) != 0) n++;
	return n;
}

static void CheckAAShapes()
{
	const unsigned int white = GetColor(255, 255, 255);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	SetUseZBufferFlag(FALSE);

	// 四角形( 塗りつぶし )
	ClearDrawScreen();
	AddInt("DrawQuadrangleAA( fill ): return", DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, white, TRUE), 0);
	AddPixel("DrawQuadrangleAA( fill ): inside", 40, 40, 0xFFFFFF);
	AddPixel("DrawQuadrangleAA( fill ): outside left-top", 10, 10, 0);
	AddPixel("DrawQuadrangleAA( fill ): outside right", 70, 40, 0);
	AddPixel("DrawQuadrangleAA( fill ): outside bottom", 40, 70, 0);

	// 頂点の順番が逆でも同じ
	ClearDrawScreen();
	DrawQuadrangleAA(20.0f, 20.0f, 20.0f, 60.0f, 60.0f, 60.0f, 60.0f, 20.0f, white, TRUE);
	AddPixel("DrawQuadrangleAA( fill, reversed order ): inside", 40, 40, 0xFFFFFF);
	AddPixel("DrawQuadrangleAA( fill, reversed order ): outside", 70, 40, 0);

	// 四角形( 線、太い )：中は空、辺の上は塗られる
	ClearDrawScreen();
	AddInt("DrawQuadrangleAA( line, thick ): return", DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, white, FALSE, 8.0f), 0);
	AddPixel("DrawQuadrangleAA( line, thick ): inside is empty", 40, 40, 0);
	AddPixel("DrawQuadrangleAA( line, thick ): on edge", 20, 40, 0xFFFFFF);
	AddPixel("DrawQuadrangleAA( line, thick ): outside", 10, 40, 0);

	// 四角形( 線、細い )：辺の近くに画素がある
	ClearDrawScreen();
	DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, white, FALSE, 1.0f);
	AddPixel("DrawQuadrangleAA( line, thin ): inside is empty", 40, 40, 0);
	AddInt("DrawQuadrangleAA( line, thin ): pixels near left edge", CountLit(18, 38, 22, 42) > 0 ? 1 : 0, 1);

	// 四角形( 線 )：小さくて AA をやめる場合も描かれる
	ClearDrawScreen();
	AddInt("DrawQuadrangleAA( line, small ): return", DrawQuadrangleAA(30.0f, 30.0f, 34.0f, 30.0f, 34.0f, 34.0f, 30.0f, 34.0f, white, FALSE, 1.0f), 0);
	AddInt("DrawQuadrangleAA( line, small ): pixels", CountLit(28, 28, 36, 36) > 0 ? 1 : 0, 1);

	// 角丸四角形( 塗りつぶし )
	ClearDrawScreen();
	AddInt("DrawRoundRectAA( fill ): return", DrawRoundRectAA(20.0f, 20.0f, 100.0f, 60.0f, 10.0f, 10.0f, 8, white, TRUE), 0);
	AddPixel("DrawRoundRectAA( fill ): inside", 60, 40, 0xFFFFFF);
	AddPixel("DrawRoundRectAA( fill ): top edge middle", 60, 22, 0xFFFFFF);
	AddPixel("DrawRoundRectAA( fill ): rounded corner is empty", 21, 21, 0);
	AddPixel("DrawRoundRectAA( fill ): outside", 110, 40, 0);

	// 角丸四角形：x1 > x2、y1 > y2 は入れ替わる
	ClearDrawScreen();
	DrawRoundRectAA(100.0f, 60.0f, 20.0f, 20.0f, 10.0f, 10.0f, 8, white, TRUE);
	AddPixel("DrawRoundRectAA( fill, swapped corners ): inside", 60, 40, 0xFFFFFF);
	AddPixel("DrawRoundRectAA( fill, swapped corners ): outside", 110, 40, 0);

	// 角丸四角形( 線、太い )
	ClearDrawScreen();
	AddInt("DrawRoundRectAA( line, thick ): return", DrawRoundRectAA(20.0f, 20.0f, 100.0f, 60.0f, 10.0f, 10.0f, 8, white, FALSE, 6.0f), 0);
	AddPixel("DrawRoundRectAA( line, thick ): inside is empty", 60, 40, 0);
	AddPixel("DrawRoundRectAA( line, thick ): on top edge", 60, 21, 0xFFFFFF);
	AddPixel("DrawRoundRectAA( line, thick ): outside", 60, 10, 0);

	// 角丸四角形( 線、細い )
	ClearDrawScreen();
	DrawRoundRectAA(20.0f, 20.0f, 100.0f, 60.0f, 10.0f, 10.0f, 8, white, FALSE, 1.0f);
	AddPixel("DrawRoundRectAA( line, thin ): inside is empty", 60, 40, 0);
	AddInt("DrawRoundRectAA( line, thin ): pixels near top edge", CountLit(58, 18, 62, 22) > 0 ? 1 : 0, 1);
}

// BeginAADraw / EndAADraw：戻り値と、描画モードと輝度が戻ること。間に描いても描かれる
static void CheckAABeginEnd()
{
	const unsigned int white = GetColor(255, 255, 255);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawMode(DX_DRAWMODE_NEAREST);
	SetDrawBright(100, 150, 200);
	ClearDrawScreen();

	AddInt("BeginAADraw: return", BeginAADraw(), 0);
	AddInt("DrawQuadrangleAA( in Begin ): return", DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, white, TRUE), 0);
	AddInt("DrawRoundRectAA( in Begin ): return", DrawRoundRectAA(70.0f, 20.0f, 110.0f, 60.0f, 8.0f, 8.0f, 8, white, TRUE), 0);
	AddInt("EndAADraw: return", EndAADraw(), 0);

	AddInt("EndAADraw: DrawMode is restored", GetDrawMode(), DX_DRAWMODE_NEAREST);
	int r = 0, g = 0, b = 0;
	GetDrawBright(&r, &g, &b);
	AddInt("EndAADraw: DrawBright R is restored", r, 100);
	AddInt("EndAADraw: DrawBright G is restored", g, 150);
	AddInt("EndAADraw: DrawBright B is restored", b, 200);
	AddInt("in Begin: quadrangle is drawn", CountLit(30, 30, 50, 50) > 0 ? 1 : 0, 1);
	AddInt("in Begin: round rect is drawn", CountLit(80, 30, 100, 50) > 0 ? 1 : 0, 1);

	SetDrawMode(DX_DRAWMODE_BILINEAR);
	SetDrawBright(255, 255, 255);
}

// DrawQuadrangleToZBuffer、DrawRoundRectToZBuffer：MASK は図形の位置の深度を 0.0 に、CLEAR は 0.9 にする。色は変わらない
static void CheckShapeToZBuffer(const char* name, int (*draw)(int), int inX, int inY, int outX, int outY)
{
	const unsigned int red = GetColor(200, 0, 0);
	const unsigned int blue = GetColor(0, 0, 200);
	char label[160];

	SetupState();
	ClearDrawScreen();
	std::snprintf(label, sizeof(label), "%s( MASK ): return", name);
	AddInt(label, draw(DX_ZWRITE_MASK), 0);
	std::snprintf(label, sizeof(label), "%s( MASK ): color kept", name);
	AddPixel(label, inX, inY, 0);
	ZFill(0.5f, red);
	std::snprintf(label, sizeof(label), "%s( MASK ): inside is hidden", name);
	AddPixel(label, inX, inY, 0);
	std::snprintf(label, sizeof(label), "%s( MASK ): outside passes", name);
	AddPixel(label, outX, outY, red & 0xFFFFFF);

	SetupState();
	ClearDrawScreen();
	ZFill(0.5f, red);
	std::snprintf(label, sizeof(label), "%s( CLEAR ): return", name);
	AddInt(label, draw(DX_ZWRITE_CLEAR), 0);
	ZFill(0.7f, blue);
	std::snprintf(label, sizeof(label), "%s( CLEAR ): inside passes z 0.7", name);
	AddPixel(label, inX, inY, blue & 0xFFFFFF);
	std::snprintf(label, sizeof(label), "%s( CLEAR ): outside stays", name);
	AddPixel(label, outX, outY, red & 0xFFFFFF);
}

static void CheckAAToZBuffer()
{
	const int prev = GetDrawScreen();
	const int zscr = MakeScreen(RegionW, RegionH, FALSE);
	SetDrawScreen(zscr);
	ClearDrawScreen();

	CheckShapeToZBuffer("DrawQuadrangleToZBuffer", [](int m) -> int { return DrawQuadrangleToZBuffer(20, 20, 60, 20, 60, 60, 20, 60, TRUE, m); }, 40, 40, 80, 40);
	CheckShapeToZBuffer("DrawRoundRectToZBuffer", [](int m) -> int { return DrawRoundRectToZBuffer(20, 20, 100, 60, 10, 10, TRUE, m); }, 60, 40, 110, 40);

	SetUseZBufferFlag(FALSE);
	SetDrawZ(0.2f);
	SetDrawScreen(prev);
	DeleteGraph(zscr);
}

static void CheckAADraw()
{
	CheckAAShapes();
	CheckAABeginEnd();
	CheckAAToZBuffer();
}

// ---- 本家にあって docs に無い関数( リソースからの読み込み、メインウインドウ、NotWinFlag )----
static void CheckNotInDocs()
{
	AddInt("GetMainWindowHandle( not null )", GetMainWindowHandle() != nullptr ? 1 : 0, 1);

	// SetNotWinFlag( TRUE ) は、GetNotDrawFlag を TRUE にしたままにする( 本家と同じ )ので、FALSE だけ確かめる
	AddInt("GetNotDrawFlag( at start )", GetNotDrawFlag(), FALSE);
	AddInt("SetNotWinFlag( FALSE )", SetNotWinFlag(FALSE), 0);
	AddInt("GetNotDrawFlag( after SetNotWinFlag FALSE )", GetNotDrawFlag(), FALSE);

	// 実行ファイルにリソースを持たないので、どれも見つからず -1( 本家と同じ )
	int ng[2] = { -1, -1 };
	AddInt("LoadGraphToResource( no ID )", LoadGraphToResource(32000), -1);
	AddInt("LoadGraphToResource( no name )", LoadGraphToResource("main101_no_res", "main101_no_type"), -1);
	AddInt("LoadDivGraphToResource( no ID )", LoadDivGraphToResource(32000, 2, 2, 1, 2, 2, ng), -1);
	AddInt("LoadDivGraphToResource( no name )", LoadDivGraphToResource("main101_no_res", "main101_no_type", 2, 2, 1, 2, 2, ng), -1);
	AddInt("LoadSoundMemByResource( no name )", LoadSoundMemByResource("main101_no_res", "main101_no_type"), -1);
}

// ---- GetWindowPosition、SetIgnoreDrawGraphColor( GetIgnoreDrawGraphColor )、SetScreenFlipTargetWindow ----
static void CheckWindowPosition()
{
	int x = -99999, y = -99999;
	AddInt("GetWindowPosition( return )", GetWindowPosition(&x, &y), 0);
	RECT rect = {};
	GetWindowRect(g_MainWindowHandle, &rect);
	AddInt("GetWindowPosition( x = GetWindowRect left )", x, rect.left);
	AddInt("GetWindowPosition( y = GetWindowRect top )", y, rect.top);
	POINT client = { 0, 0 };
	ClientToScreen(g_MainWindowHandle, &client);
	AddInt("GetWindowPosition( frame included: x <= client x )", x <= client.x ? 1 : 0, 1);
	AddInt("GetWindowPosition( frame included: y < client y )", y < client.y ? 1 : 0, 1);
	int onlyX = -99999;
	AddInt("GetWindowPosition( y is NULL, return )", GetWindowPosition(&onlyX, nullptr), 0);
	AddInt("GetWindowPosition( y is NULL, x )", onlyX, rect.left);
	AddInt("GetWindowPosition( both NULL, return )", GetWindowPosition(nullptr, nullptr), 0);
}

// 8x8 の四角形( 三角形 2 つ )を、画像 img の全体を貼って描く
static void IgnoreTestPoly(float x, float y, int img)
{
	const float px[6] = { 0.0f, 8.0f, 0.0f, 8.0f, 8.0f, 0.0f };
	const float py[6] = { 0.0f, 0.0f, 8.0f, 0.0f, 8.0f, 8.0f };
	VERTEX2D v[6];
	for (int i = 0; i < 6; i++)
	{
		v[i] = { { x + px[i], y + py[i], 0.0f }, 1.0f, { 255, 255, 255, 255 }, px[i] / 8.0f, py[i] / 8.0f };
	}
	DrawPolygon2D(v, 2, img, TRUE);
}

static void CheckIgnoreDrawGraphColor(int scr)
{
	AddInt("GetIgnoreDrawGraphColor( default )", GetIgnoreDrawGraphColor(), FALSE);
	AddInt("SetIgnoreDrawGraphColor( TRUE, return )", SetIgnoreDrawGraphColor(TRUE), 0);
	AddInt("GetIgnoreDrawGraphColor( after TRUE )", GetIgnoreDrawGraphColor(), TRUE);
	SetIgnoreDrawGraphColor(5);
	AddInt("GetIgnoreDrawGraphColor( 5 is kept as is )", GetIgnoreDrawGraphColor(), 5);
	AddInt("SetIgnoreDrawGraphColor( FALSE, return )", SetIgnoreDrawGraphColor(FALSE), 0);
	AddInt("GetIgnoreDrawGraphColor( after FALSE )", GetIgnoreDrawGraphColor(), FALSE);

	// 画像：左半分が不透明な赤、右半分が透明( 8x8 )
	const int img = MakeScreen(8, 8, TRUE);
	SetDrawScreen(img);
	ClearDrawScreen();
	DrawBox(0, 0, 4, 8, GetColor(255, 0, 0), TRUE);
	SetDrawScreen(scr);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	const unsigned int bg = GetColor(0, 0, 64);
	DrawBox(0, 0, 320, 200, bg, TRUE);

	// 6 個を先に描いて、あとでまとめて読む( 設定が変わるところで、溜めた描画が区切られることも確かめる )
	DrawGraph(10, 10, img, TRUE);                    // 0：無視しない
	SetIgnoreDrawGraphColor(TRUE);
	DrawGraph(30, 10, img, TRUE);                    // 1：無視する
	SetDrawBright(255, 128, 0);
	DrawGraph(50, 10, img, TRUE);                    // 2：無視する + 明るさ
	SetDrawBright(255, 255, 255);
	IgnoreTestPoly(70.0f, 10.0f, img);               // 3：ポリゴンで、無視する
	SetIgnoreDrawGraphColor(FALSE);
	IgnoreTestPoly(90.0f, 10.0f, img);               // 4：ポリゴンで、無視しない
	DrawGraph(110, 10, img, TRUE);                   // 5：無視しない( 戻した )

	const unsigned int red = GetColor(255, 0, 0), white = GetColor(255, 255, 255), orange = GetColor(255, 128, 0);
	AddPixel("ignore: off, image color (red half)", 12, 14, red);
	AddPixel("ignore: off, transparent half stays background", 16, 14, bg);
	AddPixel("ignore: on, image color becomes white", 32, 14, white);
	AddPixel("ignore: on, transparent half stays background (alpha kept)", 36, 14, bg);
	AddPixel("ignore: on + SetDrawBright( 255, 128, 0 )", 52, 14, orange);
	AddPixel("ignore: on, DrawPolygon2D (red half)", 72, 14, white);
	AddPixel("ignore: on, DrawPolygon2D (transparent half)", 76, 14, bg);
	AddPixel("ignore: off, DrawPolygon2D (red half)", 92, 14, red);
	AddPixel("ignore: off again, DrawGraph (red half)", 112, 14, red);

	DeleteGraph(img);
	SetIgnoreDrawGraphColor(FALSE);
}

// ---- ブレンドモード( 描画の種類、α が 0 の画素、AA の前処理 )----
static void CheckAAModeSwitch(const char* name, int mode, int param, int inMode, int inParam)
{
	char label[160];
	int m = 0, p = 0;
	SetDrawBlendMode(mode, param);
	BeginAADraw();
	GetDrawBlendMode(&m, &p);
	std::snprintf(label, sizeof(label), "%s: mode in Begin", name);
	AddInt(label, m, inMode);
	std::snprintf(label, sizeof(label), "%s: param in Begin", name);
	AddInt(label, p, inParam);
	EndAADraw();
	GetDrawBlendMode(&m, &p);
	std::snprintf(label, sizeof(label), "%s: mode after End", name);
	AddInt(label, m, mode);
	std::snprintf(label, sizeof(label), "%s: param after End", name);
	AddInt(label, p, param);
}

static void BlendBack(unsigned int color)
{
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DrawBox(0, 0, 320, 200, color, TRUE);
}

static void CheckBlendModes(int scr)
{
	const unsigned int black = GetColor(0, 0, 0), white = GetColor(255, 255, 255), red = GetColor(255, 0, 0), blue = GetColor(0, 0, 255);
	const int prevMode = GetDrawMode();
	SetDrawScreen(scr);
	SetDrawBright(255, 255, 255);
	SetDrawMode(DX_DRAWMODE_NEAREST);

	// 画像：左半分が不透明な赤、右半分が透明( 8x8 )
	const int img = MakeScreen(8, 8, TRUE);
	SetDrawScreen(img);
	ClearDrawScreen();
	DrawBox(0, 0, 4, 8, red, TRUE);
	// 画像：乗算済みαの赤( RGBA = 128, 0, 0, 128 )。SRCCOLOR は、色と BlendParam( α )を、そのまま書く
	const int pma = MakeScreen(8, 8, TRUE);
	SetDrawScreen(pma);
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_SRCCOLOR, 128);
	DrawBox(0, 0, 8, 8, GetColor(128, 0, 0), TRUE);
	SetDrawScreen(scr);

	BlendBack(white);
	SetDrawBlendMode(DX_BLENDMODE_MUL, 255);
	DrawBox(10, 10, 18, 18, red, TRUE);
	DrawGraph(30, 10, img, TRUE);
	AddPixel("blend MUL: box", 12, 14, 0xFF0000);
	AddPixel("blend MUL: image", 32, 14, 0xFF0000);
	// MUL は、α が 0 の画素も掛ける( 本家の表：通常のシェーダー、α0 を描かない指定は偽 )。透明な画素の RGB は 0 なので、黒になる
	AddPixel("blend MUL: transparent half", 36, 14, 0x000000);

	BlendBack(black);
	SetDrawBlendMode(DX_BLENDMODE_INVSRC, 255);
	DrawBox(10, 10, 18, 18, red, TRUE);
	DrawGraph(30, 10, img, TRUE);
	IgnoreTestPoly(50.0f, 10.0f, img);
	AddPixel("blend INVSRC: box", 12, 14, 0x00FFFF);
	AddPixel("blend INVSRC: image", 32, 14, 0x00FFFF);
	AddPixel("blend INVSRC: DrawPolygon2D", 52, 14, 0x00FFFF);

	BlendBack(black);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA_X4, 255);
	DrawBox(10, 10, 18, 18, GetColor(32, 32, 32), TRUE);
	AddPixel("blend ALPHA_X4: box ( 32 x 4 )", 12, 14, 0x808080);

	// 乗算済みα：α が 2 回掛かると、黒の上で 40 0000 になる
	BlendBack(black);
	SetDrawBlendMode(DX_BLENDMODE_PMA_ALPHA, 255);
	DrawGraph(30, 10, pma, TRUE);
	IgnoreTestPoly(50.0f, 10.0f, pma);
	SetDrawBlendMode(DX_BLENDMODE_PMA_ALPHA, 128);
	DrawBox(10, 10, 18, 18, white, TRUE);
	AddPixel("blend PMA_ALPHA: premultiplied image on black", 32, 14, 0x800000);
	AddPixel("blend PMA_ALPHA: premultiplied DrawPolygon2D", 52, 14, 0x800000);
	AddPixel("blend PMA_ALPHA( 128 ): white box", 12, 14, 0x808080);
	BlendBack(white);
	SetDrawBlendMode(DX_BLENDMODE_PMA_ALPHA, 255);
	DrawGraph(30, 10, pma, TRUE);
	AddPixel("blend PMA_ALPHA: premultiplied image on white", 32, 14, 0xFF7F7F);

	// AA の描画：ブレンドモードの置き換え
	BlendBack(black);
	SetDrawBlendMode(DX_BLENDMODE_INVSRC, 255);
	DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, red, TRUE);
	int m = 0, p = 0;
	GetDrawBlendMode(&m, &p);
	AddPixel("AA( INVSRC -> ALPHA ): not inverted", 40, 40, 0xFF0000);
	AddInt("AA( INVSRC ): mode is restored", m, DX_BLENDMODE_INVSRC);
	AddInt("AA( INVSRC ): DrawMode is restored", GetDrawMode(), DX_DRAWMODE_NEAREST);

	BlendBack(black);
	SetDrawBlendMode(DX_BLENDMODE_PMA_ALPHA, 128);
	DrawQuadrangleAA(20.0f, 20.0f, 60.0f, 20.0f, 60.0f, 60.0f, 20.0f, 60.0f, white, TRUE);
	AddPixel("AA( PMA_ALPHA 128 ): inside", 40, 40, 0x808080);

	CheckAAModeSwitch("AA switch INVSRC", DX_BLENDMODE_INVSRC, 100, DX_BLENDMODE_ALPHA, 100);
	CheckAAModeSwitch("AA switch PMA_INVSRC", DX_BLENDMODE_PMA_INVSRC, 100, DX_BLENDMODE_PMA_ALPHA, 100);
	CheckAAModeSwitch("AA switch MUL", DX_BLENDMODE_MUL, 100, DX_BLENDMODE_MULA, 255);

	// α が 0 の画素は描かない( Z バッファにも書かない )
	const int zscr = MakeScreen(RegionW, RegionH, FALSE);
	SetDrawScreen(zscr);
	ClearDrawScreen();
	SetUseZBufferFlag(TRUE);
	SetWriteZBufferFlag(TRUE);
	SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
	SetDrawZ(0.3f);
	DrawGraph(10, 10, img, TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawZ(0.5f);
	DrawBox(0, 0, RegionW, RegionH, blue, TRUE);
	AddPixel("alpha 0: opaque half writes Z", 12, 14, 0xFF0000);
	AddPixel("alpha 0: transparent half does not write Z", 16, 14, 0x0000FF);
	SetUseZBufferFlag(FALSE);
	SetWriteZBufferFlag(FALSE);
	SetDrawZ(0.2f);

	SetDrawScreen(scr);
	SetDrawMode(prevMode);
	DeleteGraph(zscr);
	DeleteGraph(img);
	DeleteGraph(pma);
}

// ---- 全ブレンドモード、ブレンド画像と乗算済みα、線テクスチャの縁 ----
static void AddPixelNear(const char* label, int x, int y, unsigned int expected)
{
	const unsigned int got = GetPixel(x, y) & 0xFFFFFF;
	bool ok = true;
	for (int shift = 0; shift <= 16; shift += 8)
	{
		const int diff = (int)((got >> shift) & 0xFF) - (int)((expected >> shift) & 0xFF);
		if (diff < -1 || diff > 1) ok = false;
	}
	if (!ok) g_AddNgCount++;
	printf("add: %-60s = %06X (expected %06X +-1)%s\n", label, got, expected, ok ? "" : " <-- NG");
}

// 8x8 の、全体が 1 色( R, G, B, A )の画像。SRCCOLOR は、色と BlendParam( α )を、そのまま書く
static int MakeColorImage(int r, int g, int b, int a)
{
	const int img = MakeScreen(8, 8, TRUE);
	SetDrawScreen(img);
	ClearDrawScreen();
	SetDrawBlendMode(DX_BLENDMODE_SRCCOLOR, a);
	DrawBox(0, 0, 8, 8, GetColor(r, g, b), TRUE);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	return img;
}

static void CheckAllBlendModes(int scr)
{
	// 期待値は、本家の g_DefaultBlendDescArray とシェーダーの式から計算した値( CUSTOM は pub: で確認 )
	// 背景 ( 64, 128, 192 )、図形の色 ( 96, 64, 32 )、画像 ( 96, 64, 32, 128 )、BlendParam 128
	static const struct { int mode; unsigned int shape, image; } table[] =
	{
		{  0, 0x604020, 0x506070 },  // DX_BLENDMODE_NOBLEND
		{  1, 0x506070, 0x487098 },  // DX_BLENDMODE_ALPHA
		{  2, 0x70A0D0, 0x5890C8 },  // DX_BLENDMODE_ADD
		{  3, 0x1060B0, 0x2870B8 },  // DX_BLENDMODE_SUB
		{  4, 0x182018, 0x182018 },  // DX_BLENDMODE_MUL
		{  5, 0x70A0D0, 0x5890C8 },  // DX_BLENDMODE_SUB2
		{  6, 0x604020, 0x604020 },  // DX_BLENDMODE_XOR
		{  7, 0x604020, 0x604020 },  // DX_BLENDMODE_7
		{  8, 0x4080C0, 0x4080C0 },  // DX_BLENDMODE_DESTCOLOR
		{  9, 0x482008, 0x482008 },  // DX_BLENDMODE_INVDESTCOLOR
		{ 10, 0x70A0D0, 0x5890C8 },  // DX_BLENDMODE_INVSRC
		{ 11, 0x2C506C, 0x366896 },  // DX_BLENDMODE_MULA
		{ 12, 0xA0C0A0, 0x70A0B0 },  // DX_BLENDMODE_ALPHA_X4
		{ 13, 0xC0FFFF, 0x80C0E0 },  // DX_BLENDMODE_ADD_X4
		{ 14, 0x604020, 0x604020 },  // DX_BLENDMODE_SRCCOLOR
		{ 15, 0x808080, 0x90A0B0 },  // DX_BLENDMODE_HALF_ADD
		{ 16, 0x1060B0, 0x2870B8 },  // DX_BLENDMODE_SUB1
		{ 17, 0x506070, 0x6080A0 },  // DX_BLENDMODE_PMA_ALPHA
		{ 18, 0x70A0D0, 0x70A0D0 },  // DX_BLENDMODE_PMA_ADD
		{ 19, 0x1060B0, 0x1060B0 },  // DX_BLENDMODE_PMA_SUB
		{ 20, 0x70A0D0, 0x80C0FF },  // DX_BLENDMODE_PMA_INVSRC
		{ 21, 0xE1C0A0, 0xF1E0D0 },  // DX_BLENDMODE_PMA_ALPHA_X4
		{ 22, 0xFFFFFF, 0xFFFFFF },  // DX_BLENDMODE_PMA_ADD_X4
		{ 23, 0x000000, 0x000000 },  // DX_BLENDMODE_LIVE2D_ZERO
		{ 24, 0x808080, 0x90A0B0 },  // DX_BLENDMODE_LIVE2D_NORMAL
		{ 25, 0xA0C0E0, 0xA0C0E0 },  // DX_BLENDMODE_LIVE2D_ADD
		{ 26, 0x386078, 0x4880A8 },  // DX_BLENDMODE_LIVE2D_MULT
		{ 27, 0x2860A8, 0x2860A8 },  // DX_BLENDMODE_LIVE2D_MASK
		{ 28, 0x506070, 0x487098 },  // DX_BLENDMODE_SPINE_NORMAL
		{ 29, 0x70A0D0, 0x5890C8 },  // DX_BLENDMODE_SPINE_ADDITIVE
		{ 30, 0x386078, 0x4880A8 },  // DX_BLENDMODE_SPINE_MULTIPLY
		{ 33, 0x4080C0, 0x4080C0 },  // DX_BLENDMODE_DST_RGB_SRC_A
		{ 34, 0x4080C0, 0x4080C0 },  // DX_BLENDMODE_INVDESTCOLOR_A
		{ 35, 0x4080C0, 0x4080C0 },  // DX_BLENDMODE_MUL_A
		{ 36, 0x204060, 0x102030 },  // DX_BLENDMODE_PMA_INVDESTCOLOR_A
		{ 37, 0x204060, 0x102030 },  // DX_BLENDMODE_PMA_MUL_A
	};
	const int img = MakeColorImage(96, 64, 32, 128);
	SetDrawScreen(scr);
	char label[160];
	for (const auto& t : table)
	{
		BlendBack(GetColor(64, 128, 192));
		SetDrawBlendMode(t.mode, 128);
		DrawBox(10, 10, 18, 18, GetColor(96, 64, 32), TRUE);
		DrawGraph(30, 10, img, TRUE);
		IgnoreTestPoly(50.0f, 10.0f, img);
		std::snprintf(label, sizeof(label), "mode %d: box", t.mode);
		AddPixelNear(label, 12, 14, t.shape);
		std::snprintf(label, sizeof(label), "mode %d: image", t.mode);
		AddPixelNear(label, 32, 14, t.image);
		std::snprintf(label, sizeof(label), "mode %d: DrawPolygon2D", t.mode);
		AddPixelNear(label, 52, 14, t.image);
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DeleteGraph(img);
}

// SPINE_SCREEN はブレンド設定を作れないので、本家と同じく、前に描いた設定のまま描かれる
static void CheckSpineScreen(int scr)
{
	static const struct { const char* name; int prev; unsigned int shape, image; } table[] =
	{
		{ "after ALPHA", DX_BLENDMODE_ALPHA, 0x506070, 0x487098 },
		{ "after ADD", DX_BLENDMODE_ADD, 0x70A0D0, 0x5890C8 },
	};
	const int img = MakeColorImage(96, 64, 32, 128);
	SetDrawScreen(scr);
	char label[160];
	for (const auto& t : table)
	{
		BlendBack(GetColor(64, 128, 192));
		SetDrawBlendMode(t.prev, 128);
		DrawBox(100, 100, 108, 108, GetColor(96, 64, 32), TRUE);
		SetDrawBlendMode(DX_BLENDMODE_SPINE_SCREEN, 128);
		DrawBox(10, 10, 18, 18, GetColor(96, 64, 32), TRUE);
		DrawGraph(30, 10, img, TRUE);
		IgnoreTestPoly(50.0f, 10.0f, img);
		std::snprintf(label, sizeof(label), "mode 31 %s: box", t.name);
		AddPixelNear(label, 12, 14, t.shape);
		std::snprintf(label, sizeof(label), "mode 31 %s: image", t.name);
		AddPixelNear(label, 32, 14, t.image);
		std::snprintf(label, sizeof(label), "mode 31 %s: DrawPolygon2D", t.name);
		AddPixelNear(label, 52, 14, t.image);
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DeleteGraph(img);
}

// ブレンド画像あり + 乗算済みα：α で割って戻してから混ぜて、最後のαを掛ける
static void CheckBlendGraphPMA(int scr)
{
	const int img = MakeColorImage(96, 64, 32, 128);
	const int blend = MakeColorImage(32, 64, 96, 128);
	SetDrawScreen(scr);
	static const struct { const char* name; int type, p0, p1; unsigned int expected; } table[] =
	{
		{ "PMA + blend graph NORMAL( 128 )", DX_BLENDGRAPHTYPE_NORMAL, 128, 0, 0x404040 },
		{ "PMA + blend graph ALPHA", DX_BLENDGRAPHTYPE_ALPHA, 0, 0, 0x302010 },
		{ "PMA + blend graph WIPE( all shown )", DX_BLENDGRAPHTYPE_WIPE, 0, 64, 0x604020 },
	};
	for (const auto& t : table)
	{
		BlendBack(GetColor(0, 0, 0));
		SetDrawBlendMode(DX_BLENDMODE_PMA_ALPHA, 255);
		SetBlendGraphParam(blend, t.type, t.p0, t.p1);
		DrawGraph(30, 10, img, TRUE);
		SetBlendGraphParam(-1, DX_BLENDGRAPHTYPE_NORMAL, 0);
		AddPixelNear(t.name, 32, 14, t.expected);
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DeleteGraph(img);
	DeleteGraph(blend);
}

// ブレンド画像：RGBA を混ぜること、混ぜてから明るさを掛けること、ワイプの境界値の向き
static void CheckBlendGraphOrder(int scr)
{
	const int img = MakeColorImage(96, 64, 32, 255);
	const int half = MakeColorImage(96, 64, 32, 128);
	const int clear = MakeColorImage(32, 64, 96, 0);
	const int solid = MakeColorImage(32, 64, 96, 255);
	const int mid = MakeColorImage(32, 64, 96, 128);
	SetDrawScreen(scr);
	const struct { const char* name; int image, blend, type, p0, p1, r, g, b; unsigned int expected; } table[] =
	{
		{ "blend graph NORMAL lerps alpha", img, clear, DX_BLENDGRAPHTYPE_NORMAL, 128, 0, 255, 255, 255, 0x202020 },
		{ "blend graph bright after lerp", img, solid, DX_BLENDGRAPHTYPE_NORMAL, 255, 0, 255, 128, 0, 0x202000 },
		{ "wipe border 255 hides", img, mid, DX_BLENDGRAPHTYPE_WIPE, 255, 64, 255, 255, 255, 0x000000 },
		{ "wipe range 0 shows without blend", half, mid, DX_BLENDGRAPHTYPE_WIPE, 50, 0, 255, 255, 255, 0x604020 },
		{ "wipe range 0 hides", half, mid, DX_BLENDGRAPHTYPE_WIPE, 100, 0, 255, 255, 255, 0x000000 },
	};
	for (const auto& t : table)
	{
		BlendBack(GetColor(0, 0, 0));
		SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
		SetDrawBright(t.r, t.g, t.b);
		SetBlendGraphParam(t.blend, t.type, t.p0, t.p1);
		DrawGraph(30, 10, t.image, TRUE);
		SetBlendGraphParam(-1, DX_BLENDGRAPHTYPE_NORMAL, 0);
		SetDrawBright(255, 255, 255);
		AddPixelNear(t.name, 32, 14, t.expected);
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	DeleteGraph(img);
	DeleteGraph(half);
	DeleteGraph(clear);
	DeleteGraph(solid);
	DeleteGraph(mid);
}

// 線テクスチャの縁：乗算済みα用( RGBA が表の値 )を PMA_ALPHA で描くと、通常用を ALPHA で描いたのと同じ色になる
static void CheckAAEdgePMA(int scr)
{
	SetDrawScreen(scr);
	const unsigned int color = GetColor(255, 200, 100);
	static const char* const names[] = { "quadrangle fill", "quadrangle line thick", "quadrangle line thin",
		"round rect fill", "round rect line thick", "round rect line thin" };
	for (int shape = 0; shape < 6; shape++)
	{
		std::vector<unsigned int> first;
		int diffCount = 0, partial = 0;
		for (int pass = 0; pass < 2; pass++)
		{
			BlendBack(GetColor(0, 0, 64));
			SetDrawBlendMode(pass == 0 ? DX_BLENDMODE_ALPHA : DX_BLENDMODE_PMA_ALPHA, 255);
			if (shape < 3)
				DrawQuadrangleAA(20.3f, 24.7f, 90.6f, 18.2f, 84.1f, 79.4f, 26.8f, 70.5f, color, shape == 0 ? TRUE : FALSE, shape == 1 ? 6.0f : 1.0f);
			else
				DrawRoundRectAA(20.3f, 18.7f, 90.6f, 79.4f, 16.0f, 14.0f, 12, color, shape == 3 ? TRUE : FALSE, shape == 4 ? 6.0f : 1.0f);
			size_t n = 0;
			for (int y = 8; y < 92; y++)
				for (int x = 8; x < 102; x++, n++)
				{
					const unsigned int c = GetPixel(x, y) & 0xFFFFFF;
					if (pass == 0)
					{
						first.push_back(c);
						const unsigned int red = (c >> 16) & 0xFF;
						if (red > 0 && red < 255) partial++;
						continue;
					}
					for (int shift = 0; shift <= 16; shift += 8)
					{
						const int diff = (int)((c >> shift) & 0xFF) - (int)((first[n] >> shift) & 0xFF);
						if (diff < -1 || diff > 1) { diffCount++; break; }
					}
				}
		}
		char label[160];
		std::snprintf(label, sizeof(label), "AA edge %s: has soft edge pixels", names[shape]);
		AddInt(label, partial > 0 ? 1 : 0, 1);
		std::snprintf(label, sizeof(label), "AA edge %s: PMA differs from ALPHA ( pixels )", names[shape]);
		AddInt(label, diffCount, 0);
	}
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
}

// 転送先ウインドウに写った色を、画面から読む( 画面に出ている色。0x00BBGGRR )
static unsigned int ScreenPixelOf(HWND wnd, int cx, int cy)
{
	POINT origin = { 0, 0 };
	ClientToScreen(wnd, &origin);
	HDC dc = GetDC(nullptr);
	const unsigned int c = (unsigned int)GetPixel(dc, origin.x + cx, origin.y + cy);
	ReleaseDC(nullptr, dc);
	return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF); // 0xRRGGBB にそろえる
}

static void TargetPixel(const char* label, HWND wnd, int cx, int cy, unsigned int expected)
{
	const unsigned int got = ScreenPixelOf(wnd, cx, cy);
	if (got != expected) g_AddNgCount++;
	printf("add: %-60s = %06X (expected %06X)%s\n", label, got, expected, got == expected ? "" : " <-- NG");
}

static void TargetFlip(int frames)
{
	for (int i = 0; i < frames; i++)
	{
		ProcessMessage();
		ClearDrawScreen();
		DrawBox(0, 0, 1280, 720, GetColor(255, 0, 0), TRUE);
		ScreenFlip();
		Sleep(30);
	}
}

static void CheckScreenFlipTarget()
{
	SetDrawScreen(DX_SCREEN_BACK);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);
	AddInt("SetScreenFlipTargetWindow( NULL )", SetScreenFlipTargetWindow(nullptr), 0);
	AddInt("SetScreenFlipTargetWindow( main window )", SetScreenFlipTargetWindow(GetMainWindowHandle()), 0);

	// 閉じたウインドウは、-1
	HWND dead = CreateWindowExW(0, L"STATIC", L"dead", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	DestroyWindow(dead);
	AddInt("SetScreenFlipTargetWindow( destroyed window )", SetScreenFlipTargetWindow(dead, 1.0, 1.0), -1);

	// 枠なし 400x300 のウインドウ( クライアント領域が、そのまま 400x300 )
	HWND target = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"flip target", WS_POPUP | WS_VISIBLE, 40, 40, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	AddInt("target window created", target != nullptr ? 1 : 0, 1);
	if (target == nullptr) return;

	// 画面は 1280x720。0.25 倍なら、左上の 320x180 に写る
	AddInt("SetScreenFlipTargetWindow( new window, 0.25 )", SetScreenFlipTargetWindow(target, 0.25, 0.25), 0);
	TargetFlip(6);
	TargetPixel("target 0.25: inside (100,100)", target, 100, 100, 0xFF0000);
	TargetPixel("target 0.25: inside, just before right edge (318,100)", target, 318, 100, 0xFF0000);
	TargetPixel("target 0.25: right of the image (322,100)", target, 322, 100, 0x000000);
	TargetPixel("target 0.25: inside, just before bottom edge (100,178)", target, 100, 178, 0xFF0000);
	TargetPixel("target 0.25: below the image (100,182)", target, 100, 182, 0x000000);
	TargetPixel("target 0.25: far corner (390,290)", target, 390, 290, 0x000000);

	// 同じウインドウで拡大率だけ変える：0.5 倍( 640x360 )なら、ウインドウ( 400x300 )の全体に写る
	AddInt("SetScreenFlipTargetWindow( same window, 0.5 )", SetScreenFlipTargetWindow(target, 0.5, 0.5), 0);
	TargetFlip(6);
	TargetPixel("target 0.5: far corner (390,290)", target, 390, 290, 0xFF0000);

	// 解除して、メインウインドウに戻す
	AddInt("SetScreenFlipTargetWindow( NULL, release )", SetScreenFlipTargetWindow(nullptr), 0);
	AddInt("ScreenFlip( after release )", ScreenFlip(), 0);
	DestroyWindow(target);
	ClearDrawScreen();
}

// ---- 今回の修正の確認：文字コードの既定値、ウインドウモードでのニアレスト拡縮、Ogg Vorbis ----

// 文字列の引数の既定の文字コード( Windows は、本家と同じく GetOEMCP で決める。日本語環境は Shift-JIS )
static void CheckCharCodeDefault()
{
	int expected = DX_CHARCODEFORMAT_SHIFTJIS;
	switch (GetOEMCP())
	{
	case DX_CHARCODEFORMAT_UHC:             expected = DX_CHARCODEFORMAT_UHC; break;
	case DX_CHARCODEFORMAT_BIG5:            expected = DX_CHARCODEFORMAT_BIG5; break;
	case DX_CHARCODEFORMAT_GB2312:          expected = DX_CHARCODEFORMAT_GB2312; break;
	case DX_CHARCODEFORMAT_WINDOWS_1252:    expected = DX_CHARCODEFORMAT_WINDOWS_1252; break;
	default: break;
	}
	const int before = GetUseCharCodeFormat();
	AddInt("charcode: default format( GetOEMCP )", before, expected);

	// Shift-JIS の「あ」( 2 バイト )が、1 文字として描かれる( UTF-8 の「あ」と同じ幅 )。UTF-8 で読まれると、壊れて '?' になる
	if (before == DX_CHARCODEFORMAT_SHIFTJIS)
	{
		const int sjis = GetDrawStringWidth("\x82\xA0", 2);
		SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
		const int utf8 = GetDrawStringWidth("\xE3\x81\x82", 3);
		SetUseCharCodeFormat(before);
		AddInt("charcode: Shift-JIS string width > 0", sjis > 0 ? 1 : 0, 1);
		AddInt("charcode: Shift-JIS hiragana width == UTF-8 hiragana width", sjis == utf8 ? 1 : 0, 1);
	}
}

// 裏画面をウインドウに写すときの補間( SetFullScreenScalingMode は、ウインドウモードでも効く )
//   画面の左端に、幅 1 画素の赤と青の縦線を描く。転送先ウインドウに 2 倍で写して、境目の画素を読む
//   最近点：( 1,100 ) は赤、( 2,100 ) は青。バイリニア：( 1,100 ) は、赤と青が混ざる
static void NearestFlip(int frames)
{
	for (int i = 0; i < frames; i++)
	{
		ProcessMessage();
		ClearDrawScreen();
		DrawBox(0, 0, 1, 720, GetColor(255, 0, 0), TRUE);
		DrawBox(1, 0, 2, 720, GetColor(0, 0, 255), TRUE);
		ScreenFlip();
		Sleep(30);
	}
}

static void CheckNearestScaling()
{
	SetDrawScreen(DX_SCREEN_BACK);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);

	HWND target = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"nearest target", WS_POPUP | WS_VISIBLE, 40, 40, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	AddInt("nearest: target window created", target != nullptr ? 1 : 0, 1);
	if (target == nullptr) return;
	AddInt("nearest: SetScreenFlipTargetWindow( 2.0 )", SetScreenFlipTargetWindow(target, 2.0, 2.0), 0);

	AddInt("nearest: SetFullScreenScalingMode( NEAREST )", SetFullScreenScalingMode(DX_FSSCALINGMODE_NEAREST, FALSE), 0);
	NearestFlip(6);
	TargetPixel("nearest: (1,100) is red", target, 1, 100, 0xFF0000);
	TargetPixel("nearest: (2,100) is blue", target, 2, 100, 0x0000FF);
	TargetPixel("nearest: (5,100) is black", target, 5, 100, 0x000000);

	AddInt("nearest: SetFullScreenScalingMode( BILINEAR )", SetFullScreenScalingMode(DX_FSSCALINGMODE_BILINEAR, FALSE), 0);
	NearestFlip(6);
	const unsigned int blended = ScreenPixelOf(target, 1, 100);
	printf("add: %-60s = %06X\n", "bilinear: (1,100) color", blended);
	AddInt("bilinear: (1,100) is blended( not pure red, not pure blue )", (blended != 0xFF0000 && blended != 0x0000FF) ? 1 : 0, 1);

	SetScreenFlipTargetWindow(nullptr);
	ScreenFlip();
	DestroyWindow(target);
	ClearDrawScreen();
}

// 転送先ウインドウを、毎フレーム切り替える( 2 つのウインドウに交互に写す )
//   転送先のスワップチェーンは、ウインドウごとに 1 回だけ作って使い回す( 本家と同じ )。切り替えても、写した内容が混ざらない
static void ColorFlip(HWND target, int r, int g, int b)
{
	SetScreenFlipTargetWindow(target, 0.5, 0.5);
	ProcessMessage();
	ClearDrawScreen();
	DrawBox(0, 0, 1280, 720, GetColor(r, g, b), TRUE);
	ScreenFlip();
}

static void CheckTargetSwitch()
{
	SetDrawScreen(DX_SCREEN_BACK);
	SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
	SetDrawBright(255, 255, 255);

	HWND a = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"switch A", WS_POPUP | WS_VISIBLE, 40, 40, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	HWND b = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"switch B", WS_POPUP | WS_VISIBLE, 460, 40, 400, 300, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
	AddInt("switch: windows created", (a != nullptr && b != nullptr) ? 1 : 0, 1);
	if (a == nullptr || b == nullptr)
	{
		if (a != nullptr) DestroyWindow(a);
		if (b != nullptr) DestroyWindow(b);
		return;
	}

	for (int i = 0; i < 4; i++)
	{
		ColorFlip(a, 255, 0, 0);
		ColorFlip(b, 0, 0, 255);
	}
	Sleep(60);
	TargetPixel("switch: window A keeps red", a, 200, 150, 0xFF0000);
	TargetPixel("switch: window B keeps blue", b, 200, 150, 0x0000FF);

	ColorFlip(a, 0, 255, 0);
	Sleep(60);
	TargetPixel("switch: window A updated to green", a, 200, 150, 0x00FF00);
	TargetPixel("switch: window B is unchanged( blue )", b, 200, 150, 0x0000FF);

	// 毎フレーム 2 回切り替える速さ( 参考値。判定はしない )
	const int vsync = GetWaitVSyncFlag();
	SetWaitVSyncFlag(FALSE);
	const int start = GetNowCount();
	for (int i = 0; i < 60; i++)
	{
		ColorFlip(a, 255, 0, 0);
		ColorFlip(b, 0, 0, 255);
	}
	const int elapsed = GetNowCount() - start;
	SetWaitVSyncFlag(vsync);
	printf("add: %-60s = %d ms\n", "switch: 60 round trips( 120 flips )", elapsed);

	SetScreenFlipTargetWindow(nullptr);
	ScreenFlip();
	DestroyWindow(a);
	DestroyWindow(b);
	ClearDrawScreen();
}

// Ogg Vorbis( 22050Hz、モノラル、11025 サンプル = 500ms の 440Hz のサイン波 )
static const unsigned char TestOggData[] =
{
	0x4F, 0x67, 0x67, 0x53, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xDF, 0xD2, 0x26, 0x26, 0x00, 0x00, 0x00, 0x00, 0x2A, 0x4E, 0xC4, 0x4F, 0x01, 0x1E, 0x01, 0x76, 0x6F, 0x72,
	0x62, 0x69, 0x73, 0x00, 0x00, 0x00, 0x00, 0x01, 0x22, 0x56, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1E, 0x9D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA9, 0x01, 0x4F, 0x67, 0x67, 0x53, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xDF, 0xD2, 0x26, 0x26, 0x01, 0x00, 0x00, 0x00, 0x91, 0x11, 0x94, 0x94, 0x0E, 0x40, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xC5, 0x03, 0x76, 0x6F, 0x72, 0x62, 0x69, 0x73, 0x0D, 0x00, 0x00, 0x00, 0x4C, 0x61, 0x76, 0x66, 0x36, 0x30, 0x2E, 0x31, 0x36, 0x2E, 0x31, 0x30, 0x30, 0x01, 0x00, 0x00, 0x00, 0x1F,
	0x00, 0x00, 0x00, 0x65, 0x6E, 0x63, 0x6F, 0x64, 0x65, 0x72, 0x3D, 0x4C, 0x61, 0x76, 0x63, 0x36, 0x30, 0x2E, 0x33, 0x31, 0x2E, 0x31, 0x30, 0x32, 0x20, 0x6C, 0x69, 0x62, 0x76, 0x6F, 0x72, 0x62,
	0x69, 0x73, 0x01, 0x05, 0x76, 0x6F, 0x72, 0x62, 0x69, 0x73, 0x22, 0x42, 0x43, 0x56, 0x01, 0x00, 0x40, 0x00, 0x00, 0x18, 0x42, 0x10, 0x2A, 0x05, 0xAD, 0x63, 0x8E, 0x3A, 0xC8, 0x15, 0x21, 0x8C,
	0x19, 0xA2, 0xA0, 0x42, 0xCA, 0x29, 0xC7, 0x1D, 0x42, 0xD0, 0x21, 0xA3, 0x24, 0x43, 0x88, 0x3A, 0xC6, 0x35, 0xC7, 0x18, 0x63, 0x47, 0xB9, 0x64, 0x8A, 0x42, 0xC9, 0x81, 0xD0, 0x90, 0x55, 0x00,
	0x00, 0x40, 0x00, 0x00, 0xA4, 0x1C, 0x57, 0x50, 0x72, 0x49, 0x2D, 0xE7, 0x9C, 0x73, 0xA3, 0x18, 0x57, 0xCC, 0x71, 0xE8, 0x20, 0xE7, 0x9C, 0x73, 0xE5, 0x20, 0x67, 0xCC, 0x71, 0x09, 0x25, 0xE7,
	0x9C, 0x73, 0x8E, 0x39, 0xE7, 0x92, 0x72, 0x8E, 0x31, 0xE7, 0x9C, 0x73, 0xA3, 0x18, 0x57, 0x0E, 0x72, 0x29, 0x2D, 0xE7, 0x9C, 0x73, 0x81, 0x14, 0x47, 0x8A, 0x71, 0xA7, 0x18, 0xE7, 0x9C, 0x73,
	0xA4, 0x1C, 0x47, 0x8A, 0x71, 0xA8, 0x18, 0xE7, 0x9C, 0x73, 0x6D, 0x31, 0xB7, 0x92, 0x72, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0xE6, 0x20, 0x87, 0x52, 0x72, 0xAE, 0x35, 0xE7, 0x9C, 0x73, 0xA4, 0x18,
	0x67, 0x0E, 0x72, 0x0B, 0x25, 0xE7, 0x9C, 0x73, 0xC6, 0x20, 0x67, 0xCC, 0x71, 0xEB, 0x20, 0xE7, 0x9C, 0x73, 0x8C, 0x35, 0xB7, 0xD4, 0x72, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x9C,
	0x73, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0x8C, 0x31, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0x6E, 0x31, 0xE7, 0x16, 0x73, 0xAE, 0x39, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x1C, 0x73, 0xCE,
	0x39, 0xE7, 0x9C, 0x73, 0x20, 0x34, 0x64, 0x15, 0x00, 0x90, 0x00, 0x00, 0xA0, 0xA1, 0x28, 0x8A, 0xE2, 0x28, 0x0E, 0x10, 0x1A, 0xB2, 0x0A, 0x00, 0xC8, 0x00, 0x00, 0x10, 0x40, 0x71, 0x14, 0x47,
	0x91, 0x14, 0x4B, 0xB1, 0x1C, 0xCB, 0xD1, 0x24, 0x0D, 0x08, 0x0D, 0x59, 0x05, 0x00, 0x00, 0x01, 0x00, 0x08, 0x00, 0x00, 0xA0, 0x48, 0x86, 0xA4, 0x48, 0x8A, 0xA5, 0x58, 0x8E, 0x66, 0x69, 0x9E,
	0x26, 0x7A, 0xA2, 0x28, 0x9A, 0xA2, 0x2A, 0xAB, 0xB2, 0x69, 0xCA, 0xB2, 0x2C, 0xCB, 0xB2, 0xEB, 0xBA, 0x2E, 0x10, 0x1A, 0xB2, 0x0A, 0x00, 0x48, 0x00, 0x00, 0x50, 0x51, 0x14, 0xC5, 0x70, 0x14,
	0x07, 0x08, 0x0D, 0x59, 0x05, 0x00, 0x64, 0x00, 0x00, 0x08, 0x60, 0x28, 0x8A, 0xA3, 0x38, 0x8E, 0xE4, 0x58, 0x92, 0xA5, 0x59, 0x9E, 0x07, 0x84, 0x86, 0xAC, 0x02, 0x00, 0x80, 0x00, 0x00, 0x04,
	0x00, 0x00, 0x50, 0x0C, 0x47, 0xB1, 0x14, 0x4D, 0xF1, 0x24, 0xCF, 0xF2, 0x3C, 0xCF, 0xF3, 0x3C, 0xCF, 0xF3, 0x3C, 0xCF, 0xF3, 0x3C, 0xCF, 0xF3, 0x3C, 0xCF, 0xF3, 0x3C, 0xCF, 0xF3, 0x3C, 0x0D,
	0x08, 0x0D, 0x59, 0x05, 0x00, 0x20, 0x00, 0x00, 0x00, 0x82, 0x28, 0x64, 0x18, 0x03, 0x42, 0x43, 0x56, 0x01, 0x00, 0x40, 0x00, 0x00, 0x08, 0x21, 0x1A, 0x19, 0x43, 0x9D, 0x52, 0x12, 0x5C, 0x0A,
	0x16, 0x42, 0x1C, 0x11, 0x43, 0x1D, 0x42, 0xCE, 0x43, 0xA9, 0xA5, 0x83, 0xE0, 0x29, 0x85, 0x25, 0x63, 0xD2, 0x53, 0xAC, 0x41, 0x08, 0x21, 0x7C, 0xEF, 0x3D, 0xF7, 0xDE, 0x7B, 0xEF, 0x81, 0xD0,
	0x90, 0x55, 0x00, 0x00, 0x10, 0x00, 0x00, 0x61, 0x14, 0x38, 0x88, 0x81, 0xC7, 0x24, 0x08, 0x21, 0x84, 0x62, 0x14, 0x27, 0x44, 0x71, 0xA6, 0x20, 0x08, 0x21, 0x84, 0xE5, 0x24, 0x58, 0xCA, 0x79,
	0xE8, 0x24, 0x08, 0xDD, 0x83, 0x10, 0x42, 0xB8, 0x9C, 0x7B, 0xCB, 0xB9, 0xF7, 0xDE, 0x7B, 0x20, 0x34, 0x64, 0x15, 0x00, 0x00, 0x08, 0x00, 0xC0, 0x20, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10,
	0x42, 0x08, 0x29, 0xA4, 0x94, 0x52, 0x48, 0x29, 0xA6, 0x98, 0x62, 0x8A, 0x29, 0xC7, 0x1C, 0x73, 0xCC, 0x31, 0xC7, 0x20, 0x83, 0x0C, 0x32, 0xE8, 0xA0, 0x93, 0x4E, 0x3A, 0xC9, 0xA4, 0x92, 0x4E,
	0x3A, 0xCA, 0x24, 0xA3, 0x8E, 0x52, 0x6B, 0x29, 0xB5, 0x14, 0x53, 0x4C, 0xB1, 0xE5, 0x16, 0x63, 0xAD, 0xB5, 0xD6, 0x9C, 0x73, 0xAF, 0x41, 0x29, 0x63, 0x8C, 0x31, 0xC6, 0x18, 0x63, 0x8C, 0x31,
	0xC6, 0x18, 0x63, 0x8C, 0x31, 0xC6, 0x18, 0x23, 0x08, 0x0D, 0x59, 0x05, 0x00, 0x80, 0x00, 0x00, 0x10, 0x06, 0x19, 0x64, 0x90, 0x41, 0x08, 0x21, 0x84, 0x14, 0x52, 0x48, 0x29, 0xA6, 0x98, 0x72,
	0xCC, 0x31, 0xC7, 0x1C, 0x03, 0x42, 0x43, 0x56, 0x01, 0x00, 0x80, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x1C, 0x45, 0x52, 0x24, 0x47, 0x72, 0x24, 0x47, 0x92, 0x24, 0xC9, 0x92, 0x2C, 0x49, 0x93,
	0x3C, 0xCB, 0xB3, 0x3C, 0xCB, 0xB3, 0x3C, 0x4D, 0xD4, 0x44, 0x4D, 0x15, 0x55, 0xD5, 0x55, 0x6D, 0xD7, 0xF6, 0x6D, 0x5F, 0xF6, 0x6D, 0xDF, 0xD5, 0x65, 0xDF, 0xF6, 0x65, 0xDB, 0xD5, 0x65, 0x5D,
	0x96, 0x65, 0xDD, 0xB5, 0x6D, 0x5D, 0xD6, 0x5D, 0x5D, 0xD7, 0x75, 0x5D, 0xD7, 0x75, 0x5D, 0xD7, 0x75, 0x5D, 0xD7, 0x75, 0x5D, 0xD7, 0x75, 0x5D, 0xD7, 0x81, 0xD0, 0x90, 0x55, 0x00, 0x80, 0x04,
	0x00, 0x80, 0x8E, 0xE4, 0x38, 0x8E, 0xE4, 0x38, 0x8E, 0xE4, 0x48, 0x8E, 0xA4, 0x48, 0x0A, 0x10, 0x1A, 0xB2, 0x0A, 0x00, 0x90, 0x01, 0x00, 0x10, 0x00, 0x80, 0xA3, 0x38, 0x8A, 0xE3, 0x48, 0x8E,
	0xE4, 0x58, 0x8E, 0x25, 0x59, 0x92, 0x26, 0x69, 0x96, 0x67, 0x79, 0x96, 0xA7, 0x79, 0x9A, 0xA8, 0x89, 0x1E, 0x10, 0x1A, 0xB2, 0x0A, 0x00, 0x00, 0x04, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x80, 0xA2, 0x28, 0x8A, 0xA3, 0x38, 0x8E, 0x24, 0x59, 0x96, 0xA6, 0x69, 0x9E, 0xA7, 0x7A, 0xA2, 0x28, 0x9A, 0xAA, 0xAA, 0x8A, 0xA6, 0xA9, 0xAA, 0xAA, 0x6A, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69,
	0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x9A, 0xA6, 0x69, 0x02, 0xA1, 0x21, 0xAB, 0x00,
	0x00, 0x09, 0x00, 0x00, 0x1D, 0xC7, 0x71, 0x1C, 0x47, 0x71, 0x1C, 0xC7, 0x71, 0x24, 0x47, 0x92, 0x24, 0x20, 0x34, 0x64, 0x15, 0x00, 0x20, 0x03, 0x00, 0x20, 0x00, 0x00, 0x43, 0x51, 0x1C, 0x45,
	0x72, 0x2C, 0xC7, 0x92, 0x34, 0x4B, 0xB3, 0x3C, 0xCB, 0xD3, 0x44, 0xCF, 0xF4, 0x5C, 0x51, 0x36, 0x75, 0x53, 0x57, 0x6D, 0x20, 0x34, 0x64, 0x15, 0x00, 0x00, 0x08, 0x00, 0x20, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0xC7, 0x73, 0x3C, 0xC7, 0x73, 0x3C, 0xC9, 0x93, 0x3C, 0xCB, 0x73, 0x3C, 0xC7, 0x93, 0x3C, 0x49, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3,
	0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0xD3, 0x34, 0x4D, 0x03, 0x42, 0x43,
	0x56, 0x02, 0x00, 0x64, 0x00, 0x00, 0x10, 0x93, 0x90, 0x4A, 0x4E, 0xB1, 0x57, 0x46, 0x29, 0xC6, 0x24, 0xB4, 0x5E, 0x2A, 0xA4, 0x14, 0x93, 0xD4, 0x7B, 0xA8, 0x98, 0x62, 0x4C, 0x3A, 0xED, 0xA9,
	0x42, 0x06, 0x29, 0x07, 0xB9, 0x87, 0x4A, 0x21, 0xA5, 0xA0, 0xD3, 0xDE, 0x32, 0xA5, 0x90, 0x52, 0x0C, 0x7B, 0xA7, 0x98, 0x42, 0xC8, 0x18, 0xEA, 0xA1, 0x83, 0x90, 0x31, 0x85, 0xB0, 0xD7, 0xDA,
	0x73, 0xCF, 0xBD, 0xF7, 0x1E, 0x08, 0x0D, 0x59, 0x11, 0x00, 0x44, 0x01, 0x00, 0x00, 0xC6, 0x20, 0xC6, 0x10, 0x63, 0xC8, 0x31, 0x26, 0x25, 0x83, 0x12, 0x31, 0xC7, 0x24, 0x64, 0x52, 0x22, 0xE7,
	0x9C, 0x94, 0x4E, 0x4A, 0x26, 0xA5, 0xA4, 0x56, 0x5A, 0xCC, 0xA4, 0x84, 0x98, 0x4A, 0x8B, 0x91, 0x73, 0x4E, 0x4A, 0x27, 0x25, 0x93, 0x52, 0x5A, 0x0B, 0xA9, 0x65, 0x92, 0x4A, 0x6B, 0x25, 0xA6,
	0x02, 0x00, 0x00, 0x02, 0x1C, 0x00, 0x00, 0x02, 0x2C, 0x84, 0x42, 0x43, 0x56, 0x04, 0x00, 0x51, 0x00, 0x00, 0x88, 0x31, 0x48, 0x29, 0xA4, 0x14, 0x52, 0x4A, 0x31, 0xA7, 0x98, 0x43, 0x4A, 0x29,
	0xC7, 0x94, 0x63, 0x48, 0x29, 0xE5, 0x9C, 0x72, 0x4E, 0x39, 0xC7, 0x98, 0x74, 0x10, 0x2A, 0xE7, 0x18, 0x74, 0x0E, 0x4A, 0xA4, 0x94, 0x72, 0x8E, 0x39, 0xA7, 0x9C, 0x73, 0x12, 0x32, 0x07, 0x95,
	0x73, 0x0E, 0x42, 0x26, 0x9D, 0x00, 0x00, 0x80, 0x00, 0x07, 0x00, 0x80, 0x00, 0x0B, 0xA1, 0xD0, 0x90, 0x15, 0x01, 0x40, 0x9C, 0x00, 0x00, 0x80, 0x90, 0x73, 0x8A, 0x31, 0x08, 0x11, 0x63, 0x10,
	0x42, 0x09, 0x29, 0x85, 0x50, 0x52, 0xAA, 0x9C, 0x93, 0xD2, 0x41, 0x49, 0xA9, 0x83, 0x92, 0x52, 0x49, 0xA9, 0xC5, 0x92, 0x52, 0x8C, 0x95, 0x73, 0x52, 0x3A, 0x09, 0x29, 0x75, 0x12, 0x52, 0x2A,
	0x29, 0xC5, 0x58, 0x52, 0x8A, 0x2D, 0xA4, 0x54, 0x63, 0x69, 0x2D, 0xD7, 0xD2, 0x52, 0x8D, 0x2D, 0xC6, 0x9C, 0x5B, 0x8C, 0xBD, 0x86, 0x94, 0x62, 0x2D, 0xA9, 0xD5, 0x5A, 0x5A, 0xAB, 0xB9, 0xC5,
	0x58, 0x73, 0x8B, 0x35, 0xF7, 0xC8, 0x39, 0x4A, 0x9D, 0x94, 0xD6, 0x3A, 0x29, 0xAD, 0xA5, 0xD6, 0x6A, 0x4D, 0xAD, 0xD5, 0xDA, 0x49, 0x69, 0x2D, 0xA4, 0xD6, 0x62, 0x69, 0x2D, 0xC6, 0xD6, 0x62,
	0xCD, 0x29, 0xC6, 0x9C, 0x33, 0x29, 0xAD, 0x85, 0x96, 0x62, 0x2B, 0xA9, 0xC5, 0xD8, 0x62, 0xCB, 0x35, 0xB5, 0x98, 0x73, 0x69, 0x2D, 0xD7, 0x14, 0x63, 0xCF, 0x29, 0xC6, 0x9E, 0x6B, 0xAC, 0xB9,
	0xC7, 0x9C, 0x83, 0x30, 0xAD, 0xD5, 0x9C, 0x5A, 0xCB, 0x39, 0xC5, 0x98, 0x7B, 0xCC, 0xB1, 0xE7, 0x98, 0x73, 0x0F, 0x92, 0x73, 0x94, 0x3A, 0x29, 0xAD, 0x75, 0x52, 0x5A, 0x4B, 0xAD, 0xD5, 0x9A,
	0x5A, 0xAB, 0x35, 0x93, 0xD2, 0x5A, 0x69, 0xAD, 0xC6, 0x90, 0x5A, 0x8B, 0x2D, 0xC6, 0x9C, 0x5B, 0x8B, 0x31, 0x67, 0x52, 0x5A, 0x2C, 0xA9, 0xC5, 0x58, 0x5A, 0x8A, 0x31, 0xC5, 0x98, 0x73, 0x8B,
	0x2D, 0xD7, 0xD0, 0x5A, 0xAE, 0x29, 0xC6, 0x9C, 0x53, 0x8B, 0x39, 0xC7, 0x5A, 0x83, 0x92, 0xB1, 0xF6, 0x5E, 0x5A, 0xAB, 0x39, 0xC5, 0x98, 0x7B, 0x8A, 0xAD, 0xE7, 0x98, 0x73, 0x30, 0x36, 0xC7,
	0x9E, 0x3B, 0x4A, 0xB9, 0x96, 0xD6, 0x7A, 0x2E, 0xAD, 0xF5, 0x5E, 0x73, 0x2E, 0x42, 0xD6, 0xDC, 0x8B, 0x68, 0x2D, 0xE7, 0xD4, 0x6A, 0x0F, 0x2A, 0xC6, 0x9E, 0x73, 0xCE, 0xC1, 0xD8, 0xDC, 0x83,
	0x10, 0xAD, 0xE5, 0x9C, 0x6A, 0xEC, 0x3D, 0xC5, 0xD8, 0x7B, 0xEE, 0x39, 0x18, 0xDB, 0x73, 0xF0, 0xAD, 0xD6, 0xE0, 0x5B, 0xCD, 0x45, 0xC8, 0x9C, 0x83, 0xD0, 0xB9, 0xF8, 0xA6, 0x7B, 0x30, 0x46,
	0xD5, 0xDA, 0x83, 0xCC, 0xB5, 0x08, 0x99, 0x73, 0x10, 0x3A, 0xE8, 0x22, 0x74, 0xF0, 0xC9, 0x78, 0x94, 0x6A, 0x2E, 0xAD, 0xE5, 0x5C, 0x5A, 0xEB, 0x3D, 0xD6, 0x1A, 0x7C, 0xCD, 0x39, 0x08, 0xD1,
	0x5A, 0xEE, 0x29, 0xC6, 0xDE, 0x53, 0x8B, 0xBD, 0xD7, 0x9E, 0x9B, 0xB0, 0xBD, 0x07, 0x21, 0x5A, 0xCB, 0x3D, 0xC5, 0xD8, 0x83, 0x8A, 0x31, 0xF8, 0x9A, 0x73, 0x30, 0x3A, 0xE7, 0x62, 0x54, 0xAD,
	0xC1, 0xC7, 0x9C, 0x83, 0x90, 0xB5, 0x16, 0xA1, 0x7B, 0x2F, 0x4A, 0xE7, 0x20, 0x94, 0xAA, 0xB5, 0x07, 0x99, 0x6B, 0x50, 0x32, 0xD7, 0x22, 0x74, 0xF0, 0xC5, 0xE8, 0xA0, 0x8B, 0x2F, 0x00, 0x00,
	0x60, 0xC0, 0x01, 0x00, 0x20, 0xC0, 0x84, 0x32, 0x50, 0x68, 0xC8, 0x8A, 0x00, 0x20, 0x4E, 0x00, 0x80, 0x41, 0xC8, 0x39, 0xA5, 0x18, 0x84, 0x4A, 0x29, 0x08, 0xA1, 0x84, 0x94, 0x42, 0x28, 0x29,
	0x55, 0x8C, 0x49, 0xC8, 0x98, 0x83, 0x92, 0x31, 0x27, 0xA5, 0x94, 0x52, 0x5A, 0x08, 0x25, 0xB5, 0x8A, 0x31, 0x08, 0x99, 0x63, 0x52, 0x32, 0xC7, 0xA4, 0x84, 0x12, 0x5A, 0x2A, 0x25, 0xB4, 0x12,
	0x4A, 0x69, 0xA9, 0x94, 0xD2, 0x5A, 0x28, 0xA5, 0xB5, 0x96, 0x5A, 0x8C, 0x29, 0xB5, 0x16, 0x43, 0x29, 0xA9, 0x85, 0x52, 0x5A, 0x2B, 0xA5, 0xB4, 0x96, 0x5A, 0xAA, 0x31, 0xB5, 0x56, 0x63, 0xC4,
	0x98, 0x94, 0xCC, 0x39, 0x29, 0x99, 0x63, 0x52, 0x4A, 0x29, 0xAD, 0x95, 0x52, 0x5A, 0xAB, 0x1C, 0x93, 0x92, 0x31, 0x28, 0xA9, 0x83, 0x90, 0x4A, 0x29, 0x29, 0xC5, 0x52, 0x52, 0x8B, 0x95, 0x73,
	0x52, 0x32, 0xE8, 0xA8, 0x74, 0x10, 0x4A, 0x2A, 0xA9, 0xC4, 0x54, 0x52, 0x69, 0xAD, 0xA4, 0xD2, 0x52, 0x29, 0xA5, 0xC5, 0x92, 0x52, 0x6C, 0x29, 0xC5, 0x54, 0x5B, 0x8B, 0xB5, 0x86, 0x52, 0x5A,
	0x2C, 0xA9, 0xC4, 0x56, 0x52, 0x6A, 0x31, 0xB5, 0x54, 0x5B, 0x8B, 0x31, 0xD7, 0x88, 0x31, 0x29, 0x19, 0x73, 0x52, 0x32, 0xE7, 0xA4, 0x94, 0x52, 0x52, 0x2B, 0xA5, 0xB4, 0x96, 0x39, 0x27, 0xA5,
	0x83, 0x8E, 0x4A, 0xE6, 0xA0, 0xA4, 0x92, 0x52, 0x6B, 0xA5, 0xA4, 0x14, 0x33, 0xE6, 0xA4, 0x74, 0x0E, 0x4A, 0xCA, 0x20, 0xA3, 0x52, 0x52, 0x8A, 0x2D, 0xA5, 0x12, 0x53, 0x28, 0xA5, 0xB5, 0x92,
	0x52, 0x6C, 0xA5, 0xA4, 0xD6, 0x5A, 0x8C, 0xB5, 0xA6, 0xD4, 0x5A, 0x2D, 0x25, 0xB5, 0x56, 0x52, 0x6A, 0xB1, 0x94, 0x12, 0x5B, 0x8B, 0x31, 0xD7, 0x16, 0x4B, 0x4D, 0x9D, 0x94, 0xD6, 0x4A, 0x2A,
	0x31, 0x86, 0x52, 0x5A, 0x6B, 0x31, 0xE6, 0x9A, 0x5A, 0x8B, 0x31, 0x94, 0x12, 0x5B, 0x29, 0x29, 0xC6, 0x92, 0x4A, 0x6C, 0xAD, 0xC5, 0x9A, 0x5B, 0x6C, 0x39, 0x86, 0x52, 0x5A, 0x2C, 0xA9, 0xC4,
	0x56, 0x4A, 0x6A, 0xB1, 0xD5, 0x96, 0x63, 0x6B, 0xB1, 0xE6, 0xD4, 0x52, 0x8D, 0x29, 0xB5, 0x9A, 0x5B, 0x6C, 0xB9, 0xC6, 0x94, 0x53, 0x8F, 0xB5, 0xF6, 0x9C, 0x5A, 0xAB, 0x35, 0xB5, 0x54, 0x63,
	0x6B, 0xB1, 0xE6, 0x58, 0x5B, 0x6F, 0xB5, 0xD6, 0x9C, 0x3B, 0x29, 0xAD, 0x85, 0x52, 0x5A, 0x2B, 0x25, 0xC5, 0x98, 0x5A, 0x8B, 0xB1, 0xC5, 0x58, 0x73, 0x28, 0x25, 0xB6, 0x92, 0x52, 0x6C, 0xA5,
	0xA4, 0x18, 0x5B, 0x6C, 0xB9, 0xB6, 0x16, 0x63, 0x0F, 0xA1, 0xB4, 0x58, 0x4A, 0x6A, 0xB1, 0xA4, 0x12, 0x63, 0x6B, 0x31, 0xE6, 0x18, 0x5B, 0x8E, 0xA9, 0xB5, 0x5A, 0x5B, 0x6C, 0xB9, 0xA6, 0xD4,
	0x62, 0xAD, 0xB5, 0xF6, 0x1C, 0x5B, 0x6E, 0x3D, 0xA5, 0x16, 0x6B, 0x8B, 0xB1, 0xE6, 0xD2, 0x52, 0x8D, 0x35, 0xD7, 0xDE, 0x63, 0x4D, 0x39, 0x15, 0x00, 0x00, 0x30, 0xE0, 0x00, 0x00, 0x10, 0x60,
	0x42, 0x19, 0x28, 0x34, 0x64, 0x25, 0x00, 0x10, 0x05, 0x00, 0x00, 0x18, 0xC3, 0x18, 0x63, 0x10, 0x1A, 0xA5, 0x9C, 0x73, 0x4E, 0x4A, 0x83, 0x94, 0x73, 0xCE, 0x49, 0xC9, 0x9C, 0x83, 0x10, 0x42,
	0x4A, 0x99, 0x73, 0x10, 0x42, 0x48, 0x29, 0x73, 0x4E, 0x42, 0x4A, 0x2D, 0x65, 0xCE, 0x41, 0x48, 0xA9, 0xB5, 0x50, 0x4A, 0x4A, 0xAD, 0xC5, 0x16, 0x4A, 0x49, 0xA9, 0xB5, 0x16, 0x0B, 0x00, 0x00,
	0x28, 0x70, 0x00, 0x00, 0x08, 0xB0, 0x41, 0x53, 0x62, 0x71, 0x80, 0x42, 0x43, 0x56, 0x02, 0x00, 0x51, 0x00, 0x00, 0x88, 0x31, 0x4A, 0x31, 0x06, 0xA1, 0x31, 0x46, 0x29, 0xE7, 0x20, 0x34, 0xC6,
	0x28, 0xC5, 0x18, 0x84, 0x4A, 0x29, 0xC6, 0x9C, 0x93, 0x50, 0x29, 0xC5, 0x98, 0x73, 0x50, 0x32, 0xC7, 0x9C, 0x83, 0x50, 0x4A, 0xE6, 0x9C, 0x73, 0x10, 0x4A, 0x09, 0x21, 0x94, 0x52, 0x4A, 0x4A,
	0x21, 0x84, 0x52, 0x4A, 0x49, 0xA9, 0x00, 0x00, 0x80, 0x02, 0x07, 0x00, 0x80, 0x00, 0x1B, 0x34, 0x25, 0x16, 0x07, 0x28, 0x34, 0x64, 0x45, 0x00, 0x10, 0x05, 0x00, 0x00, 0x18, 0x63, 0x9C, 0x33,
	0xCE, 0x21, 0x0A, 0x9D, 0xA5, 0xCE, 0x52, 0x24, 0xA9, 0xA3, 0xD6, 0x51, 0x6B, 0x28, 0xA5, 0x1A, 0x4B, 0x8C, 0x9D, 0xC6, 0x56, 0x7B, 0xEB, 0xB9, 0xD3, 0x1A, 0x7B, 0x6D, 0xB9, 0x37, 0x94, 0x4A,
	0x8D, 0xA9, 0xD6, 0x8E, 0x6B, 0xCB, 0xB9, 0xD5, 0xDE, 0x69, 0x4D, 0x3D, 0xB7, 0x1C, 0x0B, 0x00, 0x00, 0x3B, 0x70, 0x00, 0x00, 0x3B, 0xB0, 0x10, 0x0A, 0x0D, 0x59, 0x09, 0x00, 0xE4, 0x01, 0x00,
	0x10, 0xC6, 0x28, 0xC5, 0x98, 0x73, 0xCE, 0x19, 0x85, 0x18, 0x73, 0xCE, 0x39, 0xE7, 0x0C, 0x52, 0x8C, 0x39, 0xE7, 0x9C, 0x73, 0x8A, 0x31, 0xE7, 0x9C, 0x83, 0x10, 0x42, 0xC5, 0x98, 0x73, 0xCE,
	0x41, 0x08, 0x21, 0x73, 0xCE, 0x39, 0x08, 0xA1, 0x84, 0x92, 0x39, 0xE7, 0x1C, 0x84, 0x10, 0x4A, 0xE8, 0x9C, 0x83, 0x50, 0x4A, 0x29, 0xA5, 0x74, 0xCE, 0x41, 0x08, 0xA1, 0x94, 0x52, 0x3A, 0xE7,
	0x20, 0x84, 0x52, 0x4A, 0x29, 0x9D, 0x73, 0x10, 0x4A, 0x29, 0xA5, 0x94, 0x02, 0x00, 0x80, 0x0A, 0x1C, 0x00, 0x00, 0x02, 0x6C, 0x14, 0xD9, 0x9C, 0x60, 0x24, 0xA8, 0xD0, 0x90, 0x95, 0x00, 0x40,
	0x1E, 0x00, 0x00, 0x60, 0x0C, 0x42, 0xCE, 0x49, 0x69, 0xAD, 0x61, 0xCC, 0x39, 0x08, 0x2D, 0xD5, 0xD8, 0x30, 0xC6, 0x1C, 0x94, 0x94, 0x62, 0x8B, 0x9C, 0x83, 0x90, 0x52, 0x8B, 0xB9, 0x46, 0xCC,
	0x41, 0x48, 0x29, 0xC6, 0xA0, 0x3B, 0x28, 0x29, 0xB5, 0x18, 0x6C, 0xF0, 0x9D, 0x84, 0x94, 0x5A, 0x8B, 0x39, 0x07, 0x93, 0x52, 0x8B, 0x35, 0xE7, 0xDE, 0x83, 0x48, 0xA9, 0xB5, 0x9A, 0x83, 0xCE,
	0x3D, 0xD5, 0x56, 0x73, 0xCF, 0xBD, 0xF7, 0x9C, 0x62, 0xAC, 0x35, 0xE7, 0xDE, 0x73, 0x2F, 0x00, 0x00, 0x77, 0xC1, 0x01, 0x00, 0xEC, 0xC0, 0x46, 0x91, 0xCD, 0x09, 0x46, 0x82, 0x0A, 0x0D, 0x59,
	0x09, 0x00, 0xE4, 0x01, 0x00, 0x10, 0x08, 0x29, 0xC5, 0x98, 0x73, 0xCE, 0x19, 0xA5, 0x18, 0x73, 0xCC, 0x39, 0xE7, 0x8C, 0x52, 0x8C, 0x31, 0xE6, 0x9C, 0x73, 0x8A, 0x31, 0xC6, 0x9C, 0x73, 0xCE,
	0x41, 0xC5, 0x18, 0x63, 0xCE, 0x39, 0x07, 0x21, 0x63, 0xCC, 0x39, 0xE7, 0x20, 0x84, 0x90, 0x31, 0xE6, 0x9C, 0x73, 0x10, 0x42, 0xE8, 0x9C, 0x73, 0x0E, 0x42, 0x08, 0x21, 0x74, 0xCE, 0x39, 0x07,
	0x21, 0x84, 0x10, 0x3A, 0xE7, 0xA0, 0x83, 0x10, 0x42, 0x08, 0x9D, 0x73, 0x10, 0x42, 0x08, 0x21, 0x84, 0x02, 0x00, 0x80, 0x0A, 0x1C, 0x00, 0x00, 0x02, 0x6C, 0x14, 0xD9, 0x9C, 0x60, 0x24, 0xA8,
	0xD0, 0x90, 0x95, 0x00, 0x40, 0x38, 0x00, 0x00, 0x00, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10,
	0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08,
	0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84,
	0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42,
	0xE8, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0xE7, 0x9C, 0x73, 0xCE, 0x39, 0x27, 0x00, 0xC8, 0xB7, 0xC2, 0x01, 0xC0, 0xFF, 0xC1, 0xC6, 0x19, 0x56,
	0x92, 0xCE, 0x0A, 0x47, 0x83, 0x0B, 0x0D, 0x59, 0x09, 0x00, 0x84, 0x03, 0x00, 0x00, 0x0A, 0x41, 0x28, 0xA5, 0x62, 0x10, 0x4A, 0x29, 0x25, 0x92, 0x4E, 0x3A, 0x29, 0x9D, 0x93, 0x50, 0x4A, 0x29,
	0x91, 0x83, 0x52, 0x4A, 0xE9, 0xA4, 0x94, 0x52, 0x4A, 0x09, 0xA5, 0x94, 0x52, 0x4A, 0x08, 0xA5, 0x94, 0x52, 0x4A, 0x08, 0x1D, 0x94, 0x52, 0x42, 0x29, 0xA5, 0x94, 0x52, 0x4A, 0x29, 0xA5, 0x94,
	0x52, 0x4A, 0x29, 0xA5, 0x94, 0x52, 0x3A, 0x29, 0xA5, 0x94, 0x52, 0x4A, 0x29, 0xA5, 0x94, 0xCA, 0x39, 0x29, 0xA5, 0x93, 0x52, 0x4A, 0x29, 0xA5, 0x44, 0xCE, 0x49, 0x29, 0x21, 0x94, 0x52, 0x4A,
	0x29, 0xA5, 0x84, 0x52, 0x4A, 0x29, 0xA5, 0x94, 0x52, 0x4A, 0x29, 0xA5, 0x94, 0x52, 0x4A, 0x29, 0xA5, 0x94, 0x52, 0x4A, 0x29, 0xA5, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21,
	0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x10, 0x42, 0x08, 0x21, 0x84, 0x02, 0x00, 0xB8, 0x1B, 0x1C, 0x00,
	0x20, 0x12, 0x6C, 0x9C, 0x61, 0x25, 0xE9, 0xAC, 0x70, 0x34, 0xB8, 0xD0, 0x90, 0x95, 0x00, 0x40, 0x48, 0x00, 0x00, 0xA0, 0x14, 0x73, 0x8E, 0x4A, 0x08, 0x29, 0x94, 0x90, 0x52, 0xA8, 0x98, 0xA2,
	0x8E, 0x42, 0x29, 0x29, 0xA4, 0x52, 0x4A, 0x0A, 0x11, 0x63, 0xCE, 0x49, 0xEA, 0x1C, 0x85, 0x50, 0x52, 0x28, 0xA9, 0x83, 0xCA, 0x39, 0x08, 0xA5, 0xA4, 0x94, 0x42, 0x2A, 0x21, 0x75, 0xCE, 0x41,
	0x07, 0x25, 0x85, 0x90, 0x52, 0x09, 0x21, 0x95, 0x8E, 0x3A, 0xE8, 0x28, 0x94, 0x50, 0x52, 0x2A, 0x25, 0x94, 0xD2, 0x39, 0x28, 0xA5, 0x84, 0x14, 0x4A, 0x4A, 0x29, 0x95, 0x90, 0x42, 0x48, 0xA9,
	0x74, 0x94, 0x52, 0x28, 0x25, 0x95, 0x94, 0x42, 0x2A, 0x21, 0x95, 0x52, 0x4A, 0x48, 0x25, 0x95, 0x10, 0x4A, 0x0A, 0x9D, 0xA4, 0x54, 0x4A, 0x0A, 0xA9, 0xA4, 0x54, 0x52, 0x08, 0x9D, 0x74, 0x90,
	0x42, 0x27, 0x25, 0xA4, 0x92, 0x4A, 0x0A, 0xA9, 0x93, 0x94, 0x52, 0x2A, 0x25, 0xA5, 0x94, 0x4A, 0x4A, 0x25, 0x74, 0x52, 0x42, 0x2A, 0x29, 0xA5, 0x10, 0x42, 0x4A, 0xA9, 0x94, 0x10, 0x4A, 0x48,
	0x29, 0xA5, 0x4E, 0x52, 0x49, 0xA9, 0xA4, 0x14, 0x42, 0x28, 0x21, 0x85, 0x94, 0x52, 0x4A, 0x25, 0xA5, 0x92, 0x4A, 0x4A, 0x21, 0x95, 0x54, 0x42, 0x09, 0xA5, 0xA4, 0x94, 0x52, 0x28, 0xA1, 0xA4,
	0x54, 0x52, 0x4A, 0x29, 0xA5, 0x92, 0x52, 0x29, 0x00, 0x00, 0xE0, 0xC0, 0x01, 0x00, 0x20, 0xC0, 0x08, 0x3A, 0xC9, 0xA8, 0xB2, 0x08, 0x1B, 0x4D, 0xB8, 0xF0, 0x00, 0x14, 0x1A, 0xB2, 0x12, 0x00,
	0x20, 0x03, 0x00, 0x40, 0x94, 0x74, 0xD6, 0x69, 0xA7, 0x49, 0x22, 0x08, 0x31, 0x45, 0x99, 0x27, 0x0D, 0x29, 0xC6, 0x20, 0xB5, 0xA4, 0x2C, 0xC3, 0x10, 0x53, 0x92, 0x89, 0xF1, 0x14, 0x63, 0x8C,
	0x39, 0x28, 0x46, 0x43, 0x0E, 0x31, 0xE4, 0x94, 0x18, 0x17, 0x4A, 0x08, 0xA1, 0x83, 0x62, 0x3C, 0x26, 0x95, 0x43, 0xCA, 0x50, 0x51, 0xB9, 0xB7, 0xD4, 0x39, 0x05, 0xC5, 0x16, 0x63, 0x7C, 0xEF,
	0xB1, 0x17, 0x01, 0x00, 0x00, 0x08, 0x02, 0x00, 0x04, 0x84, 0x04, 0x00, 0x18, 0x20, 0x28, 0x98, 0x01, 0x00, 0x06, 0x07, 0x08, 0x23, 0x07, 0x02, 0x1D, 0x01, 0x04, 0x0E, 0x6D, 0x00, 0x80, 0x81,
	0x08, 0x99, 0x09, 0x0C, 0x0A, 0xA1, 0xC1, 0x41, 0x26, 0x00, 0x3C, 0x40, 0x44, 0x48, 0x05, 0x00, 0x89, 0x09, 0x8A, 0xD2, 0x85, 0x2E, 0x08, 0x21, 0x82, 0x74, 0x11, 0x64, 0xF1, 0xC0, 0x85, 0x13,
	0x37, 0x9E, 0xB8, 0xE1, 0x84, 0x0E, 0x6D, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0xF0, 0x01, 0x00, 0x90, 0x50, 0x00, 0x11, 0x11, 0xD1, 0xCC, 0x55, 0x58, 0x5C, 0x60, 0x64, 0x68, 0x6C,
	0x70, 0x74, 0x78, 0x7C, 0x80, 0x84, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x7C, 0x00, 0x00, 0x24, 0x22, 0x40, 0x44, 0x44, 0x34, 0x73, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C,
	0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x40, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x40, 0x40, 0x4F, 0x67, 0x67, 0x53,
	0x00, 0x04, 0x11, 0x2B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xDF, 0xD2, 0x26, 0x26, 0x02, 0x00, 0x00, 0x00, 0x15, 0x77, 0xCF, 0xA0, 0x17, 0x43, 0x1B, 0x18, 0x1A, 0x19, 0x1A, 0x1A, 0x1A, 0x19,
	0x1A, 0x1A, 0x18, 0x1A, 0x1A, 0x19, 0x1A, 0x19, 0x18, 0x18, 0x1A, 0x19, 0x19, 0x6D, 0x44, 0xAB, 0xD1, 0xE2, 0x7C, 0x37, 0x38, 0xFA, 0x1E, 0x01, 0xC0, 0x39, 0x07, 0xA1, 0x2E, 0x75, 0xB6, 0xA5,
	0x25, 0x80, 0x14, 0xB6, 0x6D, 0xDB, 0xB6, 0x6D, 0xDB, 0x23, 0x46, 0x8C, 0x18, 0xD1, 0xDC, 0xB6, 0x6D, 0xDB, 0xB6, 0x6D, 0xDB, 0xB6, 0x6D, 0xDB, 0xB6, 0x6D, 0xDB, 0xB6, 0x73, 0xED, 0xBC, 0x79,
	0xFE, 0x51, 0x14, 0x45, 0x51, 0x14, 0x45, 0x51, 0x14, 0x45, 0x51, 0x14, 0x45, 0x51, 0xF4, 0xFA, 0x03, 0xFA, 0x89, 0x6A, 0x3B, 0x21, 0x00, 0x50, 0xC2, 0xAE, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00,
	0xD4, 0x14, 0x11, 0x00, 0x59, 0xB8, 0xFB, 0x8E, 0x26, 0xEB, 0x14, 0x02, 0x9E, 0x8A, 0x5A, 0x76, 0x5A, 0x00, 0x60, 0xC0, 0x46, 0xD8, 0x25, 0x80, 0xFF, 0x7D, 0x01, 0x00, 0x00, 0x00, 0x00, 0xB0,
	0xEE, 0x2F, 0x00, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x4A, 0x00, 0x60, 0x40, 0x47, 0xD8, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xD2, 0x94, 0x00, 0x40, 0xD9, 0xF7, 0xC3, 0xB8, 0x00, 0x9E, 0x8A,
	0x5A, 0x76, 0x52, 0x03, 0x30, 0xA0, 0x03, 0xEC, 0x12, 0xC0, 0x1F, 0xDF, 0x13, 0x00, 0x00, 0x00, 0x00, 0x80, 0xAA, 0xB5, 0xAE, 0x01, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x5C, 0x03, 0x30, 0x60, 0x0D,
	0x76, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x71, 0xD9, 0x00, 0x20, 0x39, 0xD5, 0x5C, 0xE3, 0x00, 0xBE, 0x8A, 0x5A, 0x76, 0x4C, 0x01, 0x30, 0xE0, 0x18, 0xEC, 0x2A, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x40, 0x9B, 0x22, 0x00, 0x50, 0xF6, 0xB0, 0xE0, 0x38, 0x00, 0x7E, 0x8A, 0x9A, 0x77, 0x32, 0x00, 0x30, 0x20, 0x03, 0xEC, 0x12, 0xC0, 0xBF, 0xA6, 0xB6, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF4,
	0x0F, 0x0F, 0xEA, 0x00, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x5C, 0x03, 0x30, 0x60, 0x0D, 0x76, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0x20, 0x37, 0x00, 0x00, 0x92, 0x2D, 0xBE, 0x88, 0x0B, 0x5E, 0x8A,
	0x1A, 0x77, 0x4A, 0x00, 0x60, 0x40, 0x37, 0xD8, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xB1, 0x0D, 0x00, 0x18, 0x79, 0x3D, 0xFF, 0x10, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x4A, 0x00, 0x60, 0x40,
	0x47, 0xD8, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x98, 0x32, 0x00, 0xF0, 0xDC, 0xF5, 0xC5, 0x09, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x52, 0x03, 0x30, 0xA0, 0x03, 0xEC, 0x12, 0xC0, 0xBF, 0xCF,
	0x0A, 0x00, 0x00, 0x00, 0x00, 0x40, 0x7F, 0x2F, 0xB5, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x52, 0x03, 0x30, 0xA0, 0x03, 0xEC, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9B, 0x82, 0x00, 0x40, 0x79,
	0x4E, 0x16, 0x17, 0x00, 0xBE, 0x8A, 0x5A, 0x76, 0x5C, 0x03, 0x30, 0x60, 0x0D, 0x76, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x71, 0x39, 0x00, 0x48, 0x62, 0xDF, 0x22, 0x16, 0x00, 0x9E, 0x8A,
	0x5A, 0x76, 0x5C, 0x03, 0x30, 0x60, 0x0D, 0x76, 0x09, 0xE0, 0x8F, 0x53, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD5, 0xFF, 0x5F, 0xBA, 0x00, 0xBE, 0x8A, 0x5A, 0x76, 0x44, 0x03, 0x30, 0x00, 0x06,
	0x76, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x16, 0x8B, 0x00, 0x50, 0xE2, 0x34, 0xDF, 0x38, 0x03, 0x5E, 0x8A, 0x1A, 0x77, 0x4A, 0x00, 0x60, 0x40, 0x36, 0xD8, 0x25, 0x80, 0xFF, 0x7D, 0x07,
	0x00, 0x00, 0x00, 0x00, 0x80, 0xF5, 0x8F, 0x45, 0x01, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x52, 0x03, 0x30, 0xA0, 0x3B, 0xEC, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x04, 0x00, 0xA8, 0x3F, 0x57,
	0xB1, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x52, 0x03, 0x30, 0x60, 0x03, 0xEC, 0x12, 0xC0, 0x1F, 0xDF, 0x07, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x7A, 0x2C, 0x14, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x52, 0x03,
	0x30, 0xA0, 0x03, 0xEC, 0x2A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x6E, 0x10, 0x00, 0x24, 0xFB, 0x3A, 0x8B, 0x13, 0x00, 0x9E, 0x8A, 0x5A, 0x76, 0x5C, 0x03, 0x30, 0x60, 0x0D, 0x76, 0x09, 0xE0,
	0xE7, 0x54, 0x01, 0x00, 0x00, 0x00, 0x00, 0xA0, 0xFF, 0x7F, 0xA2, 0x0F, 0x00, 0x3E, 0x7A, 0x1A, 0x76, 0x94, 0x06, 0xA0, 0x07, 0x76, 0x15, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x4D, 0x73, 0x00,
	0x50, 0x62, 0xDD, 0x22, 0x67, 0x00, 0x7E, 0x49, 0x6A, 0x27, 0x1D, 0xD0, 0x10, 0x81, 0x44, 0x07, 0xE0, 0xFD, 0x25, 0x2E, 0x40, 0xD8, 0xB6, 0x6D, 0xDB, 0x36, 0x20, 0x4C, 0x76, 0x9D, 0xC5, 0x5A,
	0xE9, 0xD8, 0x8A, 0x28, 0xB4, 0xBB, 0xD3, 0x01, 0xE0, 0x2E, 0xBF, 0x83, 0x97, 0x68, 0xA7, 0xF9, 0xF5, 0xF4, 0x4C, 0x7C, 0xA7, 0x4D, 0xFB, 0xE8, 0x9D, 0x78, 0xA9, 0xA6, 0xD3, 0xFC, 0x7A, 0xF2,
	0x84, 0x76, 0x9A, 0xEF, 0xD3, 0x9D, 0x78, 0xB2, 0xB6, 0xE7, 0xF7, 0xE4, 0x25, 0x6A, 0xCF, 0xF7, 0xC9, 0x04, 0x25, 0xF2, 0xBD, 0xDC, 0xC1, 0x13, 0x1A, 0xE7, 0x2B, 0x98, 0x44, 0xC9, 0xB4, 0x97,
	0x3B, 0x78, 0x42, 0xDB, 0xF3, 0x7D, 0xBA, 0x13, 0x4F, 0xD6, 0xF6, 0xFC, 0x7A, 0xF2, 0x12, 0x4F, 0x6E, 0xDA, 0x01,
};

static void CheckOggVorbis()
{
	const char* path = "main101_tmp_test.ogg";
	FILE* fp = fopen(path, "wb");
	if (fp == nullptr) { AddInt("ogg: write test file", 0, 1); return; }
	fwrite(TestOggData, 1, sizeof(TestOggData), fp);
	fclose(fp);

	// メモリに読み込む
	const int h = LoadSoundMem(path);
	AddInt("ogg: LoadSoundMem", h != -1 ? 1 : 0, 1);
	if (h != -1)
	{
		AddInt("ogg: GetSoundTotalSample", (int)GetSoundTotalSample(h), 11025);
		AddInt("ogg: GetSoundTotalTime( ms )", (int)GetSoundTotalTime(h), 500);
		AddInt("ogg: GetFrequencySoundMem( keeps the file rate )", GetFrequencySoundMem(h), 22050);
		AddInt("ogg: SetCurrentPositionSoundMem( 5000 )", SetCurrentPositionSoundMem(5000, h), 0);
		AddInt("ogg: GetCurrentPositionSoundMem", (int)GetCurrentPositionSoundMem(h), 5000);
		AddInt("ogg: PlaySoundMem", PlaySoundMem(h, DX_PLAYTYPE_BACK), 0);
		AddInt("ogg: CheckSoundMem( playing )", CheckSoundMem(h), 1);
		AddInt("ogg: StopSoundMem", StopSoundMem(h), 0);
		DeleteSoundMem(h);
	}

	// ストリーム再生
	const int s = AddSoundData();
	AddInt("ogg: AddSoundData", s != -1 ? 1 : 0, 1);
	if (s != -1)
	{
		AddInt("ogg: AddStreamSoundMemToFile", AddStreamSoundMemToFile(path, 0, s, 0), 0);
		AddInt("ogg: stream GetSoundTotalSample", (int)GetSoundTotalSample(s), 11025);
		AddInt("ogg: PlayStreamSoundMem", PlayStreamSoundMem(s, DX_PLAYTYPE_BACK), 0);
		AddInt("ogg: CheckStreamSoundMem( playing )", CheckStreamSoundMem(s), 1);
		AddInt("ogg: StopStreamSoundMem", StopStreamSoundMem(s), 0);
		DeleteSoundMem(s);
	}

	// 音楽として演奏( MIDI として開けないので、音声ファイルとして再生する )
	AddInt("ogg: PlayMusic", PlayMusic(path, DX_PLAYTYPE_BACK), 0);
	AddInt("ogg: CheckMusic( playing )", CheckMusic(), 1);
	AddInt("ogg: StopMusic", StopMusic(), 0);
	std::remove(path);

	// Ogg ではないファイルと、壊れた Ogg は、読み込みに失敗する
	const char* badPath = "main101_tmp_bad.ogg";
	fp = fopen(badPath, "wb");
	if (fp != nullptr)
	{
		const char junk[] = "OggS\0\x02\0\0\0\0\0\0\0\0garbage garbage garbage";
		fwrite(junk, 1, sizeof(junk), fp);
		fclose(fp);
		AddInt("ogg: LoadSoundMem( broken ogg )", LoadSoundMem(badPath), -1);
		std::remove(badPath);
	}
	AddInt("ogg: LoadSoundMem( not found )", LoadSoundMem("main101_no_such.ogg"), -1);
}

// ------------------------------------------------------------------------------------------------
// 算術演算( system/math )の確認：本家と同じ式で出した値と、全ビットが一致するか
// 参照側は、積の途中結果を volatile に置いて、掛け算と足し算が 1 つにまとめられない( FMA にならない )ようにする
// ------------------------------------------------------------------------------------------------
static unsigned int g_MathSeed = 12345u;

static float MathRand()
{
	g_MathSeed = g_MathSeed * 1664525u + 1013904223u;
	return (float)((int)(g_MathSeed >> 8) % 20001 - 10000) / 137.0f;
}

static float MathMul(float a, float b)
{
	volatile float r = a * b;
	return r;
}

static MATRIX MathRefMult(const MATRIX& a, const MATRIX& b)
{
	MATRIX r;
	for (int i = 0; i < 4; i++)
	{
		for (int j = 0; j < 4; j++)
		{
			volatile float s = MathMul(a.m[i][0], b.m[0][j]);
			s = s + MathMul(a.m[i][1], b.m[1][j]);
			s = s + MathMul(a.m[i][2], b.m[2][j]);
			s = s + MathMul(a.m[i][3], b.m[3][j]);
			r.m[i][j] = s;
		}
	}
	return r;
}

static void CheckMath()
{
	const int N = 2000;
	int ngMult = 0, ngAdd = 0, ngScale = 0, ngTrans = 0, ngVec = 0, ngXform = 0;
	for (int n = 0; n < N; n++)
	{
		MATRIX a, b;
		for (int i = 0; i < 16; i++)
		{
			(&a.m[0][0])[i] = MathRand();
			(&b.m[0][0])[i] = MathRand();
		}
		const float sc = MathRand();

		const MATRIX r = MMult(a, b), q = MathRefMult(a, b);
		if (std::memcmp(&r, &q, sizeof(MATRIX)) != 0) ngMult++;

		const MATRIX ad = MAdd(a, b), sk = MScale(a, sc), tr = MTranspose(a);
		for (int i = 0; i < 4; i++)
		{
			for (int j = 0; j < 4; j++)
			{
				if (ad.m[i][j] != a.m[i][j] + b.m[i][j]) ngAdd++;
				if (sk.m[i][j] != MathMul(a.m[i][j], sc)) ngScale++;
				if (tr.m[i][j] != a.m[j][i]) ngTrans++;
			}
		}

		const VECTOR u = VGet(MathRand(), MathRand(), MathRand()), v = VGet(MathRand(), MathRand(), MathRand());
		const VECTOR cr = VCross(u, v), sb = VSub(u, v), sd = VAdd(u, v), ss = VScale(u, sc);
		if (cr.x != MathMul(u.y, v.z) - MathMul(u.z, v.y) || cr.y != MathMul(u.z, v.x) - MathMul(u.x, v.z) || cr.z != MathMul(u.x, v.y) - MathMul(u.y, v.x)) ngVec++;
		if (sb.x != u.x - v.x || sb.y != u.y - v.y || sb.z != u.z - v.z) ngVec++;
		if (sd.x != u.x + v.x || sd.y != u.y + v.y || sd.z != u.z + v.z) ngVec++;
		if (ss.x != MathMul(u.x, sc) || ss.y != MathMul(u.y, sc) || ss.z != MathMul(u.z, sc)) ngVec++;
		{
			volatile float d = MathMul(u.x, v.x);
			d = d + MathMul(u.y, v.y);
			d = d + MathMul(u.z, v.z);
			if (VDot(u, v) != d) ngVec++;
		}

		const VECTOR xf = VTransform(u, a), xs = VTransformSR(u, a);
		const float* m = &a.m[0][0];
		const float fx = MathMul(u.x, m[0]) + MathMul(u.y, m[4]) + MathMul(u.z, m[8]);
		const float fy = MathMul(u.x, m[1]) + MathMul(u.y, m[5]) + MathMul(u.z, m[9]);
		const float fz = MathMul(u.x, m[2]) + MathMul(u.y, m[6]) + MathMul(u.z, m[10]);
		if (xs.x != fx || xs.y != fy || xs.z != fz) ngXform++;
		if (xf.x != fx + m[12] || xf.y != fy + m[13] || xf.z != fz + m[14]) ngXform++;
	}
	AddInt("math: MMult, 2000 cases bit mismatch", ngMult, 0);
	AddInt("math: MAdd mismatch", ngAdd, 0);
	AddInt("math: MScale mismatch", ngScale, 0);
	AddInt("math: MTranspose mismatch", ngTrans, 0);
	AddInt("math: VCross/VSub/VAdd/VScale/VDot mismatch", ngVec, 0);
	AddInt("math: VTransform/VTransformSR mismatch", ngXform, 0);

	// VNorm、VSize( 本家：小さすぎると、VNorm は (-1,-1,-1)、VSize は 0 )
	{
		const VECTOR z = VNorm(VGet(0.0f, 0.0f, 0.0f));
		AddInt("math: VNorm zero vector", z.x == -1.0f && z.y == -1.0f && z.z == -1.0f ? 1 : 0, 1);
		AddInt("math: VSize tiny vector", VSize(VGet(0.0001f, 0.0f, 0.0f)) == 0.0f ? 1 : 0, 1);
		const VECTOR n = VNorm(VGet(3.0f, 4.0f, 0.0f));
		AddInt("math: VNorm (3,4,0)", n.x == 3.0f / 5.0f && n.y == 4.0f / 5.0f && n.z == 0.0f ? 1 : 0, 1);
		AddInt("math: VSize (3,4,0)", VSize(VGet(3.0f, 4.0f, 0.0f)) == 5.0f ? 1 : 0, 1);
		AddInt("math: VSquareSize (1,2,3)", VSquareSize(VGet(1.0f, 2.0f, 3.0f)) == 14.0f ? 1 : 0, 1);
		AddInt("math: VCos (1,0,0),(0,1,0)", VCos(VGet(1.0f, 0.0f, 0.0f), VGet(0.0f, 1.0f, 0.0f)) == 0.0f ? 1 : 0, 1);
		AddInt("math: VCos same direction is clamped to 1", VCos(VGet(1.0f, 2.0f, 3.0f), VGet(2.0f, 4.0f, 6.0f)) <= 1.0f ? 1 : 0, 1);
		AddFloat("math: VRad (1,0,0),(0,1,0)", VRad(VGet(1.0f, 0.0f, 0.0f), VGet(0.0f, 1.0f, 0.0f)), 1.5707964f);
	}

	// 回転行列：本家は double の sin、cos を float にして入れる
	{
		const float ang = 0.7f;
		const float s = (float)std::sin((double)ang), c = (float)std::cos((double)ang);
		const MATRIX rx = MGetRotX(ang), ry = MGetRotY(ang), rz = MGetRotZ(ang);
		AddInt("math: MGetRotX", rx.m[1][1] == c && rx.m[1][2] == s && rx.m[2][1] == -s && rx.m[2][2] == c && rx.m[0][0] == 1.0f && rx.m[3][3] == 1.0f ? 1 : 0, 1);
		AddInt("math: MGetRotY", ry.m[0][0] == c && ry.m[0][2] == -s && ry.m[2][0] == s && ry.m[2][2] == c && ry.m[1][1] == 1.0f ? 1 : 0, 1);
		AddInt("math: MGetRotZ", rz.m[0][0] == c && rz.m[0][1] == s && rz.m[1][0] == -s && rz.m[1][1] == c && rz.m[2][2] == 1.0f ? 1 : 0, 1);

		// Z 軸まわりの MGetRotAxis は MGetRotZ とほぼ同じ( 計算の順が違うので、完全一致までは求めない )
		const MATRIX ra = MGetRotAxis(VGet(0.0f, 0.0f, 1.0f), ang);
		int ng = 0;
		for (int i = 0; i < 4; i++)
		{
			for (int j = 0; j < 4; j++)
			{
				if (std::fabs(ra.m[i][j] - rz.m[i][j]) > 0.00001f) ng++;
			}
		}
		AddInt("math: MGetRotAxis(Z) is near MGetRotZ", ng, 0);

		// MGetRotVec2：(1,0,0) を (0,1,0) に向ける回転で、(1,0,0) を変換すると (0,1,0) になる
		const MATRIX rv = MGetRotVec2(VGet(1.0f, 0.0f, 0.0f), VGet(0.0f, 1.0f, 0.0f));
		const VECTOR tv = VTransformSR(VGet(1.0f, 0.0f, 0.0f), rv);
		AddInt("math: MGetRotVec2 (1,0,0)->(0,1,0)", std::fabs(tv.x) < 0.0001f && std::fabs(tv.y - 1.0f) < 0.0001f && std::fabs(tv.z) < 0.0001f ? 1 : 0, 1);
	}

	// そのほかの行列
	{
		const VECTOR vx = VGet(1.0f, 2.0f, 3.0f), vy = VGet(4.0f, 5.0f, 6.0f), vz = VGet(7.0f, 8.0f, 9.0f), vp = VGet(0.5f, 1.5f, 2.5f);
		const MATRIX id = MGetIdent(), sc = MGetScale(vx), tl = MGetTranslate(vp), a1 = MGetAxis1(vx, vy, vz, vp), a2 = MGetAxis2(vx, vy, vz, vp);
		AddInt("math: MGetIdent", id.m[0][0] == 1.0f && id.m[1][1] == 1.0f && id.m[2][2] == 1.0f && id.m[3][3] == 1.0f && id.m[0][1] == 0.0f && id.m[3][0] == 0.0f ? 1 : 0, 1);
		AddInt("math: MGetScale", sc.m[0][0] == 1.0f && sc.m[1][1] == 2.0f && sc.m[2][2] == 3.0f && sc.m[3][3] == 1.0f && sc.m[0][1] == 0.0f ? 1 : 0, 1);
		AddInt("math: MGetTranslate", tl.m[3][0] == 0.5f && tl.m[3][1] == 1.5f && tl.m[3][2] == 2.5f && tl.m[3][3] == 1.0f && tl.m[0][0] == 1.0f ? 1 : 0, 1);
		AddInt("math: MGetAxis1", a1.m[0][1] == 2.0f && a1.m[1][0] == 4.0f && a1.m[2][2] == 9.0f && a1.m[3][0] == 0.5f && a1.m[3][3] == 1.0f ? 1 : 0, 1);
		AddInt("math: MGetAxis2", a2.m[0][1] == 4.0f && a2.m[1][0] == 2.0f && a2.m[2][2] == 9.0f && a2.m[3][0] == -(0.5f * 1.0f + 1.5f * 2.0f + 2.5f * 3.0f) && a2.m[3][3] == 1.0f ? 1 : 0, 1);
	}

	// 逆行列：元の行列にかけると単位行列。特異な行列は、MInverse が単位行列、CreateInverseMatrix が -1( Out は変わらない )
	{
		const MATRIX base = MMult(MMult(MGetRotAxis(VGet(1.0f, 2.0f, 3.0f), 0.7f), MGetScale(VGet(2.0f, 3.0f, 4.0f))), MGetTranslate(VGet(5.0f, -6.0f, 7.0f)));
		const MATRIX prod = MMult(base, MInverse(base));
		int ng = 0;
		for (int i = 0; i < 4; i++)
		{
			for (int j = 0; j < 4; j++)
			{
				if (std::fabs(prod.m[i][j] - (i == j ? 1.0f : 0.0f)) > 0.0001f) ng++;
			}
		}
		AddInt("math: MInverse, base * inverse is identity", ng, 0);

		MATRIX zero;
		std::memset(&zero, 0, sizeof(zero));
		MATRIX out = MGetScale(VGet(9.0f, 9.0f, 9.0f));
		const int res = CreateInverseMatrix(&out, &zero);
		AddInt("math: CreateInverseMatrix singular returns -1", res, -1);
		AddInt("math: CreateInverseMatrix singular leaves Out", out.m[0][0] == 9.0f ? 1 : 0, 1);
		const MATRIX inv = MInverse(zero);
		AddInt("math: MInverse singular is identity", inv.m[0][0] == 1.0f && inv.m[1][1] == 1.0f && inv.m[0][1] == 0.0f && inv.m[3][3] == 1.0f ? 1 : 0, 1);
	}
}

static void CheckPrivate2()
{
	g_AddNgCount = 0;
	CheckCharCodeDefault();
	CheckMath();
	CheckWindowPosition();
	CheckScreenFlipTarget();
	CheckNearestScaling();
	CheckTargetSwitch();
	const char* path = "main101_tmp_mask.png";
	const int scr = MakeScreen(320, 200, FALSE);
	SetDrawScreen(scr);
	ClearDrawScreen();

	CheckSaveStrLen();
	CheckLoadStrLen();
	CheckLoadDivF();
	CheckReload();
	CheckSaveValidGraph(scr);
	CheckNotInDocs();
	CheckCircleShape();
	CheckAADraw();
	CheckIgnoreDrawGraphColor(scr);
	CheckBlendModes(scr);
	{
		const int prevMode = GetDrawMode();
		SetDrawMode(DX_DRAWMODE_NEAREST);
		SetDrawBright(255, 255, 255);
		CheckAllBlendModes(scr);
		CheckSpineScreen(scr);
		CheckBlendGraphPMA(scr);
		CheckBlendGraphOrder(scr);
		CheckAAEdgePMA(scr);
		SetDrawMode(prevMode);
		SetDrawScreen(scr);
	}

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
	CheckOggVorbis();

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
