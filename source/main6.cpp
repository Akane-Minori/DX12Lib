// ================================================================================================
// DX12Lib の確認用プログラム( ウインドウ：タイトル・アイコン・ディスプレイの情報、システム：INI の読み取り、入力：マウス・キー・文字・文字列の入力ハンドル・パッド )
//   起動して 3 フレーム目に、確認を実行して、結果をコンソールに出す。W キーで、もう一度実行する。ESC で終了。
//   行末の「(expected ...)」と合わない行には「<-- NG」が付く。タイトルは、長さと、内容が合うか( 1:合う )で確かめる。
// ================================================================================================
#include "dx12lib.h"
#include "system/system_internal.h"     // g_MainWindowHandle
#include "window/input/input_internal.h"  // 偽のパッドに差し替える
// window_internal.h は GLFW のヘッダを読むので、テスト用の読み取り関数だけここで宣言する( window.cpp が定義 )
int Window_GetUseDisplayIndex(void);
int Window_GetChangeScreenModeResetFlag(void);
#include "system/ini.h"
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

// ------------------------------------------------------------------------------------------------
// 文字入力( 期待値は本家の式。1文字分のバイトの後に 0 が 1 回返る )
// ------------------------------------------------------------------------------------------------
// ウィンドウプロシージャに直接送る( TranslateMessage を通さないので、WM_KEYDOWN から WM_CHAR は作られない )
static void SendCharMessage(unsigned int code)
{
	SendMessageW(g_MainWindowHandle, WM_CHAR, (WPARAM)code, 1);
}

static void SendCtrlKey(WPARAM vk)
{
	const UINT scan = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
	LPARAM param = 1 | ((LPARAM)scan << 16);
	if (vk != 'A') param |= (LPARAM)1 << 24;		// 矢印などは拡張キー
	SendMessageW(g_MainWindowHandle, WM_KEYDOWN, vk, param);
	SendMessageW(g_MainWindowHandle, WM_KEYUP, vk, param | (LPARAM)0xC0000000u);
}

// 前に送った文字と同じでも、捨てられないように待つ
static void WaitCharInterval()
{
	Sleep(60);
}

// num 回読んで、先に読んだバイトを上の桁にして並べる( num は 7 まで )
static long long ReadBytes(int num)
{
	long long value = 0;
	for (int i = 0; i < num; i++) value = value * 256 + (unsigned char)GetInputChar(TRUE);
	return value;
}

// 3000 回読んで、0 以外を集める
static std::string ReadNonZero()
{
	std::string result;
	for (int i = 0; i < 3000; i++)
	{
		const char c = GetInputChar(TRUE);
		if (c != 0) result += c;
	}
	return result;
}

// 先頭の num バイトを、先を上の桁にして並べる
static long long PackBytes(const char* bytes, int num)
{
	long long value = 0;
	for (int i = 0; i < num; i++) value = value * 256 + (unsigned char)bytes[i];
	return value;
}

static void CheckInputCharBuffer()
{
	Check("input char", "ClearInputCharBuf return", ClearInputCharBuf(), 0);
	Check("input char", "empty", GetInputChar(TRUE), 0);

	Check("input char", "StockInputChar return", StockInputChar('a'), 0);
	StockInputChar('b');
	Check("input char", "peek", GetInputChar(FALSE), 'a');
	Check("input char", "peek again", GetInputChar(FALSE), 'a');
	Check("input char", "a, 0, b, 0, 0", ReadBytes(5), 0x6100620000LL);

	ClearInputCharBuf();
	WaitCharInterval();
	SendCharMessage(0x3042);
	Check("input char", "WM_CHAR U+3042 ( utf8 + 0 )", ReadBytes(4), 0xE3818200LL);

	// サロゲートペアは、2回に分けて届く
	SendCharMessage(0xD83D);
	SendCharMessage(0xDE00);
	Check("input char", "WM_CHAR surrogate pair ( utf8 + 0 )", ReadBytes(5), 0xF09F988000LL);

	ClearInputCharBuf();
	StockInputChar((char)0xE3);
	StockInputChar((char)0x81);
	Check("input char", "StockInputChar incomplete", GetInputChar(FALSE), 0);
	StockInputChar((char)0x82);
	Check("input char", "StockInputChar utf8 3 bytes", ReadBytes(4), 0xE3818200LL);

	SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS);
	ClearInputCharBuf();
	WaitCharInterval();
	SendCharMessage(0x3042);
	Check("input char", "shift jis", ReadBytes(3), 0x82A000LL);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);

	ClearInputCharBuf();
	StockInputChar((char)0xE3);
	ClearInputCharBuf();
	StockInputChar('a');
	Check("input char", "clear discards incomplete bytes", ReadBytes(2), 0x6100);

	// 容量は 1024 文字。位置が 0 からでも、途中からでも同じ
	ClearInputCharBuf();
	for (int i = 0; i < 1030; i++) StockInputChar('x');
	Check("input char", "capacity ( from 0 )", (long long)ReadNonZero().size(), 1024);
	for (int i = 0; i < 1030; i++) StockInputChar('y');
	Check("input char", "capacity ( from the middle )", (long long)ReadNonZero().size(), 1024);
}

static void CheckInputCharMessage()
{
	// WM_CHAR で受ける制御コード
	const int codes[] = { CTRL_CODE_BS, CTRL_CODE_TAB, CTRL_CODE_CR, CTRL_CODE_DEL, CTRL_CODE_ESC,
		CTRL_CODE_COPY, CTRL_CODE_PASTE, CTRL_CODE_CUT, CTRL_CODE_ALL };
	ClearInputCharBuf();
	WaitCharInterval();
	for (int code : codes) SendCharMessage((unsigned int)code);
	std::string read = ReadNonZero();
	Check("input message", "control codes : num", (long long)read.size(), 9);
	for (int i = 0; i < 9; i++)
	{
		Check("input message", "control code", i < (int)read.size() ? read[i] : -1, codes[i]);
	}

	SendCharMessage(10);
	read = ReadNonZero();
	Check("input message", "10 : num", (long long)read.size(), 1);
	Check("input message", "10 becomes CR", read.empty() ? -1 : read[0], CTRL_CODE_CR);

	SendCharMessage(2);
	SendCharMessage(11);
	SendCharMessage('z');
	read = ReadNonZero();
	Check("input message", "other control codes are ignored : num", (long long)read.size(), 1);
	Check("input message", "other control codes are ignored", read.empty() ? -1 : read[0], 'z');

	// 同じ文字が 40 ミリ秒以内に続くと、捨てる
	WaitCharInterval();
	SendCharMessage('q');
	SendCharMessage('q');
	Check("input message", "same char at once", (long long)ReadNonZero().size(), 1);
	WaitCharInterval();
	SendCharMessage('q');
	Check("input message", "same char after 60 msec", (long long)ReadNonZero().size(), 1);
	SendCharMessage('r');
	SendCharMessage('s');
	Check("input message", "different chars at once", (long long)ReadNonZero().size(), 2);

	// WM_KEYDOWN で受けるキー
	const WPARAM keys[] = { VK_DELETE, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT };
	const int keyCodes[] = { CTRL_CODE_DEL, CTRL_CODE_LEFT, CTRL_CODE_RIGHT, CTRL_CODE_UP, CTRL_CODE_DOWN,
		CTRL_CODE_HOME, CTRL_CODE_END, CTRL_CODE_PAGE_UP, CTRL_CODE_PAGE_DOWN };
	WaitCharInterval();
	for (WPARAM key : keys) SendCtrlKey(key);
	read = ReadNonZero();
	Check("input key", "num", (long long)read.size(), 9);
	for (int i = 0; i < 9; i++)
	{
		Check("input key", "control code", i < (int)read.size() ? read[i] : -1, keyCodes[i]);
		Check("input key", "GetCtrlCodeCmp", GetCtrlCodeCmp((char)keyCodes[i]), 1);
	}
	SendCtrlKey('A');
	Check("input key", "other key is ignored", (long long)ReadNonZero().size(), 0);
	WaitCharInterval();
	SendCtrlKey(VK_LEFT);
	SendCtrlKey(VK_LEFT);
	Check("input key", "same key at once", (long long)ReadNonZero().size(), 1);
	WaitCharInterval();
	SendCtrlKey(VK_DELETE);
	SendCharMessage(CTRL_CODE_DEL);
	Check("input key", "same code by WM_CHAR at once", (long long)ReadNonZero().size(), 1);

	Check("input ctrl", "BS", GetCtrlCodeCmp(CTRL_CODE_BS), 0);
	Check("input ctrl", "CR", GetCtrlCodeCmp(CTRL_CODE_CR), 0);
	Check("input ctrl", "a", GetCtrlCodeCmp('a'), 0);
}

static void CheckInputOneChar()
{
	char buffer[16] = {};
	ClearInputCharBuf();
	Check("one char", "empty", GetOneChar(buffer, TRUE), 0);
	Check("one char", "NULL", GetOneChar(nullptr, TRUE), -1);

	// 2バイト以上の文字は、末尾の 0 も数える
	WaitCharInterval();
	SendCharMessage(0x3042);
	Check("one char", "utf8 : peek", GetOneChar(buffer, FALSE), 4);
	Check("one char", "utf8 : peek bytes", PackBytes(buffer, 4), 0xE3818200LL);
	std::memset(buffer, 0, sizeof(buffer));
	Check("one char", "utf8 : take", GetOneChar(buffer, TRUE), 4);
	Check("one char", "utf8 : take bytes", PackBytes(buffer, 4), 0xE3818200LL);
	Check("one char", "utf8 : empty after take", GetOneChar(buffer, TRUE), 0);

	// 1バイトの文字の後は、0 が残る( 本家と同じ )
	ClearInputCharBuf();
	StockInputChar('a');
	StockInputChar('b');
	Check("one char", "ascii : peek", GetOneChar(buffer, FALSE), 1);
	Check("one char", "ascii : take", GetOneChar(buffer, TRUE), 1);
	Check("one char", "ascii : take byte", buffer[0], 'a');
	Check("one char", "ascii : stops at the remaining 0", GetOneChar(buffer, TRUE), 0);
	Check("one char", "ascii : still stops", GetOneChar(buffer, TRUE), 0);
	Check("one char", "ascii : GetInputChar takes the 0", GetInputChar(TRUE), 0);
	Check("one char", "ascii : next", GetOneChar(buffer, TRUE), 1);
	Check("one char", "ascii : next byte", buffer[0], 'b');
}

static void CheckInputWait()
{
	ClearInputCharBuf();
	StockInputChar('w');
	Check("input wait", "stocked char", GetInputCharWait(TRUE), 'w');

	// 待っている間に届くメッセージを受ける
	ClearInputCharBuf();
	WaitCharInterval();
	PostMessageW(g_MainWindowHandle, WM_CHAR, 'm', 1);
	Check("input wait", "posted char", GetInputCharWait(TRUE), 'm');

	ClearInputCharBuf();
	PostMessageW(g_MainWindowHandle, WM_CHAR, 0x3044, 1);
	char buffer[16] = {};
	Check("input wait", "GetOneCharWait", GetOneCharWait(buffer, TRUE), 4);
	Check("input wait", "GetOneCharWait bytes", PackBytes(buffer, 4), 0xE3818400LL);
	Check("input wait", "GetOneCharWait NULL", GetOneCharWait(nullptr, TRUE), -1);

	// 届いているメッセージの文字も捨てる
	StockInputChar('c');
	PostMessageW(g_MainWindowHandle, WM_CHAR, 'n', 1);
	ClearInputCharBuf();
	Check("input wait", "clear : empty", (long long)ReadNonZero().size(), 0);
}

static void CheckInputChar()
{
	const int prevFormat = GetUseCharCodeFormat();
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	CheckInputCharBuffer();
	CheckInputCharMessage();
	CheckInputOneChar();
	CheckInputWait();
	ClearInputCharBuf();
	SetUseCharCodeFormat(prevFormat);
}


// ------------------------------------------------------------------------------------------------
// 文字列の入力ハンドル( 期待値は本家の式 )
//   色などの覚えるだけの設定は、内部の取得で確かめる
// ------------------------------------------------------------------------------------------------
// ハンドルの文字列が、期待と同じなら 1
static int KeyStringIs(int handle, const char* expected)
{
	char buffer[256] = {};
	if (GetKeyInputString(buffer, handle) != 0) return 0;
	return std::strcmp(buffer, expected) == 0 ? 1 : 0;
}

static void CheckKeyInputHandleBasic()
{
	Check("key input", "init", InitKeyInput(), 0);
	Check("key input", "active : none", GetActiveKeyInput(), -1);
	Check("key input", "make : length 0", MakeKeyInput(0, TRUE, FALSE, FALSE), -1);

	StockInputChar('a');
	const int first = MakeKeyInput(10, TRUE, FALSE, FALSE);
	Check("key input", "make : handle type", first >> 26, 9);
	Check("key input", "make : clears char buffer", GetInputChar(TRUE), 0);
	Check("key input", "check : new", CheckKeyInput(first), 0);
	Check("key input", "new : empty", KeyStringIs(first, ""), 1);

	Check("key input", "delete", DeleteKeyInput(first), 0);
	Check("key input", "delete twice", DeleteKeyInput(first), -1);
	Check("key input", "deleted : check", CheckKeyInput(first), -1);
	const int second = MakeKeyInput(10, TRUE, FALSE, FALSE);
	Check("key input", "reuse : new value", second != first ? 1 : 0, 1);
	Check("key input", "reuse : same index", second & 0x3ffff, first & 0x3ffff);
	Check("key input", "reuse : old is invalid", CheckKeyInput(first), -1);

	InitKeyInput();
	Check("key input", "init : deletes all", CheckKeyInput(second), -1);

	int count = 0;
	while (count < 300)
	{
		const int handle = MakeKeyInput(1, TRUE, FALSE, FALSE);
		if (handle == -1) break;
		count++;
	}
	Check("key input", "make : max num", count, 256);
	InitKeyInput();
}

static void CheckKeyInputHandleActive()
{
	const int a = MakeKeyInput(10, TRUE, FALSE, FALSE);
	const int b = MakeKeyInput(10, TRUE, FALSE, FALSE);
	SetKeyInputString("abc", a);

	StockInputChar('x');
	Check("key input active", "set", SetActiveKeyInput(a), 0);
	Check("key input active", "get", GetActiveKeyInput(), a);
	Check("key input active", "set : clears char buffer", GetInputChar(TRUE), 0);

	ClearInputCharBuf();
	StockInputChar('y');
	SetActiveKeyInput(a);
	Check("key input active", "same : keeps char buffer", GetInputChar(TRUE), 'y');
	ClearInputCharBuf();

	SetKeyInputSelectArea(1, 2, a);
	SetActiveKeyInput(b);
	Check("key input active", "change : select released", InputKeyInput_GetData(a)->SelectStart, -1);

	Check("key input active", "set 0", SetActiveKeyInput(0), -1);
	Check("key input active", "set deleted type", SetActiveKeyInput(12345), -1);
	Check("key input active", "keeps after error", GetActiveKeyInput(), b);

	// 終了とキャンセルは、まだ編集の関数が無いので、内部の値で作る
	InputKeyInput_GetData(b)->EndFlag = 1;
	Check("key input active", "check : end", CheckKeyInput(b), 1);
	Check("key input active", "restart", ReStartKeyInput(b), 0);
	Check("key input active", "check : restarted", CheckKeyInput(b), 0);
	InputKeyInput_GetData(b)->EndFlag = 1;
	InputKeyInput_GetData(b)->CancellFlag = 1;
	ReStartKeyInput(b);
	Check("key input active", "restart : keeps cancel", CheckKeyInput(b), 2);
	InputKeyInput_GetData(b)->EndFlag = 1;
	SetActiveKeyInput(b);
	Check("key input active", "set ended : check", CheckKeyInput(b), 0);

	DeleteKeyInput(b);
	Check("key input active", "delete active", GetActiveKeyInput(), -1);
	SetActiveKeyInput(a);
	Check("key input active", "set -1", SetActiveKeyInput(-1), 0);
	Check("key input active", "none", GetActiveKeyInput(), -1);
	SetActiveKeyInput(a);
	InitKeyInput();
	Check("key input active", "init : none", GetActiveKeyInput(), -1);
	Check("key input active", "restart : invalid", ReStartKeyInput(a), -1);
}

