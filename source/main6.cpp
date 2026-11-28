// ================================================================================================
// DX12Lib の確認用プログラム( ウインドウ：タイトル・アイコン・ディスプレイの情報、入力：マウス・キー )
//   起動して 3 フレーム目に、確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
//   行末の「(expected ...)」と合わない行には「<-- NG」が付く。タイトルは、長さと、内容が合うか( 1:合う )で確かめる。
// ================================================================================================
#include "dx12lib.h"
#include "system/system_internal.h"     // g_MainWindowHandle
#include <climits>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>


static int g_NgCount = 0;


// 確認の 1 行を出す
static void Check(const char* kind, const char* name, long long actual, long long expected)
{
	const bool ok = actual == expected;
	if (!ok) g_NgCount++;
	printf("%s: %-46s = %lld (expected %lld)%s\n", kind, name, actual, expected, ok ? "" : " <-- NG");
}


// ウィンドウの今のタイトルを得る
static std::wstring GetTitle()
{
	wchar_t buffer[1024] = {};
	GetWindowTextW(g_MainWindowHandle, buffer, 1024);
	return std::wstring(buffer);
}


// タイトルの長さと内容を確かめる
static void CheckTitle(const char* name, const std::wstring& expected)
{
	const std::wstring actual = GetTitle();
	Check("window title length", name, (long long)actual.size(), (long long)expected.size());
	Check("window title match", name, actual == expected ? 1 : 0, 1);
}


// タイトルを設定して、戻り値と結果を確かめる
static void CheckSetTitle(const char* name, const char* text, const std::wstring& expected)
{
	const int result = SetMainWindowText(text);
	Check("window title return", name, result, 0);
	CheckTitle(name, expected);
}


// 1. タイトル
//   ・文字列の形式は SetUseCharCodeFormat
//   ・255 単位( UTF-16 )で切り捨てる( サロゲートペアの途中でも切る )
static void CheckWindowText()
{
	const int prevFormat = GetUseCharCodeFormat();
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);

	CheckSetTitle("ascii", "window test", L"window test");

	const wchar_t japanese[] = { 0x30C6, 0x30B9, 0x30C8, 0 };
	CheckSetTitle("utf8 japanese", "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88", japanese);

	CheckSetTitle("empty", "", L"");

	const std::string long300(300, 'a');
	CheckSetTitle("300 chars", long300.c_str(), std::wstring(255, L'a'));

	const std::string split = std::string(254, 'a') + "\xF0\x9F\x98\x80";
	std::wstring splitExpected(254, L'a');
	splitExpected += (wchar_t)0xD83D;
	CheckSetTitle("split surrogate pair", split.c_str(), splitExpected);

	SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS);
	const wchar_t sjis[] = { 0x30C6, 0 };
	CheckSetTitle("shift jis", "\x83\x65", sjis);

	// NULL は -1 で、タイトルは変わらない( 本家は NULL を確かめない )
	Check("window title return", "NULL", SetMainWindowText(nullptr), -1);
	CheckTitle("after NULL", sjis);

	SetUseCharCodeFormat(prevFormat);
	SetMainWindowText("DX12Lib main6");
}


// 2. アイコン( クラスのアイコンが、指定の ID で読んだものになるか )
static long long ClassIcon()
{
	return (long long)GetClassLongPtrW(g_MainWindowHandle, GCLP_HICON);
}

static long long LoadedIcon(LPCWSTR name)
{
	return (long long)(LONG_PTR)LoadIconW(GetModuleHandleW(nullptr), name);
}

static void CheckWindowIcon()
{
	Check("window icon", "SetWindowIconID( 0 ) return", SetWindowIconID(0), 0);
	Check("window icon", "class icon ( ID 0 )", ClassIcon(), LoadedIcon((LPCWSTR)IDI_APPLICATION));

	// 無い ID でも戻り値は 0 で、クラスのアイコンは、読み込みの結果( NULL )になる
	Check("window icon", "SetWindowIconID( 12345 ) return", SetWindowIconID(12345), 0);
	Check("window icon", "class icon ( missing ID )", ClassIcon(), LoadedIcon(MAKEINTRESOURCEW(12345)));

	SetWindowIconID(0);

	// 上の確認は、値が 0 どうしだと、書き換えたかが分からない。先に 0 でない値( 警告アイコン )にしてから、呼ぶ
	const LONG_PTR warningIcon = (LONG_PTR)LoadIconW(nullptr, (LPCWSTR)IDI_WARNING);
	SetClassLongPtrW(g_MainWindowHandle, GCLP_HICON, warningIcon);
	Check("window icon", "class icon is not 0 before the call", ClassIcon() != 0 ? 1 : 0, 1);

	Check("window icon", "SetWindowIconID( 0 ) again return", SetWindowIconID(0), 0);
	Check("window icon", "class icon is rewritten ( ID 0 )", ClassIcon(), LoadedIcon((LPCWSTR)IDI_APPLICATION));
}