static void CheckKeyInputHandleString()
{
	const int h = MakeKeyInput(10, TRUE, FALSE, FALSE);
	const int s = MakeKeyInput(3, TRUE, FALSE, FALSE);
	char buffer[64] = {};

	// "a" + 全角 1 文字(3 バイト) + "b"
	const char* mixed = "a\xE3\x81\x82" "b";
	Check("key input string", "set", SetKeyInputString(mixed, h), 0);
	Check("key input string", "get", KeyStringIs(h, mixed), 1);
	Check("key input string", "cursor : end", GetKeyInputCursorPosition(h), 5);
	Check("key input string", "cursor : set return", SetKeyInputCursorPosition(1, h), 0);
	Check("key input string", "cursor : 1", GetKeyInputCursorPosition(h), 1);
	SetKeyInputCursorPosition(2, h);
	Check("key input string", "cursor : inside char", GetKeyInputCursorPosition(h), 4);
	SetKeyInputCursorPosition(100, h);
	Check("key input string", "cursor : over", GetKeyInputCursorPosition(h), 5);
	SetKeyInputCursorPosition(-3, h);
	Check("key input string", "cursor : minus", GetKeyInputCursorPosition(h), 0);

	int start = -9, end = -9;
	Check("key input string", "select : set", SetKeyInputSelectArea(1, 4, h), 0);
	Check("key input string", "select : get", GetKeyInputSelectArea(&start, &end, h), 0);
	Check("key input string", "select : start", start, 1);
	Check("key input string", "select : end", end, 4);
	SetKeyInputSelectArea(-1, 3, h);
	GetKeyInputSelectArea(&start, &end, h);
	Check("key input string", "select : one -1 : start", start, 0);
	Check("key input string", "select : one -1 : end", end, 4);
	SetKeyInputSelectArea(-1, -1, h);
	Check("key input string", "select : release", InputKeyInput_GetData(h)->SelectEnd, -1);
	start = -9;
	GetKeyInputSelectArea(&start, nullptr, h);
	Check("key input string", "select : released get", start, 0);

	Check("key input string", "draw start : 2", SetKeyInputDrawStartPos(2, h), 2);
	Check("key input string", "draw start : get", GetKeyInputDrawStartPos(h), 4);
	Check("key input string", "draw start : over", SetKeyInputDrawStartPos(100, h), 5);
	SetKeyInputString("x", h);
	Check("key input string", "draw start : shorter string", GetKeyInputDrawStartPos(h), 1);

	SetKeyInputString("abcdef", s);
	Check("key input string", "max : ascii", KeyStringIs(s, "abc"), 1);
	Check("key input string", "max : cursor", GetKeyInputCursorPosition(s), 3);
	SetKeyInputString("\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86\xE3\x81\x88", s);
	Check("key input string", "max : wide", KeyStringIs(s, "\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86"), 1);

	Check("key input string", "with len : set", SetKeyInputStringWithStrLen("abcdef", 2, h), 0);
	Check("key input string", "with len : ascii", KeyStringIs(h, "ab"), 1);
	SetKeyInputStringWithStrLen(mixed, 4, h);
	Check("key input string", "with len : wide", KeyStringIs(h, "a\xE3\x81\x82"), 1);

	Check("key input string", "set NULL", SetKeyInputString(nullptr, h), -1);
	Check("key input string", "get NULL", GetKeyInputString(nullptr, h), -1);
	Check("key input string", "set invalid", SetKeyInputString("a", -1), -1);
	Check("key input string", "get invalid", GetKeyInputString(buffer, -1), -1);
	Check("key input string", "select invalid", SetKeyInputSelectArea(0, 1, -1), -1);
	Check("key input string", "select get invalid", GetKeyInputSelectArea(&start, &end, -1), -1);
	Check("key input string", "draw start invalid", SetKeyInputDrawStartPos(0, -1), -1);
	Check("key input string", "draw start get invalid", GetKeyInputDrawStartPos(-1), -1);
	Check("key input string", "cursor invalid", SetKeyInputCursorPosition(0, -1), -1);
	Check("key input string", "cursor get invalid", GetKeyInputCursorPosition(-1), -1);

	// Shift_JIS : "a" + 全角 1 文字(2 バイト) + "b"
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS);
	SetKeyInputString("a\x82\xA0" "b", h);
	Check("key input string", "sjis : cursor end", GetKeyInputCursorPosition(h), 4);
	SetKeyInputCursorPosition(2, h);
	Check("key input string", "sjis : inside char", GetKeyInputCursorPosition(h), 3);

	// UTF-16 : 本家は、指定の位置をバイト数と比べる
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	SetKeyInputString(reinterpret_cast<const char*>(u"abc"), h);
	Check("key input string", "utf16 : cursor end", GetKeyInputCursorPosition(h), 3);
	SetKeyInputCursorPosition(2, h);
	Check("key input string", "utf16 : set 2", GetKeyInputCursorPosition(h), 1);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);

	InitKeyInput();
}

// 文字列を入れて、数値で取り出す( 1000 倍して比べる )
static long long KeyNumber(int handle, const char* text)
{
	SetKeyInputString(text, handle);
	return (long long)(GetKeyInputNumberToFloat(handle) * 1000.0f);
}

static void CheckKeyInputHandleNumber()
{
	const int h = MakeKeyInput(32, TRUE, FALSE, FALSE);
	const int s = MakeKeyInput(4, TRUE, FALSE, FALSE);

	Check("key input number", "set", SetKeyInputNumberToFloat(1.5f, h), 0);
	Check("key input number", "1.5", KeyStringIs(h, "1.500000"), 1);
	SetKeyInputNumberToFloat(-2.25f, h);
	Check("key input number", "-2.25", KeyStringIs(h, "-2.250000"), 1);
	SetKeyInputNumberToFloat(0.1f, h);
	Check("key input number", "0.1", KeyStringIs(h, "0.100000"), 1);
	SetKeyInputNumberToFloat(2.0f / 3.0f, h);
	Check("key input number", "2/3 : round up", KeyStringIs(h, "0.666667"), 1);
	SetKeyInputNumberToFloat(100.0f, h);
	Check("key input number", "100", KeyStringIs(h, "100.000000"), 1);
	SetKeyInputNumberToFloat(100.0f, s);
	Check("key input number", "max length", KeyStringIs(s, "100."), 1);

	Check("key input number", "get 3.5", KeyNumber(h, "3.5"), 3500);
	Check("key input number", "get 42abc", KeyNumber(h, "42abc"), 42000);
	Check("key input number", "get space -17", KeyNumber(h, "  -17"), -17000);
	Check("key input number", "get 1e3 (no dot)", KeyNumber(h, "1e3"), 1000);
	Check("key input number", "get 1.5e2", KeyNumber(h, "1.5e2"), 150000);
	Check("key input number", "get 1.2.3", KeyNumber(h, "1.2.3"), 0);
	Check("key input number", "get abc", KeyNumber(h, "abc"), 0);
	SetKeyInputString("99999999999", h);
	Check("key input number", "get over int", (long long)GetKeyInputNumberToFloat(h), 2147483648LL);

	Check("key input number", "set invalid", SetKeyInputNumberToFloat(1.0f, -1), -1);
	Check("key input number", "get invalid", (long long)GetKeyInputNumberToFloat(-1), -1);

	// 整数版
	Check("key input number", "int set", SetKeyInputNumber(12345, h), 0);
	Check("key input number", "int set : string", KeyStringIs(h, "12345"), 1);
	SetKeyInputNumber(-7, h);
	Check("key input number", "int set : minus", KeyStringIs(h, "-7"), 1);
	SetKeyInputNumber(0, h);
	Check("key input number", "int set : 0", KeyStringIs(h, "0"), 1);
	SetKeyInputNumber(123456, s);
	Check("key input number", "int set : max length", KeyStringIs(s, "1234"), 1);
	SetKeyInputNumber(-2147483647 - 1, h);
	Check("key input number", "int set : INT_MIN", KeyStringIs(h, "-2147483648"), 1);

	SetKeyInputString("3.9", h);
	Check("key input number", "int get : 3.9", GetKeyInputNumber(h), 3);
	SetKeyInputString("-3.9", h);
	Check("key input number", "int get : -3.9", GetKeyInputNumber(h), -3);
	SetKeyInputString("42abc", h);
	Check("key input number", "int get : 42abc", GetKeyInputNumber(h), 42);
	SetKeyInputString("  -17", h);
	Check("key input number", "int get : space -17", GetKeyInputNumber(h), -17);
	SetKeyInputString("1.5e2", h);
	Check("key input number", "int get : 1.5e2", GetKeyInputNumber(h), 150);
	SetKeyInputString("1e3", h);
	Check("key input number", "int get : 1e3 (no dot)", GetKeyInputNumber(h), 1);
	SetKeyInputString("abc", h);
	Check("key input number", "int get : abc", GetKeyInputNumber(h), 0);
	SetKeyInputString("99999999999", h);
	Check("key input number", "int get : over int (no dot)", GetKeyInputNumber(h), 2147483647);
	SetKeyInputString("99999999999.5", h);
	Check("key input number", "int get : over int (dot)", (long long)GetKeyInputNumber(h), -2147483648LL);
	SetKeyInputString("-99999999999.5", h);
	Check("key input number", "int get : under int (dot)", (long long)GetKeyInputNumber(h), -2147483648LL);
	Check("key input number", "int set invalid", SetKeyInputNumber(1, -1), -1);
	Check("key input number", "int get invalid", GetKeyInputNumber(-1), -1);
	InitKeyInput();
}