// 3. ディスプレイの情報
//   期待値は、Windows の関数で直接調べた値と、本家の決まり( 16bit 以上、重複なし、面積が最大のモード、失敗時の値 )
static bool IsErrorMode(const DISPLAYMODEDATA& m)
{
	return m.Width == -1 && m.Height == -1 && m.ColorBitDepth == -1 && m.RefreshRate == -1;
}

static bool IsSameMode(const DISPLAYMODEDATA& a, const DISPLAYMODEDATA& b)
{
	return a.Width == b.Width && a.Height == b.Height && a.ColorBitDepth == b.ColorBitDepth && a.RefreshRate == b.RefreshRate;
}

static void CheckDisplayModes(int display)
{
	const int modeNum = GetDisplayModeNum(display);
	Check("display mode", "GetDisplayModeNum( more than 0 = 1 )", modeNum > 0 ? 1 : 0, 1);

	int lowBitCount = 0;
	int duplicateCount = 0;
	int maxX = 0;
	int maxY = 0;
	for (int i = 0; i < modeNum; i++)
	{
		const DISPLAYMODEDATA mode = GetDisplayMode(i, display);
		if (mode.ColorBitDepth < 16) lowBitCount++;
		for (int j = 0; j < i; j++)
		{
			const DISPLAYMODEDATA other = GetDisplayMode(j, display);
			if (IsSameMode(mode, other)) duplicateCount++;
		}
		if (mode.Width * mode.Height > maxX * maxY)
		{
			maxX = mode.Width;
			maxY = mode.Height;
		}
	}
	Check("display mode", "modes under 16bit", lowBitCount, 0);
	Check("display mode", "duplicated modes", duplicateCount, 0);

	int sizeX = -100;
	int sizeY = -100;
	const int result = GetDisplayMaxResolution(&sizeX, &sizeY, display);
	Check("display max", "GetDisplayMaxResolution return", result, 0);
	Check("display max", "width", sizeX, maxX);
	Check("display max", "height", sizeY, maxY);

	Check("display error", "GetDisplayMode( -1 ) is all -1", IsErrorMode(GetDisplayMode(-1, display)) ? 1 : 0, 1);
	Check("display error", "GetDisplayMode( ModeNum ) is all -1", IsErrorMode(GetDisplayMode(modeNum, display)) ? 1 : 0, 1);
}

static void CheckDisplay()
{
	const int num = GetDisplayNum();
	Check("display info", "GetDisplayNum", num, GetSystemMetrics(SM_CMONITORS));

	int primaryCount = 0;
	for (int i = 0; i < num; i++)
	{
		int x = -100, y = -100, w = -100, h = -100, primary = -100, rate = -100;
		const int result = GetDisplayInfo(i, &x, &y, &w, &h, &primary, &rate);
		Check("display info", "GetDisplayInfo return", result, 0);
		Check("display info", "size is positive", w > 0 && h > 0 ? 1 : 0, 1);
		printf("display info: [%d] pos %d,%d size %dx%d primary %d rate %d modes %d\n", i, x, y, w, h, primary, rate, GetDisplayModeNum(i));
		CheckDisplayModes(i);

		if (primary != TRUE) continue;
		primaryCount++;
		Check("display primary", "x", x, 0);
		Check("display primary", "y", y, 0);
		Check("display primary", "width", w, GetSystemMetrics(SM_CXSCREEN));
		Check("display primary", "height", h, GetSystemMetrics(SM_CYSCREEN));

		// 今のモードは、一覧の中にある
		DEVMODEW devMode = {};
		devMode.dmSize = sizeof(devMode);
		EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &devMode);
		const DISPLAYMODEDATA current = { (int)devMode.dmPelsWidth, (int)devMode.dmPelsHeight, (int)devMode.dmBitsPerPel, (int)devMode.dmDisplayFrequency };
		int found = 0;
		for (int j = 0; j < GetDisplayModeNum(i); j++)
		{
			const DISPLAYMODEDATA mode = GetDisplayMode(j, i);
			if (IsSameMode(mode, current)) found = 1;
		}
		Check("display primary", "current mode is in the list", found, 1);
	}
	Check("display info", "number of primary displays", primaryCount, 1);

	// NULL は書かないだけで、成功する
	Check("display info", "GetDisplayInfo( all NULL )", GetDisplayInfo(0, nullptr, nullptr, nullptr, nullptr, nullptr), 0);
	Check("display max", "GetDisplayMaxResolution( NULL, NULL )", GetDisplayMaxResolution(nullptr, nullptr), 0);

	// 範囲外の番号は -1 で、出力は変わらない
	int keep = -100;
	Check("display error", "GetDisplayInfo( -1 )", GetDisplayInfo(-1, &keep, nullptr, nullptr, nullptr, nullptr), -1);
	Check("display error", "GetDisplayInfo( num )", GetDisplayInfo(num, &keep, nullptr, nullptr, nullptr, nullptr), -1);
	Check("display error", "GetDisplayModeNum( num )", GetDisplayModeNum(num), -1);
	Check("display error", "GetDisplayMaxResolution( num )", GetDisplayMaxResolution(&keep, nullptr, num), -1);
	Check("display error", "output is unchanged", keep, -100);
	Check("display error", "GetDisplayMode( 0, num ) is all -1", IsErrorMode(GetDisplayMode(0, num)) ? 1 : 0, 1);
}