static void CheckKeyInputHandleSetting()
{
	const InputKeyInputSetting* setting = InputKeyInput_GetSetting();

	Check("key input setting", "reset all : normal str", ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_NORMAL_STR), 0);
	Check("key input setting", "default : normal str", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0xffffff);
	Check("key input setting", "set color", SetKeyInputStringColor2(DX_KEYINPSTRCOLOR_NORMAL_STR, 0x123456), 0);
	Check("key input setting", "set : value", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0x123456);
	ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_NORMAL_STR);
	Check("key input setting", "reset : value", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0xffffff);

	SetKeyInputStringColor2(DX_KEYINPSTRCOLOR_IME_MODE_STR, 1);
	ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_IME_MODE_STR);
	Check("key input setting", "reset : ime mode str", setting->Color[DX_KEYINPSTRCOLOR_IME_MODE_STR], 0xffff14);

	SetKeyInputStringColor2(DX_KEYINPSTRCOLOR_IME_STR_EDGE, 5);
	Check("key input setting", "edge : enabled", setting->ColorEnable[DX_KEYINPSTRCOLOR_IME_STR_EDGE], 1);
	ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_IME_STR_EDGE);
	Check("key input setting", "edge : reset disables", setting->ColorEnable[DX_KEYINPSTRCOLOR_IME_STR_EDGE], 0);

	Check("key input setting", "set color -1", SetKeyInputStringColor2(-1, 0), -1);
	Check("key input setting", "set color NUM", SetKeyInputStringColor2(DX_KEYINPSTRCOLOR_NUM, 0), -1);
	Check("key input setting", "reset color NUM", ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_NUM), -1);

	Check("key input setting", "brink time", SetKeyInputCursorBrinkTime(123), 0);
	Check("key input setting", "brink time : value", setting->CBrinkWait, 123);
	Check("key input setting", "brink flag", SetKeyInputCursorBrinkFlag(TRUE), 0);
	Check("key input setting", "brink flag : value", setting->CBrinkFlag, 1);
	Check("key input setting", "end chara mode", SetKeyInputStringEndCharaMode(DX_KEYINPSTR_ENDCHARAMODE_NOTCHANGE), 0);
	Check("key input setting", "end chara mode : value", setting->EndCharaMode, 1);
	SetKeyInputCursorBrinkTime(500);
	SetKeyInputCursorBrinkFlag(FALSE);
	SetKeyInputStringEndCharaMode(DX_KEYINPSTR_ENDCHARAMODE_OVERWRITE);

	// まとめて色を設定する（本家 SetKeyInputStringColor）
	const unsigned long long keep = (unsigned long long)-1;
	ResetKeyInputStringColor2(DX_KEYINPSTRCOLOR_IME_STR_EDGE);
	Check("key input color", "all : edge is disabled", setting->ColorEnable[DX_KEYINPSTRCOLOR_IME_STR_EDGE], 0);
	Check("key input color", "all : return", SetKeyInputStringColor(0x111111, 0x222222, 0x333333, 0x444444, 0x555555, 0x666666, 0x777777, 0x888888,
		0x999999, 0xaaaaaa, 0xbbbbbb, 0xcccccc, 0xdddddd, 0xeeeeee, 0x123456, 0x654321, 0xabcdef), 0);
	Check("key input color", "NmlStr : normal str", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0x111111);
	Check("key input color", "NmlStr : conv win str", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR], 0x111111);
	Check("key input color", "NmlCur", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_CURSOR], 0x222222);
	Check("key input color", "IMEStrBack", setting->Color[DX_KEYINPSTRCOLOR_IME_STR_BACK], 0x333333);
	Check("key input color", "IMECur", setting->Color[DX_KEYINPSTRCOLOR_IME_CURSOR], 0x444444);
	Check("key input color", "IMELine", setting->Color[DX_KEYINPSTRCOLOR_IME_LINE], 0x555555);
	Check("key input color", "IMESelectStr : select str back", setting->Color[DX_KEYINPSTRCOLOR_IME_SELECT_STR_BACK], 0x666666);
	Check("key input color", "IMESelectStr : conv win select str", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR], 0x666666);
	Check("key input color", "IMESelectStr : select str is not changed", setting->Color[DX_KEYINPSTRCOLOR_IME_SELECT_STR] != 0x666666 ? 1 : 0, 1);
	Check("key input color", "IMEModeStr", setting->Color[DX_KEYINPSTRCOLOR_IME_MODE_STR], 0x777777);
	Check("key input color", "NmlStrE : normal str edge", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR_EDGE], 0x888888);
	Check("key input color", "NmlStrE : conv win str edge", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_STR_EDGE], 0x888888);
	Check("key input color", "IMESelectStrE", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_SELECT_STR_EDGE], 0x999999);
	Check("key input color", "IMEModeStrE", setting->Color[DX_KEYINPSTRCOLOR_IME_MODE_STR_EDGE], 0xaaaaaa);
	Check("key input color", "IMESelectWinE", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE], 0xbbbbbb);
	Check("key input color", "IMESelectWinF", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK], 0xcccccc);
	Check("key input color", "SelectStrBackColor", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR_BACK], 0xdddddd);
	Check("key input color", "SelectStrColor", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR], 0xeeeeee);
	Check("key input color", "SelectStrEdgeColor", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR_EDGE], 0x123456);
	Check("key input color", "IMEStr", setting->Color[DX_KEYINPSTRCOLOR_IME_STR], 0x654321);
	Check("key input color", "IMEStrE", setting->Color[DX_KEYINPSTRCOLOR_IME_STR_EDGE], 0xabcdef);
	Check("key input color", "IMEStrE : edge is enabled", setting->ColorEnable[DX_KEYINPSTRCOLOR_IME_STR_EDGE], 1);

	// すべて -1：変えないものは変わらず、4 つは既定の色に戻る
	Check("key input color", "keep : return", SetKeyInputStringColor(keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep), 0);
	Check("key input color", "keep : normal str", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0x111111);
	Check("key input color", "keep : ime line", setting->Color[DX_KEYINPSTRCOLOR_IME_LINE], 0x555555);
	Check("key input color", "keep : conv win edge", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE], 0xbbbbbb);
	Check("key input color", "keep : ime str", setting->Color[DX_KEYINPSTRCOLOR_IME_STR], 0x654321);
	Check("key input color", "keep : conv win back is black", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_BACK], 0x000000);
	Check("key input color", "keep : select str back is white", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR_BACK], 0xffffff);
	Check("key input color", "keep : select str is black", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR], 0x000000);
	Check("key input color", "keep : select str edge is gray", setting->Color[DX_KEYINPSTRCOLOR_SELECT_STR_EDGE], 0x808080);

	// IMESelectWinE が -1 で IMEStrBack が指定されると、変換候補ウインドウの縁も同じ色になる
	SetKeyInputStringColor(keep, keep, 0x777777, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep);
	Check("key input color", "ime str back", setting->Color[DX_KEYINPSTRCOLOR_IME_STR_BACK], 0x777777);
	Check("key input color", "conv win edge follows ime str back", setting->Color[DX_KEYINPSTRCOLOR_IME_CONV_WIN_EDGE], 0x777777);

	// 下位 32 ビットを使う。32 ビットの全ビットが 1 でも「変えない」ではない
	SetKeyInputStringColor(0x1234500000abcdefULL, 0xffffffffULL, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep, keep);
	Check("key input color", "upper 32 bits are ignored", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_STR], 0xabcdef);
	Check("key input color", "0xffffffff is a color", setting->Color[DX_KEYINPSTRCOLOR_NORMAL_CURSOR], 0xffffffff);
	for (int colorIndex = 0; colorIndex < DX_KEYINPSTRCOLOR_NUM; colorIndex++) ResetKeyInputStringColor2(colorIndex);

	// 日本語入力の設定（本家は値を覚えるだけ。IME の使用は既定 FALSE）
	Check("ime setting", "use flag : default", GetUseIMEFlag(), 0);
	Check("ime setting", "use flag : set", SetUseIMEFlag(5), 0);
	Check("ime setting", "use flag : get", GetUseIMEFlag(), 5);
	Check("ime setting", "use flag : reset", SetUseIMEFlag(FALSE), 0);
	Check("ime setting", "use flag : get after reset", GetUseIMEFlag(), 0);
	Check("ime setting", "max length : default", setting->IMEInputMaxLength, 0);
	Check("ime setting", "max length : set", SetIMEInputStringMaxLength(7), 0);
	Check("ime setting", "max length : value", setting->IMEInputMaxLength, 7);
	Check("ime setting", "max length : reset", SetIMEInputStringMaxLength(0), 0);
	Check("ime setting", "max length : value after reset", setting->IMEInputMaxLength, 0);
	Check("ime setting", "sync : default", setting->IMEInputStringMaxLengthIMESync, 0);
	Check("ime setting", "sync : set", SetInputStringMaxLengthIMESync(TRUE), 0);
	Check("ime setting", "sync : value", setting->IMEInputStringMaxLengthIMESync, 1);
	Check("ime setting", "sync : reset", SetInputStringMaxLengthIMESync(FALSE), 0);
	Check("ime setting", "sync : value after reset", setting->IMEInputStringMaxLengthIMESync, 0);

	// IME の使用状態（本家 RefreshIMEFlag。キー入力ハンドルがあるあいだも使う）
	Check("ime enable", "use flag : on", SetUseIMEFlag(TRUE), 0);
	Check("ime enable", "use flag : enabled", Input_IME_IsEnabled(), 1);
	Check("ime enable", "use flag : off", SetUseIMEFlag(FALSE), 0);
	const int imeMulti = MakeKeyInput(4, FALSE, FALSE, FALSE);
	Check("ime enable", "make : normal handle enables", Input_IME_IsEnabled(), 1);
	const int imeSingle = MakeKeyInput(4, FALSE, TRUE, FALSE);
	Check("ime enable", "make : single char handle disables", Input_IME_IsEnabled(), 0);
	Check("ime enable", "active : normal handle", SetActiveKeyInput(imeMulti), 0);
	Check("ime enable", "active : normal handle enables", Input_IME_IsEnabled(), 1);
	Check("ime enable", "active : single char handle", SetActiveKeyInput(imeSingle), 0);
	Check("ime enable", "active : single char handle disables", Input_IME_IsEnabled(), 0);
	SetActiveKeyInput(imeMulti);
	Check("ime enable", "active : normal again", Input_IME_IsEnabled(), 1);
	Check("ime enable", "active : none", SetActiveKeyInput(-1), 0);
	Check("ime enable", "active : none disables", Input_IME_IsEnabled(), 0);
	Check("ime enable", "use flag keeps enabled", SetUseIMEFlag(TRUE), 0);
	Check("ime enable", "use flag keeps enabled : value", Input_IME_IsEnabled(), 1);
	Check("ime enable", "active : none keeps use flag", SetActiveKeyInput(-1), 0);
	Check("ime enable", "active : none keeps use flag : value", Input_IME_IsEnabled(), 1);
	SetUseIMEFlag(FALSE);
	DeleteKeyInput(imeMulti);
	DeleteKeyInput(imeSingle);

	// 入力中ではないときの日本語入力の関数
	const IMEINPUTDATA* imeData = GetIMEInputData();
	Check("ime input", "data : not composing", imeData == nullptr ? 1 : 0, 1);
	char imeMode[16] = "x";
	Check("ime input", "mode str : ime is off", GetIMEInputModeStr(imeMode), -1);
	Check("ime input", "mode str : buffer is kept", imeMode[0], 'x');
	Check("ime input", "mode str : NULL", GetIMEInputModeStr(nullptr), -1);
	Check("ime input", "set string : not composing", SetIMEInputString("abc"), 0);
	Check("ime input", "set string with len : not composing", SetIMEInputStringWithStrLen("abc", 2), 0);
	Check("ime input", "set string : NULL", SetIMEInputString(nullptr), -1);
	Check("ime input", "set string with len : NULL", SetIMEInputStringWithStrLen(nullptr, 2), -1);

	const int h = MakeKeyInput(8, TRUE, FALSE, FALSE);
	Check("key input setting", "draw area", SetKeyInputDrawArea(1, 2, 30, 40, h), 0);
	Check("key input setting", "draw area : valid", InputKeyInput_GetData(h)->DrawAreaValidFlag, 1);
	Check("key input setting", "draw area : x2", InputKeyInput_GetData(h)->DrawAreaX2, 30);
	Check("key input setting", "draw area : invalid", SetKeyInputDrawArea(1, 2, 3, 4, -1), -1);
	InitKeyInput();
}

static void CheckKeyInputHandle()
{
	const int prevFormat = GetUseCharCodeFormat();
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	CheckKeyInputHandleBasic();
	CheckKeyInputHandleActive();
	CheckKeyInputHandleString();
	CheckKeyInputHandleNumber();
	CheckKeyInputHandleSetting();
	ClearInputCharBuf();
	SetUseCharCodeFormat(prevFormat);
}


// ------------------------------------------------------------------------------------------------
// ジョイパッド：偽の装置に差し替えて確かめる( 実機は使わない )
// ------------------------------------------------------------------------------------------------
struct FakeJoypad
{
	int present;
	char guid[33];
	float axes[8];
	int axisNum;
	unsigned char buttons[32];
	int buttonNum;
	unsigned char hats[4];
	int hatNum;
	int failRead;				// 1:軸の読み取り中に切断されたことにする
};

static FakeJoypad g_Fake[INPUT_JOYPAD_ID_NUM];
static unsigned int g_FakeTime = 1000;

static int FakeIsPresent(int id) { return g_Fake[id].present; }
static const char* FakeGetGUID(int id) { return g_Fake[id].present ? g_Fake[id].guid : nullptr; }

static const float* FakeGetAxes(int id, int* count)
{
	*count = 0;
	if (g_Fake[id].failRead)
	{
		g_Fake[id].present = 0;
		Input_OnJoypadConnectionChange();
	}
	if (!g_Fake[id].present) return nullptr;
	*count = g_Fake[id].axisNum;
	return *count > 0 ? g_Fake[id].axes : nullptr;		// 数が 0 のときは、GLFW に合わせて nullptr にする

}

static const unsigned char* FakeGetButtons(int id, int* count)
{
	*count = 0;
	if (!g_Fake[id].present) return nullptr;
	*count = g_Fake[id].buttonNum;
	return *count > 0 ? g_Fake[id].buttons : nullptr;
}

static const unsigned char* FakeGetHats(int id, int* count)
{
	*count = 0;
	if (!g_Fake[id].present) return nullptr;
	*count = g_Fake[id].hatNum;
	return *count > 0 ? g_Fake[id].hats : nullptr;
}

static unsigned int FakeGetTimeMs(void) { return g_FakeTime; }

static const char* const FAKE_XINPUT_GUID = "78696e70757401000000000000000000";
static const char* const FAKE_DS4_GUID = "030000004c050000c405000000000000";
static const char* const FAKE_NAME_GUID = "05000000546573742050616400000000";

static void ConnectFake(int id, const char* guid, int buttonNum)
{
	std::memset(&g_Fake[id], 0, sizeof(g_Fake[id]));
	g_Fake[id].present = 1;
	std::memcpy(g_Fake[id].guid, guid, 33);
	g_Fake[id].buttonNum = buttonNum;
	g_Fake[id].axisNum = 6;
	g_Fake[id].hatNum = 1;
}

// GLFW( win32_joystick.c )と同じ式で、XInput の値を軸の値にする
static void SetFakeXInputAxes(int id, int lx, int ly, int rx, int ry, int lt, int rt)
{
	g_Fake[id].axes[0] = (lx + 0.5f) / 32767.5f;
	g_Fake[id].axes[1] = -(ly + 0.5f) / 32767.5f;
	g_Fake[id].axes[2] = (rx + 0.5f) / 32767.5f;
	g_Fake[id].axes[3] = -(ry + 0.5f) / 32767.5f;
	g_Fake[id].axes[4] = lt / 127.5f - 1.f;
	g_Fake[id].axes[5] = rt / 127.5f - 1.f;
}

// 時刻を進めてから読み取る
static XINPUT_STATE ReadFakeXInput(int inputType)
{
	g_FakeTime++;
	XINPUT_STATE state;
	std::memset(&state, 0xcc, sizeof(state));
	GetJoypadXInputState(inputType, &state);
	return state;
}

static int PressedBits(const XINPUT_STATE& state)
{
	int bits = 0;
	for (int i = 0; i < 16; i++)
	{
		if (state.Buttons[i] != 0) bits |= 1 << i;
	}
	return bits;
}

static int IsAllZero(const XINPUT_STATE& state)
{
	const unsigned char* bytes = reinterpret_cast<const unsigned char*>(&state);
	for (size_t i = 0; i < sizeof(state); i++)
	{
		if (bytes[i] != 0) return 0;
	}
	return 1;
}

static void CheckJoypadList()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	Check("joypad list", "ReSetupJoypad return", ReSetupJoypad(), 0);
	Check("joypad list", "no pad : num", GetJoypadNum(), 0);
	Check("joypad list", "no pad : button num", GetJoypadButtonNum(DX_INPUT_PAD1), -1);

	// 装置の番号が後ろでも、XInput が PAD1 になる
	ConnectFake(0, FAKE_DS4_GUID, 14);
	ConnectFake(2, FAKE_XINPUT_GUID, 10);
	ConnectFake(15, FAKE_NAME_GUID, 12);
	Check("joypad list", "before ReSetupJoypad : num", GetJoypadNum(), 0);
	ReSetupJoypad();
	Check("joypad list", "num", GetJoypadNum(), 3);
	Check("joypad list", "PAD1 button num ( XInput )", GetJoypadButtonNum(DX_INPUT_PAD1), 16);
	Check("joypad list", "PAD2 button num", GetJoypadButtonNum(DX_INPUT_PAD2), 14);
	Check("joypad list", "PAD3 button num", GetJoypadButtonNum(DX_INPUT_PAD3), 12);
	Check("joypad list", "KEY_PAD1 button num", GetJoypadButtonNum(DX_INPUT_KEY_PAD1), 16);
	Check("joypad list", "PAD1 is XInput", CheckJoypadXInput(DX_INPUT_PAD1), TRUE);
	Check("joypad list", "PAD2 is XInput", CheckJoypadXInput(DX_INPUT_PAD2), FALSE);
	Check("joypad list", "PAD1 type", GetJoypadType(DX_INPUT_PAD1), DX_PADTYPE_XBOX_ONE);
	Check("joypad list", "PAD2 type", GetJoypadType(DX_INPUT_PAD2), DX_PADTYPE_DUAL_SHOCK_4);
	Check("joypad list", "PAD3 type", GetJoypadType(DX_INPUT_PAD3), DX_PADTYPE_OTHER);

	const int badTypes[] = { 0, DX_INPUT_PAD4, DX_INPUT_KEY };
	for (int type : badTypes)
	{
		Check("joypad error", "GetJoypadButtonNum", GetJoypadButtonNum(type), -1);
		Check("joypad error", "CheckJoypadXInput", CheckJoypadXInput(type), -1);
		Check("joypad error", "GetJoypadType", GetJoypadType(type), -1);
	}

	for (int i = 0; i < INPUT_JOYPAD_ID_NUM; i++) ConnectFake(i, FAKE_NAME_GUID, 12);
	ReSetupJoypad();
	Check("joypad list", "16 pads : num", GetJoypadNum(), 16);
	Check("joypad list", "16 pads : PAD16 button num", GetJoypadButtonNum(DX_INPUT_PAD16), 12);
}

static void CheckJoypadType()
{
	static const struct { const char* guid; int type; } table[] =
	{
		{ "030000005e0400008e02000000000000", DX_PADTYPE_XBOX_360 },
		{ "030000005e040000ff02000000000000", DX_PADTYPE_XBOX_ONE },
		{ "030000004c0500006802000000000000", DX_PADTYPE_DUAL_SHOCK_3 },
		{ "030000004c050000c405000000000000", DX_PADTYPE_DUAL_SHOCK_4 },
		{ "030000004c050000cc09000000000000", DX_PADTYPE_DUAL_SHOCK_4 },
		{ "030000004c050000e60c000000000000", DX_PADTYPE_DUAL_SENSE },
		{ "030000007e0500000620000000000000", DX_PADTYPE_SWITCH_JOY_CON_L },
		{ "030000007e0500000720000000000000", DX_PADTYPE_SWITCH_JOY_CON_R },
		{ "030000007e0500000920000000000000", DX_PADTYPE_SWITCH_PRO_CTRL },
		{ "030000000d0f0000c100000000000000", DX_PADTYPE_SWITCH_HORI_PAD },
		{ "030000000d0f0000dc00000000000000", DX_PADTYPE_SWITCH_HORI_PAD },
		{ "03000000341200007856000000000000", DX_PADTYPE_OTHER },
	};
	for (const auto& entry : table)
	{
		std::memset(g_Fake, 0, sizeof(g_Fake));
		ConnectFake(0, entry.guid, 12);
		ReSetupJoypad();
		Check("joypad type", entry.guid, GetJoypadType(DX_INPUT_PAD1), entry.type);
	}
}