// ------------------------------------------------------------------------------------------------
// 入力：ウインドウにメッセージを送って、戻り値を確かめる( 確認中は、マウスとキーボードに触らない )
// ------------------------------------------------------------------------------------------------
static void SendInputMessage(UINT message, WPARAM wParam, LPARAM lParam)
{
	PostMessageW(g_MainWindowHandle, message, wParam, lParam);
	ProcessMessage();
}

static void SendWheel(UINT message, int delta)
{
	SendInputMessage(message, MAKEWPARAM(0, (WORD)(short)delta), 0);
}

// float の回転量は、100 倍した整数で比べる
static long long Percent(float value)
{
	return (long long)(value * 100.0f);
}

static void CheckWheel()
{
	GetMouseWheelRotVolF(TRUE);
	GetMouseHWheelRotVolF(TRUE);

	SendWheel(WM_MOUSEWHEEL, 120);
	SendWheel(WM_MOUSEWHEEL, 120);
	Check("mouse wheel", "up 2 notches ( no reset )", GetMouseWheelRotVol(FALSE), 2);
	Check("mouse wheel", "horizontal is not changed by vertical", GetMouseHWheelRotVol(FALSE), 0);
	Check("mouse wheel", "read again ( reset )", GetMouseWheelRotVol(TRUE), 2);
	Check("mouse wheel", "after reset", GetMouseWheelRotVol(TRUE), 0);

	SendWheel(WM_MOUSEWHEEL, 60);
	Check("mouse wheel", "half notch ( int )", GetMouseWheelRotVol(TRUE), 0);
	Check("mouse wheel", "half notch is kept ( F x100 )", Percent(GetMouseWheelRotVolF(FALSE)), 50);
	SendWheel(WM_MOUSEWHEEL, 60);
	Check("mouse wheel", "half + half ( int )", GetMouseWheelRotVol(TRUE), 1);

	SendWheel(WM_MOUSEWHEEL, 240);
	SendWheel(WM_MOUSEWHEEL, -120);
	Check("mouse wheel", "reverse discards the old amount", GetMouseWheelRotVol(TRUE), -1);

	SendWheel(WM_MOUSEWHEEL, -180);
	Check("mouse wheel", "F ( x100, reset )", Percent(GetMouseWheelRotVolF(TRUE)), -150);
	Check("mouse wheel", "F reset discards the fraction", Percent(GetMouseWheelRotVolF(TRUE)), 0);

	SendWheel(WM_MOUSEHWHEEL, 120);
	Check("mouse hwheel", "right is plus", GetMouseHWheelRotVol(FALSE), 1);
	Check("mouse hwheel", "vertical is not changed", GetMouseWheelRotVol(FALSE), 0);
	SendWheel(WM_MOUSEHWHEEL, -240);
	Check("mouse hwheel", "reverse discards the old amount", GetMouseHWheelRotVol(TRUE), -2);
	SendWheel(WM_MOUSEHWHEEL, 60);
	Check("mouse hwheel", "F ( x100, no reset )", Percent(GetMouseHWheelRotVolF(FALSE)), 50);
	Check("mouse hwheel", "F ( x100, reset )", Percent(GetMouseHWheelRotVolF(TRUE)), 50);
	Check("mouse hwheel", "F after reset", Percent(GetMouseHWheelRotVolF(TRUE)), 0);
}

static void ClearMouseLog()
{
	int button, x, y, type;
	while (GetMouseInputLog(&button, &x, &y) == 0) {}
	while (GetMouseInputLog2(&button, &x, &y, &type) == 0) {}
}