static void CheckJoypadXInputState()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_XINPUT_GUID, 10);
	ConnectFake(1, FAKE_DS4_GUID, 14);
	ReSetupJoypad();

	SetFakeXInputAxes(0, 12345, -23456, -1, 32767, 0, 255);
	XINPUT_STATE state = ReadFakeXInput(DX_INPUT_PAD1);
	Check("xinput state", "ThumbLX", state.ThumbLX, 12345);
	Check("xinput state", "ThumbLY", state.ThumbLY, -23456);
	Check("xinput state", "ThumbRX", state.ThumbRX, -1);
	Check("xinput state", "ThumbRY", state.ThumbRY, 32767);
	Check("xinput state", "LeftTrigger", state.LeftTrigger, 0);
	Check("xinput state", "RightTrigger", state.RightTrigger, 255);
	Check("xinput state", "no button", PressedBits(state), 0);

	static const int buttonTable[10] =
	{
		XINPUT_BUTTON_A, XINPUT_BUTTON_B, XINPUT_BUTTON_X, XINPUT_BUTTON_Y,
		XINPUT_BUTTON_LEFT_SHOULDER, XINPUT_BUTTON_RIGHT_SHOULDER, XINPUT_BUTTON_BACK, XINPUT_BUTTON_START,
		XINPUT_BUTTON_LEFT_THUMB, XINPUT_BUTTON_RIGHT_THUMB,
	};
	for (int i = 0; i < 10; i++)
	{
		std::memset(g_Fake[0].buttons, 0, sizeof(g_Fake[0].buttons));
		g_Fake[0].buttons[i] = 1;
		state = ReadFakeXInput(DX_INPUT_PAD1);
		Check("xinput state", "one button ( bits )", PressedBits(state), 1 << buttonTable[i]);
	}
	std::memset(g_Fake[0].buttons, 0, sizeof(g_Fake[0].buttons));

	// ハットのビット( 上:1 右:2 下:4 左:8 )
	static const int hatTable[4] = { XINPUT_BUTTON_DPAD_UP, XINPUT_BUTTON_DPAD_RIGHT, XINPUT_BUTTON_DPAD_DOWN, XINPUT_BUTTON_DPAD_LEFT };
	for (int i = 0; i < 4; i++)
	{
		g_Fake[0].hats[0] = (unsigned char)(1 << i);
		state = ReadFakeXInput(DX_INPUT_PAD1);
		Check("xinput state", "one direction ( bits )", PressedBits(state), 1 << hatTable[i]);
	}
	g_Fake[0].hats[0] = 1 | 2;
	state = ReadFakeXInput(DX_INPUT_PAD1);
	Check("xinput state", "up right ( bits )", PressedBits(state), (1 << XINPUT_BUTTON_DPAD_UP) | (1 << XINPUT_BUTTON_DPAD_RIGHT));
	g_Fake[0].hats[0] = 0;

	// 全部の値が、元に戻る
	int stickNg = 0;
	for (int v = -32768; v <= 32767; v++)
	{
		SetFakeXInputAxes(0, v, v, v, v, 0, 0);
		state = ReadFakeXInput(DX_INPUT_PAD1);
		if (state.ThumbLX != v || state.ThumbLY != v || state.ThumbRX != v || state.ThumbRY != v) stickNg++;
	}
	Check("xinput round trip", "stick : NG values", stickNg, 0);
	int triggerNg = 0;
	for (int v = 0; v <= 255; v++)
	{
		SetFakeXInputAxes(0, 0, 0, 0, 0, v, 255 - v);
		state = ReadFakeXInput(DX_INPUT_PAD1);
		if (state.LeftTrigger != v || state.RightTrigger != 255 - v) triggerNg++;
	}
	Check("xinput round trip", "trigger : NG values", triggerNg, 0);

	// 同じ 1 ミリ秒の間は、前の値のまま
	SetFakeXInputAxes(0, 100, 0, 0, 0, 0, 0);
	ReadFakeXInput(DX_INPUT_PAD1);
	SetFakeXInputAxes(0, 200, 0, 0, 0, 0, 0);
	const int sameResult = GetJoypadXInputState(DX_INPUT_PAD1, &state);
	Check("xinput time", "same msec : return", sameResult, 0);
	Check("xinput time", "same msec : old value", state.ThumbLX, 100);
	state = ReadFakeXInput(DX_INPUT_PAD1);
	Check("xinput time", "next msec : new value", state.ThumbLX, 200);

	Check("xinput error", "NULL ( XInput pad )", GetJoypadXInputState(DX_INPUT_PAD1, nullptr), 0);
	const int badTypes[] = { DX_INPUT_PAD2, DX_INPUT_PAD3 };		// XInput でないパッドと、範囲外
	for (int type : badTypes)
	{
		std::memset(&state, 0xcc, sizeof(state));
		const int result = GetJoypadXInputState(type, &state);
		Check("xinput error", "return", result, -1);
		Check("xinput error", "output is filled with 0", IsAllZero(state), 1);
		Check("xinput error", "NULL", GetJoypadXInputState(type, nullptr), -1);
	}
}

static void CheckJoypadConnection()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_XINPUT_GUID, 10);
	ReSetupJoypad();

	// 通知が無ければ、ProcessMessage では調べ直さない
	ConnectFake(1, FAKE_DS4_GUID, 14);
	ProcessMessage();
	Check("joypad connect", "no notice : num", GetJoypadNum(), 1);

	Input_OnJoypadConnectionChange();
	Check("joypad connect", "notice, before ProcessMessage", GetJoypadNum(), 1);
	ProcessMessage();
	Check("joypad connect", "notice, after ProcessMessage", GetJoypadNum(), 2);

	// 読み取り中の切断：値は 0 になり、次の ProcessMessage で数が減る
	SetFakeXInputAxes(0, 1000, 0, 0, 0, 0, 0);
	XINPUT_STATE state = ReadFakeXInput(DX_INPUT_PAD1);
	Check("joypad connect", "before disconnect : ThumbLX", state.ThumbLX, 1000);
	g_Fake[0].failRead = 1;
	g_FakeTime++;
	const int result = GetJoypadXInputState(DX_INPUT_PAD1, &state);
	Check("joypad connect", "disconnect while reading : return", result, 0);
	Check("joypad connect", "disconnect while reading : all 0", IsAllZero(state), 1);
	Check("joypad connect", "disconnect, before ProcessMessage", GetJoypadNum(), 2);
	ProcessMessage();
	Check("joypad connect", "disconnect, after ProcessMessage", GetJoypadNum(), 1);
	Check("joypad connect", "remaining pad moves to PAD1", GetJoypadType(DX_INPUT_PAD1), DX_PADTYPE_DUAL_SHOCK_4);
}

// キーを押した・離したことにする( dik の 0x80 は、拡張キー )
static void SendKey(WPARAM vk, int dik, bool isDown)
{
	LPARAM param = 1 | ((LPARAM)(dik & 0x7f) << 16);
	if (dik & 0x80) param |= (LPARAM)1 << 24;
	if (!isDown) param |= (LPARAM)0xC0000000u;
	SendInputMessage(isDown ? WM_KEYDOWN : WM_KEYUP, vk, param);
}

// 時刻を進めてから読み取る
static DINPUT_JOYSTATE ReadFakeDInput(int inputType)
{
	g_FakeTime++;
	DINPUT_JOYSTATE state;
	std::memset(&state, 0xcc, sizeof(state));
	GetJoypadDirectInputState(inputType, &state);
	return state;
}

static int ReadFakeInput(int inputType)
{
	g_FakeTime++;
	return GetJoypadInputState(inputType);
}

// -32768 ～ 32767 の値を、GLFW の XInput 以外の軸の値にする
static float OtherAxis(int v)
{
	return (v + 0.5f) / 32767.5f;
}

static void CheckPOVCenter(const char* name, const DINPUT_JOYSTATE& state, int first)
{
	int count = 0;
	for (int i = first; i < 4; i++)
	{
		if (state.POV[i] == 0xffffffffu) count++;
	}
	Check("dinput pov", name, count, 4 - first);
}

// 期待値は、本家の式で、デッドゾーン 0.35( XInput は 11468 / 21299、トリガーは 89 / 166 )
static void CheckJoypadConvertXInput()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_XINPUT_GUID, 10);
	ReSetupJoypad();

	SetFakeXInputAxes(0, 20000, 20000, 25000, -15000, 172, 255);
	DINPUT_JOYSTATE state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "X", state.X, 400);
	Check("dinput xinput", "Y ( up is minus )", state.Y, -400);
	Check("dinput xinput", "Rx", state.Rx, 635);
	Check("dinput xinput", "Ry", state.Ry, 165);
	Check("dinput xinput", "Z ( 500 - 1000 )", state.Z, -500);
	Check("dinput xinput", "Rz", state.Rz, 0);
	CheckPOVCenter("no direction", state, 0);

	SetFakeXInputAxes(0, -20000, -20000, 0, 0, 255, 89);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "X ( minus )", state.X, -400);
	Check("dinput xinput", "Y ( minus )", state.Y, 400);
	Check("dinput xinput", "Z ( left only )", state.Z, 1000);

	SetFakeXInputAxes(0, 32767, 32767, -32768, -32768, 89, 172);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "X ( 32767 )", state.X, 1000);
	Check("dinput xinput", "Y ( 32767 )", state.Y, -1000);
	Check("dinput xinput", "Rx ( -32768 )", state.Rx, -1000);
	Check("dinput xinput", "Ry ( -32768 )", state.Ry, 1000);
	Check("dinput xinput", "Z ( right only )", state.Z, -500);

	SetFakeXInputAxes(0, 11468, -11468, 0, 0, 0, 0);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "X ( dead zone )", state.X, 0);
	Check("dinput xinput", "Y ( dead zone )", state.Y, 0);

	SetFakeXInputAxes(0, 0, 0, 0, 0, 0, 0);
	g_Fake[0].buttons[0] = 1;		// A
	g_Fake[0].buttons[7] = 1;		// START
	g_Fake[0].hats[0] = 1 | 2;		// 右上
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "Buttons[0] ( A )", state.Buttons[0], 128);
	Check("dinput xinput", "Buttons[7] ( START )", state.Buttons[7], 128);
	Check("dinput xinput", "Buttons[1]", state.Buttons[1], 0);
	Check("dinput xinput", "POV[0] ( up right )", state.POV[0], 4500);
	CheckPOVCenter("POV[1] - POV[3]", state, 1);
	Check("input state", "XInput A, START, up right", ReadFakeInput(DX_INPUT_PAD1), PAD_INPUT_UP | PAD_INPUT_RIGHT | (1 << 4) | (1 << 11));

	SetFakeXInputAxes(0, 20000, 20000, 25000, -15000, 0, 0);
	g_FakeTime++;
	int x = -100, y = -100;
	GetJoypadAnalogInputRight(&x, &y, DX_INPUT_PAD1);
	Check("analog right", "XInput : x = Rx", x, 635);
	Check("analog right", "XInput : y = Ry", y, 165);

	// 読み取れないときは、POV だけが入力なしになる( 本家と同じ )
	g_Fake[0].failRead = 1;
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput xinput", "read failed : X is kept", state.X, 400);
	CheckPOVCenter("read failed", state, 0);
}

// XInput 以外は、本家の WinMM の式( デッドゾーン 11468、有効範囲 21300 )
static void CheckJoypadConvertOther()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_DS4_GUID, 32);
	g_Fake[0].axisNum = 8;
	g_Fake[0].hatNum = 4;
	ReSetupJoypad();

	const int values[8] = { 22000, -22000, 32767, -32768, 11468, -1, -32768, 32767 };
	for (int i = 0; i < 8; i++) g_Fake[0].axes[i] = OtherAxis(values[i]);
	DINPUT_JOYSTATE state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput other", "X", state.X, 494);
	Check("dinput other", "Y", state.Y, -494);
	Check("dinput other", "Z ( max )", state.Z, 1000);
	Check("dinput other", "Rx ( lowest )", state.Rx, -1000);
	Check("dinput other", "Ry ( dead zone )", state.Ry, 0);
	Check("dinput other", "Rz ( 0x7fff )", state.Rz, 0);
	Check("dinput other", "Slider[0]", state.Slider[0], 0);
	Check("dinput other", "Slider[1]", state.Slider[1], 65535);

	int x = -100, y = -100;
	GetJoypadAnalogInput(&x, &y, DX_INPUT_PAD1);
	Check("analog", "x", x, 494);
	Check("analog", "y", y, -494);
	GetJoypadAnalogInputRight(&x, &y, DX_INPUT_PAD1);
	Check("analog right", "other : x = Z", x, 1000);
	Check("analog right", "other : y = Rz", y, 0);

	for (int i = 0; i < 8; i++) g_Fake[0].axes[i] = OtherAxis(0);
	static const struct { int hat; long long pov; int input; } hatTable[] =
	{
		{ 1, 0, PAD_INPUT_UP }, { 3, 4500, PAD_INPUT_UP | PAD_INPUT_RIGHT },
		{ 2, 9000, PAD_INPUT_RIGHT }, { 6, 13500, PAD_INPUT_RIGHT | PAD_INPUT_DOWN },
		{ 4, 18000, PAD_INPUT_DOWN }, { 12, 22500, PAD_INPUT_DOWN | PAD_INPUT_LEFT },
		{ 8, 27000, PAD_INPUT_LEFT }, { 9, 31500, PAD_INPUT_LEFT | PAD_INPUT_UP },
	};
	for (const auto& entry : hatTable)
	{
		g_Fake[0].hats[0] = (unsigned char)entry.hat;
		state = ReadFakeDInput(DX_INPUT_PAD1);
		Check("dinput pov", "POV[0]", state.POV[0], entry.pov);
		Check("input state", "hat", ReadFakeInput(DX_INPUT_PAD1), entry.input);
	}
	g_Fake[0].hats[0] = 0;
	g_Fake[0].hats[3] = 2;
	Check("pov state", "POV 0 ( center )", GetJoypadPOVState(DX_INPUT_PAD1, 0), -1);
	Check("pov state", "POV 3", GetJoypadPOVState(DX_INPUT_PAD1, 3), 9000);
	Check("pov state", "POV 4", GetJoypadPOVState(DX_INPUT_PAD1, 4), -1);
	Check("pov state", "POV -1", GetJoypadPOVState(DX_INPUT_PAD1, -1), -1);
	Check("pov state", "PAD2", GetJoypadPOVState(DX_INPUT_PAD2, 0), -1);
	g_Fake[0].hats[3] = 0;

	// ボタン 24 番目までが、ビット 4 ～ 27 になる
	g_Fake[0].buttons[23] = 1;
	g_Fake[0].buttons[24] = 1;
	g_Fake[0].buttons[31] = 1;
	Check("input state", "button 23 is bit 27", ReadFakeInput(DX_INPUT_PAD1), 1 << 27);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput other", "Buttons[31]", state.Buttons[31], 128);

	// 軸、ボタン、ハットが無い装置
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_NAME_GUID, 0);
	g_Fake[0].axisNum = 0;
	g_Fake[0].hatNum = 0;
	ReSetupJoypad();
	Check("dinput empty", "num", GetJoypadNum(), 1);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dinput empty", "X", state.X, 0);
	CheckPOVCenter("empty device", state, 0);

	std::memset(&state, 0xcc, sizeof(state));
	Check("dinput error", "return", GetJoypadDirectInputState(DX_INPUT_PAD2, &state), -1);
	Check("dinput error", "X", state.X, 0);
	CheckPOVCenter("error", state, 0);
	Check("dinput error", "NULL", GetJoypadDirectInputState(DX_INPUT_PAD1, nullptr), -1);
}

static void CheckJoypadKeyAndAll()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_DS4_GUID, 14);
	ConnectFake(1, FAKE_NAME_GUID, 12);
	ReSetupJoypad();
	for (int i = 0; i < 6; i++)
	{
		g_Fake[0].axes[i] = OtherAxis(0);
		g_Fake[1].axes[i] = OtherAxis(0);
	}

	Check("hit key all", "no input ( key, pad )", CheckHitKeyAll(DX_CHECKINPUT_KEY | DX_CHECKINPUT_PAD), 0);
	g_Fake[1].buttons[0] = 1;
	Check("hit key all", "PAD2 button", CheckHitKeyAll(DX_CHECKINPUT_PAD), -1);
	Check("hit key all", "key only", CheckHitKeyAll(DX_CHECKINPUT_KEY), 0);

	SendKey('Z', KEY_INPUT_Z, true);
	Check("hit key all", "key is checked before pad", CheckHitKeyAll(DX_CHECKINPUT_KEY | DX_CHECKINPUT_PAD), KEY_INPUT_Z);
	Check("key to pad", "default Z ( KEY_PAD1 )", ReadFakeInput(DX_INPUT_KEY_PAD1), PAD_INPUT_A);
	Check("key to pad", "PAD1 without key", ReadFakeInput(DX_INPUT_PAD1), 0);
	Check("key to pad", "KEY only uses PAD1 map", ReadFakeInput(DX_INPUT_KEY), PAD_INPUT_A);
	Check("key to pad", "PAD2 has no map", ReadFakeInput(DX_INPUT_KEY | DX_INPUT_PAD2), 1 << 4);
	g_Fake[1].buttons[0] = 0;
	Check("key to pad", "PAD3 ( out of range ) + key", ReadFakeInput(DX_INPUT_KEY | DX_INPUT_PAD3), 0);

	// PAD1 の、初期の割り当てが無いビット( 20 )で確かめて、後で戻す
	SetJoypadInputToKeyInput(DX_INPUT_PAD1, 1 << 20, -1, -1, -1, KEY_INPUT_Z);
	Check("key to pad", "4th key", ReadFakeInput(DX_INPUT_KEY_PAD1), PAD_INPUT_A | (1 << 20));
	ReSetupJoypad();
	Check("key to pad", "kept after ReSetupJoypad", ReadFakeInput(DX_INPUT_KEY_PAD1), PAD_INPUT_A | (1 << 20));
	SetJoypadInputToKeyInput(DX_INPUT_PAD1, 1 << 20, -1);
	Check("key to pad", "removed", ReadFakeInput(DX_INPUT_KEY_PAD1), PAD_INPUT_A);
	Check("key to pad", "out of range return", SetJoypadInputToKeyInput(0, PAD_INPUT_A, KEY_INPUT_Z), 0);
	SendKey('Z', KEY_INPUT_Z, false);

	SendKey(VK_LEFT, KEY_INPUT_LEFT, true);
	int x = -100, y = -100;
	GetJoypadAnalogInput(&x, &y, DX_INPUT_KEY_PAD1);
	Check("analog key", "left : x", x, -1000);
	Check("analog key", "left : y", y, 0);
	Check("key to pad", "default left arrow", ReadFakeInput(DX_INPUT_KEY_PAD1), PAD_INPUT_LEFT);
	GetJoypadAnalogInput(&x, &y, DX_INPUT_PAD1);
	Check("analog key", "without key : x", x, 0);
	SendKey(VK_NUMPAD6, KEY_INPUT_NUMPAD6, true);
	GetJoypadAnalogInput(&x, &y, DX_INPUT_KEY_PAD1);
	Check("analog key", "left + right : right wins", x, 1000);
	SendKey(VK_NUMPAD6, KEY_INPUT_NUMPAD6, false);
	SendKey(VK_LEFT, KEY_INPUT_LEFT, false);

	SendKey(VK_UP, KEY_INPUT_UP, true);
	SendKey(VK_NUMPAD2, KEY_INPUT_NUMPAD2, true);
	GetJoypadAnalogInput(&x, &y, DX_INPUT_KEY);
	Check("analog key", "up + down : up wins", y, -1000);
	SendKey(VK_NUMPAD2, KEY_INPUT_NUMPAD2, false);
	SendKey(VK_UP, KEY_INPUT_UP, false);

	x = -100;
	GetJoypadAnalogInput(&x, nullptr, DX_INPUT_PAD3);
	Check("analog error", "x is 0", x, 0);
	Check("input state", "out of range", ReadFakeInput(DX_INPUT_PAD3), 0);
}

// 設定した値と取得した値が同じかを、100 万倍した整数で確かめる
static long long Micro(double v)
{
	return (long long)(v * 1000000.0 + (v < 0 ? -0.5 : 0.5));
}

// DirectInput 形式の左スティックの X を読む
static int ReadDeadZoneX(int inputType)
{
	return ReadFakeDInput(inputType).X;
}

// 期待値は、本家の式
static void CheckJoypadDeadZone()
{
	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_XINPUT_GUID, 10);
	ConnectFake(1, FAKE_DS4_GUID, 14);
	ReSetupJoypad();
	SetFakeXInputAxes(0, 20000, 0, 0, 0, 172, 0);
	for (int i = 0; i < 6; i++) g_Fake[1].axes[i] = OtherAxis(0);
	g_Fake[1].axes[0] = OtherAxis(20000);		// 0 ～ 65535 では 52768

	Check("dead zone", "default all x1000000", Micro(GetJoypadDefaultDeadZoneAll()), 350000);
	Check("dead zone", "PAD1 default", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 350000);
	Check("dead zone", "PAD2 default", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 350000);
	Check("dead zone", "XInput X at 0.35", ReadDeadZoneX(DX_INPUT_PAD1), 400);
	Check("dead zone", "other X at 0.35", ReadDeadZoneX(DX_INPUT_PAD2), 400);

	// 個別の設定
	Check("dead zone", "set return", SetJoypadDeadZone(DX_INPUT_PAD1, 0.5), 0);
	Check("dead zone", "PAD1 after set", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 500000);
	Check("dead zone", "PAD2 not changed", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 350000);
	Check("dead zone", "default not changed", Micro(GetJoypadDefaultDeadZoneAll()), 350000);
	Check("dead zone", "XInput X at 0.5", ReadDeadZoneX(DX_INPUT_PAD1), 220);
	Check("dead zone", "XInput Z at 0.5 ( trigger 172 )", ReadFakeDInput(DX_INPUT_PAD1).Z, 351);
	SetJoypadDeadZone(DX_INPUT_KEY | DX_INPUT_PAD2, 0.25);
	Check("dead zone", "with DX_INPUT_KEY", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 250000);
	Check("dead zone", "other X at 0.25", ReadDeadZoneX(DX_INPUT_PAD2), 480);

	// 範囲外の値は収める
	SetJoypadDeadZone(DX_INPUT_PAD1, -0.5);
	Check("dead zone", "clamp low", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 0);
	Check("dead zone", "XInput X at 0.0", ReadDeadZoneX(DX_INPUT_PAD1), 610);
	SetJoypadDeadZone(DX_INPUT_PAD1, 1.5);
	Check("dead zone", "clamp high", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 1000000);
	Check("dead zone", "XInput X at 1.0", ReadDeadZoneX(DX_INPUT_PAD1), 0);

	// 1.0 でも、端の値は ±1000( 0 で割らないことも確かめる )
	SetFakeXInputAxes(0, 32767, -32768, 32767, -32768, 255, 0);
	DINPUT_JOYSTATE state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("dead zone", "1.0 XInput max X", state.X, 1000);
	Check("dead zone", "1.0 XInput min Y ( reversed )", state.Y, 1000);
	Check("dead zone", "1.0 XInput trigger", state.Z, 0);
	SetJoypadDeadZone(DX_INPUT_PAD2, 1.0);
	g_Fake[1].axes[0] = OtherAxis(32767);
	g_Fake[1].axes[1] = OtherAxis(-32768);
	g_Fake[1].axes[2] = OtherAxis(20000);
	state = ReadFakeDInput(DX_INPUT_PAD2);
	Check("dead zone", "1.0 other max X", state.X, 1000);
	Check("dead zone", "1.0 other min Y", state.Y, -1000);
	Check("dead zone", "1.0 other middle Z", state.Z, 0);

	// 番号が範囲外
	Check("dead zone", "out of range set", SetJoypadDeadZone(DX_INPUT_PAD3, 0.5), 0);
	Check("dead zone", "key only set", SetJoypadDeadZone(DX_INPUT_KEY, 0.5), 0);
	Check("dead zone", "out of range get", Micro(GetJoypadDeadZone(DX_INPUT_PAD3)), -1000000);
	Check("dead zone", "key only get", Micro(GetJoypadDeadZone(DX_INPUT_KEY)), -1000000);

	// 整数の値( 切り捨て )が同じなら、個別の設定は値だけ変わって、一括の設定が効くまま
	ReSetupJoypad();
	Check("dead zone", "after ReSetupJoypad PAD1", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 350000);
	Check("dead zone", "after ReSetupJoypad PAD2", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 350000);
	SetJoypadDeadZone(DX_INPUT_PAD1, 0.350005);		// 0.35 と同じ 22937
	Check("dead zone", "same integer : value updated", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 350005);
	SetJoypadDeadZone(DX_INPUT_PAD2, 0.25);
	Check("dead zone", "set all return", SetJoypadDefaultDeadZoneAll(0.5), 0);
	Check("dead zone", "all : default", Micro(GetJoypadDefaultDeadZoneAll()), 500000);
	Check("dead zone", "all : same integer pad follows", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 500000);
	Check("dead zone", "all : changed pad is kept", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 250000);

	// 一括の設定は、整数の値が同じなら、取得する値も変えない
	SetJoypadDefaultDeadZoneAll(0.500005);			// 0.5 と同じ 32768
	Check("dead zone", "all same integer : not updated", Micro(GetJoypadDefaultDeadZoneAll()), 500000);

	// 再セットアップでは、全体の既定値は残り、個別の設定は消える
	ReSetupJoypad();
	Check("dead zone", "ReSetup keeps default", Micro(GetJoypadDefaultDeadZoneAll()), 500000);
	Check("dead zone", "ReSetup resets pad", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 500000);
	SetJoypadDefaultDeadZoneAll(2.0);
	Check("dead zone", "all : clamp high", Micro(GetJoypadDefaultDeadZoneAll()), 1000000);
	Check("dead zone", "all : cleared pad follows", Micro(GetJoypadDeadZone(DX_INPUT_PAD2)), 1000000);
	SetJoypadDefaultDeadZoneAll(-1.0);
	Check("dead zone", "all : clamp low", Micro(GetJoypadDefaultDeadZoneAll()), 0);

	// 読み取り口を解除して設定し直しても、既定値は残る
	SetJoypadDefaultDeadZoneAll(0.2);
	InputJoypadBackend current;
	Input_GetJoypadBackend(&current);
	Input_SetJoypadBackend(nullptr);
	Check("dead zone", "no backend : default", Micro(GetJoypadDefaultDeadZoneAll()), 200000);
	Input_SetJoypadBackend(&current);
	Check("dead zone", "set backend again : pad", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 200000);

	// 元に戻す
	SetJoypadDefaultDeadZoneAll(0.35);
	Check("dead zone", "restored", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 350000);
}

// 偽の軸の種類
static int g_FakeKinds[40];
static int g_FakeKindNum = 0;

static int FakeGetAxisKinds(int /*id*/, int* kinds, int maxNum)
{
	for (int i = 0; i < g_FakeKindNum && i < maxNum; i++) kinds[i] = g_FakeKinds[i];
	return g_FakeKindNum;
}

// 軸の種類を設定してから、パッドを調べ直す
static void SetFakeKinds(const int* kinds, int num)
{
	for (int i = 0; i < num && i < 40; i++) g_FakeKinds[i] = kinds[i];
	g_FakeKindNum = num;
	ReSetupJoypad();
}

// 期待値は、本家の式( デッドゾーン 0.35。±20000 は ±400。スライダーは 値 + 32768 )
static void CheckJoypadAxisKinds()
{
	InputJoypadBackend base;
	Input_GetJoypadBackend(&base);
	InputJoypadBackend withKinds = base;
	withKinds.GetAxisKinds = FakeGetAxisKinds;

	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_DS4_GUID, 14);
	g_FakeKindNum = 0;
	Input_SetJoypadBackend(&withKinds);

	// 軸が欠けた機器( X、Y、Rz、スライダー )
	const int kinds1[] = { INPUT_JOYPAD_AXIS_X, INPUT_JOYPAD_AXIS_Y, INPUT_JOYPAD_AXIS_RZ, INPUT_JOYPAD_AXIS_SLIDER };
	g_Fake[0].axisNum = 4;
	g_Fake[0].axes[0] = OtherAxis(20000);
	g_Fake[0].axes[1] = OtherAxis(-20000);
	g_Fake[0].axes[2] = OtherAxis(20000);
	g_Fake[0].axes[3] = OtherAxis(-20000);
	SetFakeKinds(kinds1, 4);
	DINPUT_JOYSTATE state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("axis kind", "X", state.X, 400);
	Check("axis kind", "Y", state.Y, -400);
	Check("axis kind", "Rz ( 3rd axis )", state.Rz, 400);
	Check("axis kind", "Slider[0] ( 4th axis, no dead zone )", state.Slider[0], 12768);
	Check("axis kind", "Z is not used", state.Z, 0);
	Check("axis kind", "Rx is not used", state.Rx, 0);

	// 数が合わないときは、仮の順
	SetFakeKinds(kinds1, 3);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("axis kind", "count mismatch : Z", state.Z, 400);
	Check("axis kind", "count mismatch : Rx", state.Rx, -400);
	Check("axis kind", "count mismatch : Rz", state.Rz, 0);

	// 分からないときも、仮の順
	SetFakeKinds(kinds1, 0);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("axis kind", "unknown : Z", state.Z, 400);
	Check("axis kind", "unknown : Slider[0]", state.Slider[0], 0);

	// スライダーは 2 つまで( 3 つ目は使わない )
	const int kinds2[] = { INPUT_JOYPAD_AXIS_RX, INPUT_JOYPAD_AXIS_SLIDER, INPUT_JOYPAD_AXIS_SLIDER, INPUT_JOYPAD_AXIS_SLIDER };
	g_Fake[0].axes[1] = OtherAxis(1000);
	g_Fake[0].axes[2] = OtherAxis(2000);
	g_Fake[0].axes[3] = OtherAxis(3000);
	SetFakeKinds(kinds2, 4);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("axis kind", "sliders : Rx", state.Rx, 400);
	Check("axis kind", "sliders : Slider[0]", state.Slider[0], 33768);
	Check("axis kind", "sliders : Slider[1]", state.Slider[1], 34768);
	Check("axis kind", "sliders : X is not used", state.X, 0);

	// XInput のパッドは、軸の種類を使わない
	ConnectFake(0, FAKE_XINPUT_GUID, 10);
	SetFakeXInputAxes(0, 20000, 0, 0, 0, 0, 0);
	const int kinds3[] = { 5, 4, 3, 2, 1, 0 };
	SetFakeKinds(kinds3, 6);
	state = ReadFakeDInput(DX_INPUT_PAD1);
	Check("axis kind", "XInput : X", state.X, 400);
	Check("axis kind", "XInput : Rz", state.Rz, 0);

	Input_SetJoypadBackend(&base);
}