static void CheckMouseLog()
{
	ClearMouseLog();
	int button = -100, x = -100, y = -100;
	Check("mouse log", "empty return", GetMouseInputLog(&button, &x, &y), -1);
	Check("mouse log", "empty : output is unchanged", button, -100);

	SendInputMessage(WM_LBUTTONDOWN, MK_LBUTTON, 0);
	SendInputMessage(WM_LBUTTONUP, 0, 0);
	SendInputMessage(WM_RBUTTONDOWN, MK_RBUTTON, 0);
	SendInputMessage(WM_RBUTTONUP, 0, 0);

	int result = GetMouseInputLog(&button, &x, &y, FALSE);
	Check("mouse log", "1st return ( no delete )", result, 0);
	Check("mouse log", "1st button ( no delete )", button, MOUSE_INPUT_LEFT);
	button = -100;
	result = GetMouseInputLog(&button, &x, &y);
	Check("mouse log", "1st return", result, 0);
	Check("mouse log", "1st button", button, MOUSE_INPUT_LEFT);
	result = GetMouseInputLog(&button, &x, &y);
	Check("mouse log", "2nd return", result, 0);
	Check("mouse log", "2nd button", button, MOUSE_INPUT_RIGHT);
	Check("mouse log", "release is not recorded", GetMouseInputLog(&button, &x, &y), -1);

	ClearMouseLog();
	for (int i = 0; i < 70; i++)
	{
		SendInputMessage(WM_MBUTTONDOWN, MK_MBUTTON, 0);
		SendInputMessage(WM_MBUTTONUP, 0, 0);
	}
	int count = 0;
	while (GetMouseInputLog(nullptr, nullptr, nullptr) == 0) count++;
	Check("mouse log", "70 clicks : stored number", count, 64);
	ClearMouseLog();

	// このライブラリにはメニューが無いので、戻り値だけを確かめる
	Check("mouse disp", "SetMouseDispIgnoreMenuFlag( TRUE ) return", SetMouseDispIgnoreMenuFlag(TRUE), 0);
	Check("mouse disp", "SetMouseDispIgnoreMenuFlag( FALSE ) return", SetMouseDispIgnoreMenuFlag(FALSE), 0);
}

static void CheckKeyStateEx()
{
	// A キー( スキャンコードは KEY_INPUT_A と同じ )を、押した・離したことにする
	const LPARAM down = 1 | ((LPARAM)KEY_INPUT_A << 16);
	const LPARAM up = down | (LPARAM)0xC0000000u;

	int state[256] = {};
	state[KEY_INPUT_B] = 5;
	int result = GetHitKeyStateAllEx(state);
	Check("key state ex", "return", result, 0);
	Check("key state ex", "never pressed", state[KEY_INPUT_A], 0);
	Check("key state ex", "released from 5", state[KEY_INPUT_B], -1);

	SendInputMessage(WM_KEYDOWN, 'A', down);
	Check("key state ex", "CheckHitKey( A ) while pressed", CheckHitKey(KEY_INPUT_A), 1);
	GetHitKeyStateAllEx(state);
	Check("key state ex", "pressed 1st", state[KEY_INPUT_A], 1);
	GetHitKeyStateAllEx(state);
	Check("key state ex", "pressed 2nd", state[KEY_INPUT_A], 2);
	state[KEY_INPUT_A] = INT_MAX;
	GetHitKeyStateAllEx(state);
	Check("key state ex", "pressed : upper limit", state[KEY_INPUT_A], INT_MAX);

	SendInputMessage(WM_KEYUP, 'A', up);
	GetHitKeyStateAllEx(state);
	Check("key state ex", "released 1st", state[KEY_INPUT_A], -1);
	GetHitKeyStateAllEx(state);
	Check("key state ex", "released 2nd", state[KEY_INPUT_A], -2);
	state[KEY_INPUT_A] = -INT_MAX;
	GetHitKeyStateAllEx(state);
	Check("key state ex", "released : lower limit", state[KEY_INPUT_A], -INT_MAX);

	Check("key state ex", "NULL", GetHitKeyStateAllEx(nullptr), -1);
}


int main()
{
	SetGraphMode(1280, 720, 32);
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	// 何も設定していないときのタイトル( 後の確認で変わるので、先に覚える )
	const std::wstring firstTitle = GetTitle();
	const long long firstIcon = ClassIcon();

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
			Check("window title match", "default title is DxLib", firstTitle == L"DxLib" ? 1 : 0, 1);
			Check("window icon", "class icon at creation", firstIcon, LoadedIcon((LPCWSTR)IDI_APPLICATION));
			CheckWindowText();
			CheckWindowIcon();
			CheckDisplay();
			CheckWheel();
			CheckMouseLog();
			CheckKeyStateEx();
			printf("window summary: NG count = %d (expected 0)\n", g_NgCount);
			printf("===== COMPLETE (main6) =====\n");
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}