static void CheckJoypad()
{
	InputJoypadBackend realBackend;
	const int hasReal = Input_GetJoypadBackend(&realBackend);
	Check("joypad backend", "real backend is set", hasReal, 1);
	printf("joypad real: num = %d\n", GetJoypadNum());		// つないだ実機の数( 目で確かめる )
	for (int i = 1; i <= GetJoypadNum(); i++)
	{
		printf("joypad real: PAD%d buttons %d xinput %d type %d\n", i, GetJoypadButtonNum(i), CheckJoypadXInput(i), GetJoypadType(i));
	}

	Input_SetJoypadBackend(nullptr);
	Check("joypad backend", "none : num", GetJoypadNum(), 0);
	Check("joypad backend", "none : button num", GetJoypadButtonNum(DX_INPUT_PAD1), -1);
	Check("joypad backend", "none : ReSetupJoypad", ReSetupJoypad(), -1);

	std::memset(g_Fake, 0, sizeof(g_Fake));
	const InputJoypadBackend fake = { FakeIsPresent, FakeGetGUID, FakeGetAxes, FakeGetButtons, FakeGetHats, FakeGetTimeMs };
	Input_SetJoypadBackend(&fake);

	CheckJoypadList();
	CheckJoypadType();
	CheckJoypadXInputState();
	CheckJoypadConnection();
	CheckJoypadConvertXInput();
	CheckJoypadConvertOther();
	CheckJoypadKeyAndAll();
	CheckJoypadDeadZone();
	CheckJoypadAxisKinds();

	Input_SetJoypadBackend(hasReal ? &realBackend : nullptr);
}

// ------------------------------------------------------------------------------------------------
// ReSetupInputSystem( 本家は、状態をゼロに戻して、設定は残す )
// ------------------------------------------------------------------------------------------------
static void CheckReSetupInput()
{
	InputJoypadBackend realBackend;
	const int hasReal = Input_GetJoypadBackend(&realBackend);

	std::memset(g_Fake, 0, sizeof(g_Fake));
	ConnectFake(0, FAKE_DS4_GUID, 14);
	const InputJoypadBackend fake = { FakeIsPresent, FakeGetGUID, FakeGetAxes, FakeGetButtons, FakeGetHats, FakeGetTimeMs };
	Input_SetJoypadBackend(&fake);

	// 残すもの：既定のデッドゾーン、キーの割り当て
	const double prevDefaultDeadZone = GetJoypadDefaultDeadZoneAll();
	SetJoypadDefaultDeadZoneAll(0.2);
	SetJoypadInputToKeyInput(DX_INPUT_PAD1, 1 << 20, KEY_INPUT_Z);

	// 戻すもの：ホイール、マウスのログ、パッドの一覧、個別のデッドゾーン
	GetMouseWheelRotVolF(TRUE);
	GetMouseHWheelRotVolF(TRUE);
	ClearMouseLog();
	SendWheel(WM_MOUSEWHEEL, 240);
	SendWheel(WM_MOUSEHWHEEL, 120);
	SendInputMessage(WM_LBUTTONDOWN, MK_LBUTTON, 0);
	SendInputMessage(WM_LBUTTONUP, 0, 0);
	Check("re setup input", "before : wheel", GetMouseWheelRotVol(FALSE), 2);
	Check("re setup input", "before : horizontal wheel", GetMouseHWheelRotVol(FALSE), 1);
	Check("re setup input", "before : mouse log", GetMouseInputLog(nullptr, nullptr, nullptr, FALSE), 0);
	Check("re setup input", "before : pad num", GetJoypadNum(), 1);
	SetJoypadDeadZone(DX_INPUT_PAD1, 0.6);
	Check("re setup input", "before : PAD1 dead zone x1000000", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 600000);

	ConnectFake(1, FAKE_XINPUT_GUID, 10);		// 調べ直しの通知は出さない
	Check("re setup input", "new pad is not found yet", GetJoypadNum(), 1);

	Check("re setup input", "return", ReSetupInputSystem(), 0);

	Check("re setup input", "wheel is cleared", GetMouseWheelRotVol(FALSE), 0);
	Check("re setup input", "horizontal wheel is cleared", GetMouseHWheelRotVol(FALSE), 0);
	Check("re setup input", "mouse log is cleared", GetMouseInputLog(nullptr, nullptr, nullptr, FALSE), -1);
	Check("re setup input", "pad num is updated", GetJoypadNum(), 2);
	Check("re setup input", "XInput pad comes first", CheckJoypadXInput(DX_INPUT_PAD1), 1);
	Check("re setup input", "PAD1 dead zone returns to default", Micro(GetJoypadDeadZone(DX_INPUT_PAD1)), 200000);
	Check("re setup input", "default dead zone is kept", Micro(GetJoypadDefaultDeadZoneAll()), 200000);

	SendKey('Z', KEY_INPUT_Z, true);
	Check("re setup input", "key map is kept", ReadFakeInput(DX_INPUT_KEY_PAD1) & (1 << 20), 1 << 20);
	SendKey('Z', KEY_INPUT_Z, false);

	// 後始末：戻す前に、割り当てと既定値を元に戻す
	SetJoypadInputToKeyInput(DX_INPUT_PAD1, 1 << 20, -1);
	SetJoypadDefaultDeadZoneAll(prevDefaultDeadZone);
	std::memset(g_Fake, 0, sizeof(g_Fake));
	Input_SetJoypadBackend(hasReal ? &realBackend : nullptr);

	// 読み取り口が無いときも、戻り値は 0
	Input_SetJoypadBackend(nullptr);
	Check("re setup input", "no joypad backend : return", ReSetupInputSystem(), 0);
	Check("re setup input", "no joypad backend : pad num", GetJoypadNum(), 0);
	Input_SetJoypadBackend(hasReal ? &realBackend : nullptr);
}

// ------------------------------------------------------------------------------------------------
// 入力ハンドルの編集( ProcessActKeyInput。期待値は本家の式 )。クリップボードの中身は書き換わる
// ------------------------------------------------------------------------------------------------
static void TypeText(const char* text)
{
	for (; *text != 0; text++) StockInputChar(*text);
}

// 制御コードや UTF-16 の単位を入れて、すぐに処理する
static void EditKey(int code)
{
	InputString_StockUTF16((unsigned short)code);
	ProcessActKeyInput();
}

static int MakeActive(int maxLength, int newLine, const char* text)
{
	const int h = MakeKeyInput(maxLength, TRUE, FALSE, FALSE, FALSE, newLine);
	SetActiveKeyInput(h);
	SetKeyInputString(text, h);
	return h;
}

static int CursorOf(int handle)
{
	const InputKeyInputData* data = InputKeyInput_GetData(handle);
	return data != nullptr ? data->Point : -999;
}

static long long SelectOf(int handle)
{
	const InputKeyInputData* data = InputKeyInput_GetData(handle);
	return data != nullptr ? (long long)data->SelectStart * 1000 + data->SelectEnd : -999999;
}

static void CheckKeyInputEditBasic()
{
	const int h = MakeActive(10, FALSE, "");
	TypeText("abc");
	Check("key edit", "return", ProcessActKeyInput(), 0);
	Check("key edit", "type", KeyStringIs(h, "abc"), 1);
	EditKey(CTRL_CODE_LEFT);
	TypeText("X");
	ProcessActKeyInput();
	Check("key edit", "left, insert", KeyStringIs(h, "abXc"), 1);
	Check("key edit", "left, insert : cursor", CursorOf(h), 3);
	EditKey(CTRL_CODE_BS);
	Check("key edit", "backspace", KeyStringIs(h, "abc"), 1);
	EditKey(CTRL_CODE_DEL);
	Check("key edit", "delete", KeyStringIs(h, "ab"), 1);
	EditKey(CTRL_CODE_HOME);
	Check("key edit", "home", CursorOf(h), 0);
	EditKey(CTRL_CODE_RIGHT);
	Check("key edit", "right", CursorOf(h), 1);
	EditKey(CTRL_CODE_END);
	Check("key edit", "end", CursorOf(h), 2);
	EditKey(CTRL_CODE_TAB);
	Check("key edit", "tab is ignored", KeyStringIs(h, "ab"), 1);

	TypeText("z");
	ProcessMessage();
	Check("key edit", "ProcessMessage", KeyStringIs(h, "abz"), 1);
	InitKeyInput();
}

// 左 Shift を押す・離す。
// GLFW は、ウィンドウがアクティブなときに Windows のキー状態で Shift が押されていないと、離したことにする。
// メッセージを送るだけではキー状態が変わらないので、SetKeyboardState で合わせる
static void SendShift(bool isDown)
{
	BYTE state[256] = {};
	GetKeyboardState(state);
	state[VK_SHIFT] = state[VK_LSHIFT] = isDown ? 0x80 : 0;
	if (!isDown) state[VK_RSHIFT] = 0;
	SetKeyboardState(state);
	SendKey(VK_SHIFT, KEY_INPUT_LSHIFT, isDown);
}

static void CheckKeyInputEditSelect()
{
	// 終わったら元に戻すので、Windows のキー状態を覚える
	BYTE prevState[256] = {};
	GetKeyboardState(prevState);

	const int h = MakeActive(10, FALSE, "abcdef");
	SendShift(true);
	EditKey(CTRL_CODE_LEFT);
	EditKey(CTRL_CODE_LEFT);
	SendShift(false);
	Check("key edit select", "shift + left", SelectOf(h), 6004);
	EditKey(CTRL_CODE_COPY);
	EditKey(CTRL_CODE_RIGHT);
	Check("key edit select", "right clears", SelectOf(h), -1001);
	EditKey(CTRL_CODE_PASTE);
	Check("key edit select", "copy, paste", KeyStringIs(h, "abcdeeff"), 1);
	SendShift(true);
	EditKey(CTRL_CODE_LEFT);
	EditKey(CTRL_CODE_LEFT);
	SendShift(false);
	EditKey(CTRL_CODE_CUT);
	Check("key edit select", "cut", KeyStringIs(h, "abcdef"), 1);
	EditKey(CTRL_CODE_PASTE);
	Check("key edit select", "paste after cut", KeyStringIs(h, "abcdeeff"), 1);

	SetKeyInputString("abc", h);
	SendKey(VK_CONTROL, KEY_INPUT_LCONTROL, true);
	SendShift(true);
	EditKey(CTRL_CODE_HOME);
	SendShift(false);
	SendKey(VK_CONTROL, KEY_INPUT_LCONTROL, false);
	Check("key edit select", "ctrl + shift + home", SelectOf(h), 3000);
	TypeText("q");
	ProcessActKeyInput();
	Check("key edit select", "type over selection", KeyStringIs(h, "q"), 1);

	// 改行できない入力に貼り付けると、改行は除く
	const int m = MakeActive(10, TRUE, "a\r\nb");
	SetKeyInputSelectArea(0, 4, m);
	EditKey(CTRL_CODE_COPY);
	const int s = MakeActive(10, FALSE, "");
	EditKey(CTRL_CODE_PASTE);
	Check("key edit select", "paste without new line", KeyStringIs(s, "ab"), 1);
	InitKeyInput();
	SetKeyboardState(prevState);
}

static void CheckKeyInputEditLines()
{
	const int h = MakeActive(20, TRUE, "abcd\nef\nghij");
	EditKey(CTRL_CODE_UP);
	Check("key edit lines", "up : short line", CursorOf(h), 7);
	EditKey(CTRL_CODE_UP);
	Check("key edit lines", "up", CursorOf(h), 2);
	EditKey(CTRL_CODE_UP);
	Check("key edit lines", "up : top", CursorOf(h), 2);
	EditKey(CTRL_CODE_DOWN);
	Check("key edit lines", "down : short line", CursorOf(h), 7);
	EditKey(CTRL_CODE_DOWN);
	Check("key edit lines", "down", CursorOf(h), 10);
	EditKey(CTRL_CODE_DOWN);
	Check("key edit lines", "down : bottom", CursorOf(h), 10);
	EditKey(CTRL_CODE_HOME);
	Check("key edit lines", "home", CursorOf(h), 8);
	EditKey(CTRL_CODE_BS);
	Check("key edit lines", "backspace new line", KeyStringIs(h, "abcd\nefghij"), 1);
	EditKey(CTRL_CODE_CR);
	Check("key edit lines", "enter", KeyStringIs(h, "abcd\nef\nghij"), 1);
	Check("key edit lines", "enter : still editing", CheckKeyInput(h), 0);
	InitKeyInput();
}

static void CheckKeyInputEditEnd()
{
	int h = MakeActive(10, FALSE, "");
	TypeText("a\rb");
	ProcessActKeyInput();
	Check("key edit end", "enter", CheckKeyInput(h), 1);
	Check("key edit end", "enter : active", GetActiveKeyInput(), -1);
	Check("key edit end", "enter : string", KeyStringIs(h, "a"), 1);
	Check("key edit end", "rest stays in buffer", GetInputChar(TRUE), 'b');
	ClearInputCharBuf();

	h = MakeActive(10, FALSE, "a");
	EditKey(CTRL_CODE_ESC);
	Check("key edit end", "escape", CheckKeyInput(h), 2);

	h = MakeKeyInput(10, FALSE, FALSE, FALSE);
	SetActiveKeyInput(h);
	EditKey(CTRL_CODE_ESC);
	Check("key edit end", "escape : cancel invalid", CheckKeyInput(h), 0);
	Check("key edit end", "escape : cancel invalid, active", GetActiveKeyInput(), h);
	InitKeyInput();
}

static void CheckKeyInputEditFilter()
{
	int h = MakeKeyInput(10, TRUE, FALSE, TRUE);
	SetActiveKeyInput(h);
	TypeText("-1.2.3-a");
	ProcessActKeyInput();
	Check("key edit filter", "number only", KeyStringIs(h, "-1.23"), 1);

	h = MakeKeyInput(10, TRUE, TRUE, FALSE);
	SetActiveKeyInput(h);
	TypeText("a");
	InputString_StockUTF16(0x3042);
	ProcessActKeyInput();
	Check("key edit filter", "single only", KeyStringIs(h, "a"), 1);

	h = MakeKeyInput(10, TRUE, FALSE, FALSE, TRUE);
	SetActiveKeyInput(h);
	TypeText("a");
	InputString_StockUTF16(0x3042);
	ProcessActKeyInput();
	Check("key edit filter", "double only", KeyStringIs(h, "\xe3\x81\x82"), 1);
	InitKeyInput();
}

static void CheckKeyInputEditMax()
{
	int h = MakeActive(3, FALSE, "abc");
	TypeText("d");
	ProcessActKeyInput();
	Check("key edit max", "overwrite : end", KeyStringIs(h, "abd"), 1);
	EditKey(CTRL_CODE_HOME);
	TypeText("X");
	ProcessActKeyInput();
	Check("key edit max", "overwrite : head", KeyStringIs(h, "Xab"), 1);

	SetKeyInputStringEndCharaMode(DX_KEYINPSTR_ENDCHARAMODE_NOTCHANGE);
	h = MakeActive(3, FALSE, "abc");
	TypeText("d");
	ProcessActKeyInput();
	Check("key edit max", "not change : end", KeyStringIs(h, "abc"), 1);
	EditKey(CTRL_CODE_HOME);
	TypeText("X");
	ProcessActKeyInput();
	Check("key edit max", "not change : head", KeyStringIs(h, "Xab"), 1);
	SetKeyInputStringEndCharaMode(DX_KEYINPSTR_ENDCHARAMODE_OVERWRITE);

	// サロゲートペア( 2 単位 )。最大長ちょうどで消す
	h = MakeActive(4, FALSE, "a\xf0\x9f\x98\x80" "b");
	EditKey(CTRL_CODE_LEFT);
	EditKey(CTRL_CODE_LEFT);
	Check("key edit max", "surrogate : left", CursorOf(h), 1);
	EditKey(CTRL_CODE_DEL);
	Check("key edit max", "surrogate : delete", KeyStringIs(h, "ab"), 1);
	SetKeyInputString("ab\xf0\x9f\x98\x80", h);
	EditKey(CTRL_CODE_BS);
	Check("key edit max", "surrogate : backspace", KeyStringIs(h, "ab"), 1);

	h = MakeActive(1, FALSE, "");
	InputString_StockUTF16(0xd83d);
	Check("key edit max", "surrogate : half", ProcessActKeyInput(), 0);
	InputString_StockUTF16(0xde00);
	ProcessActKeyInput();
	Check("key edit max", "surrogate : longer than max", KeyStringIs(h, ""), 1);
	InitKeyInput();
}

static void CheckKeyInputEdit()
{
	const int prevFormat = GetUseCharCodeFormat();
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	ClearInputCharBuf();
	CheckKeyInputEditBasic();
	CheckKeyInputEditSelect();
	CheckKeyInputEditLines();
	CheckKeyInputEditEnd();
	CheckKeyInputEditFilter();
	CheckKeyInputEditMax();
	ClearInputCharBuf();
	SetUseCharCodeFormat(prevFormat);
}


// 乱数( 期待値は、本家の式を別に計算した値 )。グローバルの乱数の状態は書き換わる
static void CheckRandGlobal()
{
	Check("rand", "SRand return", SRand(1234), 0);
	Check("rand", "MT 1st (seed 1234)", GetMersenneTwisterRand(), 3307127570LL);
	Check("rand", "MT 2nd", GetMersenneTwisterRand(), 39586550LL);
	SRand(1234);
	Check("rand", "GetRand(9999) 1st", GetRand(9999), 7700);
	Check("rand", "GetRand(9999) 2nd", GetRand(9999), 92);
	SRand(1234);
	for (int i = 0; i < 1000; i++) GetMersenneTwisterRand();
	Check("rand", "MT 1001st", GetMersenneTwisterRand(), 1753673388LL);
}

static void CheckRandHandle()
{
	SRand(1234);
	const uintptr_t handle = CreateRandHandle(1234);
	Check("rand handle", "create", handle != 0 ? 1 : 0, 1);
	if (handle == 0) return;
	Check("rand handle", "MT 1st", GetMersenneTwisterRandHandle(handle), 3307127570LL);
	Check("rand handle", "GetRandHandle(9999) 2nd", GetRandHandle(handle, 9999), 92);
	for (int i = 2; i < 1000; i++) GetMersenneTwisterRandHandle(handle);
	Check("rand handle", "MT 1001st", GetMersenneTwisterRandHandle(handle), 1753673388LL);
	Check("rand handle", "global is not advanced", GetMersenneTwisterRand(), 3307127570LL);

	Check("rand handle", "SRandHandle return", SRandHandle(handle, 1234), 0);
	Check("rand handle", "MT 1st after SRandHandle", GetMersenneTwisterRandHandle(handle), 3307127570LL);

	const uintptr_t zero = CreateRandHandle(0);
	if (zero != 0) Check("rand handle", "seed 0 is used as is", GetMersenneTwisterRandHandle(zero), 477480905LL);

	// 初期値を省くと、GetRand( 0x7fffffff ) の値が初期値になる
	SRand(1234);
	const uintptr_t autoSeed = CreateRandHandle();
	const long long globalNext = GetMersenneTwisterRand();
	Check("rand handle", "default seed uses 1 global value", globalNext, 39586550LL);
	if (autoSeed != 0) Check("rand handle", "default seed MT 1st", GetMersenneTwisterRandHandle(autoSeed), 2550140414LL);

	Check("rand handle", "delete", DeleteRandHandle(handle), 0);
	DeleteRandHandle(zero);
	DeleteRandHandle(autoSeed);
	Check("rand handle", "SRandHandle(0)", SRandHandle(0, 1), -1);
	Check("rand handle", "GetRandHandle(0)", GetRandHandle(0, 10), -1);
	Check("rand handle", "DeleteRandHandle(0)", DeleteRandHandle(0), 0);
}

static void CheckRand()
{
	CheckRandGlobal();
	CheckRandHandle();
	SRand(GetNowCount());
}


// 高精度カウンタと電池の残量( 周波数は 10 億 )
static void CheckTimeConvert()
{
	Check("time", "frequency", (long long)GetSysPerformanceFrequency(), 1000000000LL);
	Check("time", "to sec ( truncate )", (long long)ConvSysPerformanceCountToSeconds(1999999999ULL), 1);
	Check("time", "to msec ( truncate )", (long long)ConvSysPerformanceCountToMilliSeconds(1999999999ULL), 1999);
	Check("time", "to usec ( truncate )", (long long)ConvSysPerformanceCountToMicroSeconds(1999999999ULL), 1999999);
	Check("time", "to nsec", (long long)ConvSysPerformanceCountToNanoSeconds(1999999999ULL), 1999999999LL);
	Check("time", "from sec", (long long)ConvSecondsToSysPerformanceCount(3), 3000000000LL);
	Check("time", "from msec", (long long)ConvMilliSecondsToSysPerformanceCount(1999), 1999000000LL);
	Check("time", "from usec", (long long)ConvMicroSecondsToSysPerformanceCount(1999999), 1999999000LL);
	Check("time", "from nsec", (long long)ConvNanoSecondsToSysPerformanceCount(1999999999ULL), 1999999999LL);

	// 掛け算を先にすると 64 ビットを超える大きい値
	const unsigned long long big = 18000000000123456789ULL;
	Check("time big", "to msec", (long long)ConvSysPerformanceCountToMilliSeconds(big), 18000000000123LL);
	Check("time big", "to usec", (long long)ConvSysPerformanceCountToMicroSeconds(big), 18000000000123456LL);
	Check("time big", "to nsec", ConvSysPerformanceCountToNanoSeconds(big) == big ? 1 : 0, 1);
	Check("time big", "from msec", ConvMilliSecondsToSysPerformanceCount(18000000000123ULL) == 18000000000123000000ULL ? 1 : 0, 1);
	Check("time big", "from usec", ConvMicroSecondsToSysPerformanceCount(18000000000123456ULL) == 18000000000123456000ULL ? 1 : 0, 1);
	Check("time big", "from nsec", ConvNanoSecondsToSysPerformanceCount(big) == big ? 1 : 0, 1);
}

static void CheckTime()
{
	CheckTimeConvert();

	const unsigned long long start = GetNowSysPerformanceCount();
	WaitTimer(50);
	const unsigned long long end = GetNowSysPerformanceCount();
	const unsigned long long elapsed = ConvSysPerformanceCountToMilliSeconds(end - start);
	Check("time", "counter : 50 msec wait ( 50 - 999 )", elapsed >= 50 && elapsed < 1000 ? 1 : 0, 1);

	const int battery = GetBatteryLifePercent();
	printf("time: battery = %d\n", battery);
	Check("time", "battery range ( -1 - 100 )", battery >= -1 && battery <= 100 ? 1 : 0, 1);
}


// SleepThread、CRC32、クリップボード。クリップボードの中身は書き換わる
static void CheckSleepAndCRC()
{
	const unsigned long long start = GetNowSysPerformanceCount();
	Check("sleep", "return", SleepThread(50), 0);
	const unsigned long long elapsed = ConvSysPerformanceCountToMilliSeconds(GetNowSysPerformanceCount() - start);
	Check("sleep", "50 msec ( 45 - 999 )", elapsed >= 45 && elapsed < 1000 ? 1 : 0, 1);
	Check("sleep", "minus is 0", SleepThread(-1000), 0);

	// 期待値は、一般的な CRC-32 の値
	Check("crc32", "123456789", HashCRC32("123456789", 9), 3421780262LL);
	Check("crc32", "a", HashCRC32("a", 1), 3904355907LL);
	Check("crc32", "empty", HashCRC32("a", 0), 0);
	Check("crc32", "NULL", HashCRC32(nullptr, 4), 0);
}

static void CheckClipboardUTF8()
{
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	char buffer[64] = {};
	Check("clipboard", "set", SetClipboardText("abc"), 0);
	Check("clipboard", "size", GetClipboardText(nullptr), 4);
	Check("clipboard", "get", GetClipboardText(buffer), 0);
	Check("clipboard", "get string", std::strcmp(buffer, "abc") == 0 ? 1 : 0, 1);

	std::memset(buffer, 'z', sizeof(buffer));
	Check("clipboard", "short buffer", GetClipboardText(buffer, 3), 0);
	Check("clipboard", "short buffer string", std::strcmp(buffer, "ab") == 0 && buffer[3] == 'z' ? 1 : 0, 1);

	Check("clipboard", "set NULL", SetClipboardText(nullptr), -1);
	Check("clipboard", "set NULL keeps text", GetClipboardText(nullptr), 4);

	Check("clipboard", "with len", SetClipboardTextWithStrLen("abcdef", 2), 0);
	GetClipboardText(buffer);
	Check("clipboard", "with len string", std::strcmp(buffer, "ab") == 0 ? 1 : 0, 1);
	Check("clipboard", "with len NULL", SetClipboardTextWithStrLen(nullptr, 2), -1);

	// 日本語( U+3042 U+3044 )
	SetClipboardText("\xe3\x81\x82\xe3\x81\x84");
	Check("clipboard", "japanese size", GetClipboardText(nullptr), 7);
}

static void CheckClipboardOtherFormat()
{
	// 直前に入れた U+3042 U+3044 を、ほかの形式で読む
	char buffer[64] = {};
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS);
	Check("clipboard", "shift jis size", GetClipboardText(nullptr), 5);
	GetClipboardText(buffer);
	Check("clipboard", "shift jis string", std::strcmp(buffer, "\x82\xa0\x82\xa2") == 0 ? 1 : 0, 1);

	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE);
	Check("clipboard", "utf16 size", GetClipboardText(nullptr), 6);
	const char utf16[6] = { 0x42, 0x30, 0x44, 0x30, 0, 0 };
	Check("clipboard", "utf16 with len", SetClipboardTextWithStrLen(utf16, 1), 0);
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	GetClipboardText(buffer);
	Check("clipboard", "utf16 with len string", std::strcmp(buffer, "\xe3\x81\x82") == 0 ? 1 : 0, 1);
}

static void CheckMinorSystem()
{
	const int prevFormat = GetUseCharCodeFormat();
	CheckSleepAndCRC();
	CheckClipboardUTF8();
	CheckClipboardOtherFormat();
	SetUseCharCodeFormat(prevFormat);
}


// INI の読み取りの確認用の内容
static const char g_IniText[] =
	"; comment\r\n"
	"[Window]\r\n"
	"Width=640\r\n"
	"Height = 480\r\n"
	"Title=  Hello World  \r\n"
	"Note=a;b \"q\"\r\n"
	"Empty=\r\n"
	"My Key=1\r\n"
	"Neg=-25abc\r\n"
	"Big=99999999999\r\n"
	"Small=-99999999999\r\n"
	"Text=abc\r\n"
	"[Sound]\r\n"
	"Volume=80\r\n";
static const size_t g_IniSize = sizeof(g_IniText) - 1;


// 文字列の取得の戻り値と内容を確かめる( buffer は '#' で埋めてから呼ぶ )
static void CheckIniString(const char* name, const char* app, const char* key, size_t bytes, int expectedResult, const char* expected, size_t expectedBytes)
{
	char buffer[256];
	std::memset(buffer, '#', sizeof(buffer));
	const int result = GetPrivateProfileStringDxForMem(app, key, "none", buffer, bytes, g_IniText, g_IniSize);
	Check("ini return", name, result, expectedResult);
	Check("ini string", name, std::memcmp(buffer, expected, expectedBytes) == 0 ? 1 : 0, 1);
	Check("ini no overrun", name, buffer[bytes] == '#' ? 1 : 0, 1);
}


static int IniInt(const char* key)
{
	return GetPrivateProfileIntDxForMem("Window", key, 7, g_IniText, g_IniSize);
}


static void CheckIniValue()
{
	CheckIniString("value", "Window", "Width", 64, 3, "640", 4);
	CheckIniString("space before equal", "Window", "Height", 64, 3, "480", 4);
	CheckIniString("trailing space remains", "Window", "Title", 64, 13, "Hello World  ", 14);
	CheckIniString("semicolon and quote remain", "Window", "Note", 64, 7, "a;b \"q\"", 8);
	CheckIniString("empty value", "Window", "Empty", 64, 0, "", 1);
	CheckIniString("key with space", "Window", "My Key", 64, 4, "none", 5);
	CheckIniString("key before space", "Window", "My", 64, 4, "none", 5);
	CheckIniString("case sensitive key", "Window", "width", 64, 4, "none", 5);
	CheckIniString("case sensitive section", "window", "Width", 64, 4, "none", 5);
	CheckIniString("key in other section", "Window", "Volume", 64, 4, "none", 5);
	CheckIniString("last section", "Sound", "Volume", 64, 2, "80", 3);
	CheckIniString("short buffer", "Window", "Width", 3, 2, "64", 3);
	CheckIniString("short buffer default", "Nothing", "Width", 3, 2, "no", 3);
	CheckIniString("terminator only", "Window", "Width", 1, 0, "", 1);
	CheckIniString("no buffer", "Nothing", "Width", 0, 0, "#", 1);
}


static void CheckIniList()
{
	CheckIniString("section list", nullptr, nullptr, 64, 13, "Window\0Sound\0", 14);
	CheckIniString("section list cut", nullptr, nullptr, 8, 6, "Window\0", 8);
	// 本家通り、この場合の戻り値はバッファの大きさ
	CheckIniString("section list one name", nullptr, nullptr, 9, 9, "Window\0", 8);
	CheckIniString("key list", "Window", nullptr, 128, 49, "Width\0Height\0Title\0Note\0Empty\0Neg\0Big\0Small\0Text\0", 50);
	CheckIniString("key list cut", "Window", nullptr, 6, 4, "Widt\0", 6);
	CheckIniString("key list one name", "Window", nullptr, 8, 7, "Width\0", 7);
}


static void CheckIniNumber()
{
	Check("ini int", "value", IniInt("Width"), 640);
	Check("ini int", "minus with text", IniInt("Neg"), -25);
	Check("ini int", "over max", IniInt("Big"), INT_MAX);
	Check("ini int", "under min", IniInt("Small"), INT_MIN);
	Check("ini int", "not number", IniInt("Text"), 0);
	Check("ini int", "empty value", IniInt("Empty"), 7);
	Check("ini int", "no key", IniInt("Nothing"), 7);
	Check("ini int", "null key", IniInt(nullptr), 7);
}


static void CheckIniFormat()
{
	char buffer[64] = {};

	// UTF-8 の BOM があれば、指定より優先する
	const char bom[] = "\xef\xbb\xbf[A]\nk=5\n";
	Check("ini format", "utf8 bom", GetPrivateProfileIntDxForMem("A", "k", 3, bom, sizeof(bom) - 1, DX_CHARCODEFORMAT_SHIFTJIS), 5);

	// UTF-16LE( 形式を指定する )
	const char utf16[] = "[\0A\0]\0\r\0\n\0k\0=\0" "5\0\r\0\n\0";
	Check("ini format", "utf16le", GetPrivateProfileIntDxForMem("A", "k", 3, utf16, sizeof(utf16) - 1, DX_CHARCODEFORMAT_UTF16LE), 5);

	// 本家通り、長いファイルの UTF-16 の BOM は調べない( 不正なバイトがあっても、処理は終わる )
	const char utf16Bom[] = "\xff\xfe[\0A\0]\0\n\0k\0=\0" "5\0";
	Check("ini format", "utf16 bom ignored", GetPrivateProfileIntDxForMem("A", "k", 3, utf16Bom, sizeof(utf16Bom) - 1), 3);

	// 日本語のセクション名、キー名、値
	const char japanese[] = "[\xe3\x81\x82]\r\n\xe3\x81\x84=\xe3\x81\x86\r\n";
	const int result = GetPrivateProfileStringDxForMem("\xe3\x81\x82", "\xe3\x81\x84", "", buffer, sizeof(buffer), japanese, sizeof(japanese) - 1);
	Check("ini format", "japanese return", result, 3);
	Check("ini format", "japanese string", std::strcmp(buffer, "\xe3\x81\x86") == 0 ? 1 : 0, 1);
}


static void CheckIniWithStrLen()
{
	char buffer[64] = {};
	const int result = GetPrivateProfileStringDxForMemWithStrLen("SoundXX", 5, "VolumeXX", 6, "none", 4, buffer, sizeof(buffer), g_IniText, g_IniSize);
	Check("ini with len", "string return", result, 2);
	Check("ini with len", "string", std::strcmp(buffer, "80") == 0 ? 1 : 0, 1);
	Check("ini with len", "int", GetPrivateProfileIntDxForMemWithStrLen("SoundXX", 5, "VolumeXX", 6, 7, g_IniText, g_IniSize), 80);
}


static void CheckIniFile()
{
	char buffer[64] = {};

	// ファイル名に日本語を入れて、パスの変換も確かめる
	const char* path = "ini_test_\xe3\x81\x82.ini";
	const wchar_t* widePath = L"ini_test_\x3042.ini";
	FILE* fp = nullptr;
	_wfopen_s(&fp, widePath, L"wb");
	Check("ini file", "create", fp != nullptr ? 1 : 0, 1);
	if (fp == nullptr) return;
	fwrite(g_IniText, 1, g_IniSize, fp);
	fclose(fp);

	const int result = GetPrivateProfileStringDx("Window", "Width", "none", buffer, sizeof(buffer), path);
	Check("ini file", "string return", result, 3);
	Check("ini file", "string", std::strcmp(buffer, "640") == 0 ? 1 : 0, 1);
	Check("ini file", "int", GetPrivateProfileIntDx("Sound", "Volume", 7, path), 80);

	const std::string longPath = std::string(path) + "XX";
	std::memset(buffer, 0, sizeof(buffer));
	const int lenResult = GetPrivateProfileStringDxWithStrLen("WindowXX", 6, "WidthXX", 5, "none", 4, buffer, sizeof(buffer), longPath.c_str(), std::strlen(path));
	Check("ini file", "with len string return", lenResult, 3);
	Check("ini file", "with len int", GetPrivateProfileIntDxWithStrLen("SoundXX", 5, "VolumeXX", 6, 7, longPath.c_str(), std::strlen(path)), 80);

	_wremove(widePath);

	Check("ini file", "no file return", GetPrivateProfileStringDx("Window", "Width", "none", buffer, sizeof(buffer), path), -1);
	Check("ini file", "no file int", GetPrivateProfileIntDx("Window", "Width", 7, path), 7);
	Check("ini file", "null buffer", GetPrivateProfileStringDxForMem("Window", "Width", "none", nullptr, 64, g_IniText, g_IniSize), -1);
}


static void CheckIni()
{
	const int prevFormat = GetUseCharCodeFormat();
	SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8);
	CheckIniValue();
	CheckIniList();
	CheckIniNumber();
	CheckIniFormat();
	CheckIniWithStrLen();
	CheckIniFile();
	SetUseCharCodeFormat(prevFormat);
}


// 矩形関数の確認用
#define RECT_TEST_UNTOUCHED 12345   // 書き込まれていないことを見分ける値

// 矩形の 4 つの値を確かめる
static void CheckRectValue(const char* name, const RECT& r, int left, int top, int right, int bottom)
{
	Check("rect", name, r.left == left && r.top == top && r.right == right && r.bottom == bottom ? 1 : 0, 1);
	Check("rect", name, r.left, left);
	Check("rect", name, r.top, top);
	Check("rect", name, r.right, right);
	Check("rect", name, r.bottom, bottom);
}

// 1 つの矩形をクリッピングして、戻り値と結果を確かめる
static void CheckRectClipOne(const char* name, RECT r, const RECT& clip, int left, int top, int right, int bottom)
{
	const int result = RectClipping(&r, &clip);
	Check("rect", name, result, 0);
	CheckRectValue(name, r, left, top, right, bottom);
}

static void CheckRectClipping()
{
	const RECT clip = { 0, 0, 100, 100 };
	const RECT clip2 = { 20, 30, 80, 90 };

	CheckRectClipOne("clip inside", RECT{ 10, 20, 50, 60 }, clip, 10, 20, 50, 60);
	CheckRectClipOne("clip overflow", RECT{ -10, -20, 150, 200 }, clip, 0, 0, 100, 100);
	CheckRectClipOne("clip reversed", RECT{ 50, 60, 10, 20 }, clip, 50, 60, 50, 60);
	CheckRectClipOne("clip outside bottom right", RECT{ 150, 160, 200, 210 }, clip, 100, 100, 100, 100);
	CheckRectClipOne("clip outside top left", RECT{ -50, -60, -10, -20 }, clip, 0, 0, 0, 0);
	CheckRectClipOne("clip offset area", RECT{ 0, 0, 100, 100 }, clip2, 20, 30, 80, 90);

	RECT r = { 10, 20, 50, 60 };
	Check("rect", "clip null rect", RectClipping(NULL, &clip), -1);
	Check("rect", "clip null clip", RectClipping(&r, NULL), -1);
	CheckRectValue("clip null clip untouched", r, 10, 20, 50, 60);
}

static void CheckRectAdjust()
{
	RECT r1 = { 50, 60, 10, 20 };
	Check("rect", "adjust both", RectAdjust(&r1), 0);
	CheckRectValue("adjust both", r1, 10, 20, 50, 60);

	RECT r2 = { 10, 60, 50, 20 };
	Check("rect", "adjust vertical only", RectAdjust(&r2), 0);
	CheckRectValue("adjust vertical only", r2, 10, 20, 50, 60);

	RECT r3 = { 10, 20, 50, 60 };
	Check("rect", "adjust none", RectAdjust(&r3), 0);
	CheckRectValue("adjust none", r3, 10, 20, 50, 60);

	RECT r4 = { 5, 5, 5, 5 };
	Check("rect", "adjust equal", RectAdjust(&r4), 0);
	CheckRectValue("adjust equal", r4, 5, 5, 5, 5);

	Check("rect", "adjust null", RectAdjust(NULL), -1);
}

static void CheckRectSize()
{
	const RECT r = { 10, 20, 50, 70 };
	const RECT reversed = { 50, 70, 10, 20 };
	int w = RECT_TEST_UNTOUCHED;
	int h = RECT_TEST_UNTOUCHED;

	Check("rect", "size result", GetRectSize(&r, &w, &h), 0);
	Check("rect", "size width", w, 40);
	Check("rect", "size height", h, 50);

	Check("rect", "size reversed result", GetRectSize(&reversed, &w, &h), 0);
	Check("rect", "size reversed width", w, -40);
	Check("rect", "size reversed height", h, -50);

	w = RECT_TEST_UNTOUCHED;
	h = RECT_TEST_UNTOUCHED;
	Check("rect", "size width null result", GetRectSize(&r, NULL, &h), 0);
	Check("rect", "size width null width untouched", w, RECT_TEST_UNTOUCHED);
	Check("rect", "size width null height", h, 50);

	w = RECT_TEST_UNTOUCHED;
	h = RECT_TEST_UNTOUCHED;
	Check("rect", "size height null result", GetRectSize(&r, &w, NULL), 0);
	Check("rect", "size height null width", w, 40);
	Check("rect", "size height null height untouched", h, RECT_TEST_UNTOUCHED);

	Check("rect", "size both null", GetRectSize(&r, NULL, NULL), 0);
	Check("rect", "size null rect", GetRectSize(NULL, &w, &h), -1);
}

static void CheckRect()
{
	CheckRectClipping();
	CheckRectAdjust();
	CheckRectSize();
}


// ------------------------------------------------------------------------------------------------
// ウインドウモードの設定( 解像度モード、画面モード変更時のリセット、表示するディスプレイ )
// ------------------------------------------------------------------------------------------------
#define WINDOW_TEST_FS_DESKTOP_MODE 12345       // 書き込まれていないことを見分ける値

static void CheckFullScreenMode()
{
	int mode = WINDOW_TEST_FS_DESKTOP_MODE;
	int useMode = WINDOW_TEST_FS_DESKTOP_MODE;

	Check("fullscreen mode", "default : return", GetFullScreenResolutionMode(&mode, &useMode), 0);
	Check("fullscreen mode", "default : mode", mode, DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW);
	Check("fullscreen mode", "default : use mode", useMode, DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW);

	SetFullScreenResolutionMode(DX_FSRESOLUTIONMODE_NATIVE);
	Check("fullscreen mode", "NATIVE : return", GetFullScreenResolutionMode(&mode, &useMode), 0);
	Check("fullscreen mode", "NATIVE : mode", mode, DX_FSRESOLUTIONMODE_NATIVE);
	Check("fullscreen mode", "NATIVE : use mode", useMode, DX_FSRESOLUTIONMODE_NATIVE);
	Check("fullscreen mode", "NATIVE : GetUse", GetUseFullScreenResolutionMode(), DX_FSRESOLUTIONMODE_NATIVE);

	SetFullScreenResolutionMode(DX_FSRESOLUTIONMODE_MAXIMUM);
	mode = WINDOW_TEST_FS_DESKTOP_MODE;
	useMode = WINDOW_TEST_FS_DESKTOP_MODE;
	Check("fullscreen mode", "mode NULL : return", GetFullScreenResolutionMode(nullptr, &useMode), 0);
	Check("fullscreen mode", "mode NULL : use mode", useMode, DX_FSRESOLUTIONMODE_MAXIMUM);
	Check("fullscreen mode", "use mode NULL : return", GetFullScreenResolutionMode(&mode, nullptr), 0);
	Check("fullscreen mode", "use mode NULL : mode", mode, DX_FSRESOLUTIONMODE_MAXIMUM);
	Check("fullscreen mode", "both NULL : return", GetFullScreenResolutionMode(nullptr, nullptr), 0);
	SetFullScreenResolutionMode(DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW);
	Check("fullscreen mode", "restored : GetUse", GetUseFullScreenResolutionMode(), DX_FSRESOLUTIONMODE_BORDERLESS_WINDOW);

	// ウインドウモードでは、エラー値
	const DISPLAYMODEDATA use = GetFullScreenUseDisplayMode();
	Check("fullscreen mode", "use display mode : Width", use.Width, -1);
	Check("fullscreen mode", "use display mode : Height", use.Height, -1);
	Check("fullscreen mode", "use display mode : ColorBitDepth", use.ColorBitDepth, -1);
	Check("fullscreen mode", "use display mode : RefreshRate", use.RefreshRate, -1);
}

static void CheckChangeScreenModeReset()
{
	Check("change screen mode", "default is reset", Window_GetChangeScreenModeResetFlag(), TRUE);
	Check("change screen mode", "FALSE : return", SetChangeScreenModeGraphicsSystemResetFlag(FALSE), 0);
	Check("change screen mode", "FALSE : value", Window_GetChangeScreenModeResetFlag(), FALSE);
	Check("change screen mode", "5 : return", SetChangeScreenModeGraphicsSystemResetFlag(5), 0);
	Check("change screen mode", "5 is TRUE", Window_GetChangeScreenModeResetFlag(), TRUE);

	const RECT rect = { 1, 2, 3, 4 };
	Check("window draw rect", "return", SetWindowDrawRect(&rect), 0);
	Check("window draw rect", "NULL return", SetWindowDrawRect(nullptr), 0);
}

static void CheckUseDisplayIndex()
{
	const int num = GetDisplayNum();
	Check("use display", "display num is positive", num > 0 ? 1 : 0, 1);

	// 範囲外は失敗して、今の設定は変わらない
	Check("use display", "0 : return", SetUseDisplayIndex(0), 0);
	Check("use display", "0 : value", Window_GetUseDisplayIndex(), 0);
	Check("use display", "num : return", SetUseDisplayIndex(num), -1);
	Check("use display", "num + 100 : return", SetUseDisplayIndex(num + 100), -1);
	Check("use display", "out of range keeps value", Window_GetUseDisplayIndex(), 0);

	// 負の値：カーソルがあるディスプレイ( カーソルを各ディスプレイの中央に動かして確かめ、最後に元へ戻す )
	POINT saved;
	GetCursorPos(&saved);
	int primaryIndex = 0;
	for (int i = 0; i < num; i++)
	{
		int x = 0, y = 0, w = 0, h = 0, isPrimary = 0;
		GetDisplayInfo(i, &x, &y, &w, &h, &isPrimary);
		if (isPrimary) primaryIndex = i;
		SetCursorPos(x + w / 2, y + h / 2);
		Check("use display", "cursor on display : return", SetUseDisplayIndex(-1), 0);
		Check("use display", "cursor on display : value", Window_GetUseDisplayIndex(), i);
	}
	SetCursorPos(saved.x, saved.y);

	// 後始末：本家の初期値( 主ディスプレイ )に合わせる
	SetUseDisplayIndex(primaryIndex);
}

static void CheckWindowMode()
{
	CheckFullScreenMode();
	CheckChangeScreenModeReset();
	CheckUseDisplayIndex();
}


int main()
{
	// 初期化の前の値( 後の確認で使う )
	const int isInitBefore = DxLib_IsInit();

	SetGraphMode(1280, 720, 32);
	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	// 初期化で乱数の初期値が設定されているか( 設定されていなければ、初期値 4357 の並びになる )
	const unsigned int r0 = GetMersenneTwisterRand();
	const unsigned int r1 = GetMersenneTwisterRand();
	const unsigned int r2 = GetMersenneTwisterRand();
	const bool firstRandSeeded = !(r0 == 2867219139u && r1 == 1585203162u && r2 == 3113124129u);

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
			CheckInputChar();
			CheckKeyInputHandle();
			CheckJoypad();
			CheckReSetupInput();
			CheckKeyInputEdit();
			Check("rand", "seeded at init", firstRandSeeded ? 1 : 0, 1);
			CheckRand();
			CheckTime();
			CheckMinorSystem();
			CheckIni();
			CheckRect();
			CheckWindowMode();
			Check("is init", "before init", isInitBefore, FALSE);
			Check("is init", "after init", DxLib_IsInit(), TRUE);
			printf("window summary: NG count = %d (expected 0)\n", g_NgCount);
			printf("===== COMPLETE (main6) =====\n");
		}
		ScreenFlip();
		frame++;
	}

	DX12Lib_End();
	return 0;
}






