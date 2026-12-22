// ================================================================================================
// DX12Lib の確認用プログラム( 大きいウインドウの位置と大きさの診断。ベンチ4 の「下が少し見える、タスクバーが見える」の調査用 )
// 640x480 で起動して、SetGraphMode( 1920, 1080 ) に変え、そのたびに、ウインドウの状態をコンソールに出す( 行頭は「win:」)。
// 画面の四辺に、赤い枠を描く。ウインドウが画面全体を覆っていれば、枠の四辺が、画面の四辺に重なって見える。
// ESC で終了。出力は、そのまま貼ってください。
// ================================================================================================
#include "DxLib.h"
#include <cstdio>

// ウインドウの状態を出す
static void PrintState(const char* label)
{
	// メッセージを処理して、1 回描いてから測る( 大きさの変更が反映されるのを待つ )
	for (int i = 0; i < 3; i++)
	{
		ProcessMessage();
		ClearDrawScreen();
		ScreenFlip();
	}
	HWND hwnd = GetMainWindowHandle();
	RECT client = {};
	RECT outer = {};
	GetClientRect(hwnd, &client);
	GetWindowRect(hwnd, &outer);
	POINT origin = { 0, 0 };
	ClientToScreen(hwnd, &origin);
	int drawW = 0, drawH = 0;
	GetDrawScreenSize(&drawW, &drawH);
	int posX = 0, posY = 0;
	GetWindowPosition(&posX, &posY);

	const int screenW = GetSystemMetrics(SM_CXSCREEN);
	const int screenH = GetSystemMetrics(SM_CYSCREEN);
	RECT work = {};
	SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
	RECT tray = {};
	HWND trayWindow = FindWindowW(L"Shell_TrayWnd", nullptr);
	if (trayWindow != nullptr) GetWindowRect(trayWindow, &tray);
	const LONG style = GetWindowLongW(hwnd, GWL_STYLE);
	const LONG exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);

	printf("win: ===== %s =====\n", label);
	printf("win: draw screen size      : %d x %d\n", drawW, drawH);
	printf("win: client size           : %ld x %ld\n", client.right, client.bottom);
	printf("win: client origin (screen): %ld, %ld\n", origin.x, origin.y);
	printf("win: client bottom (screen): %ld\n", origin.y + client.bottom);
	printf("win: window rect (outer)   : left %ld, top %ld, right %ld, bottom %ld  ( %ld x %ld )\n",
		outer.left, outer.top, outer.right, outer.bottom, outer.right - outer.left, outer.bottom - outer.top);
	printf("win: GetWindowPosition     : %d, %d\n", posX, posY);
	printf("win: desktop (primary)     : %d x %d\n", screenW, screenH);
	printf("win: work area             : left %ld, top %ld, right %ld, bottom %ld\n", work.left, work.top, work.right, work.bottom);
	printf("win: taskbar rect          : left %ld, top %ld, right %ld, bottom %ld\n", tray.left, tray.top, tray.right, tray.bottom);
	printf("win: max track size        : %d x %d\n", GetSystemMetrics(SM_CXMAXTRACK), GetSystemMetrics(SM_CYMAXTRACK));
	printf("win: style: caption %d, thickframe %d, maximizebox %d, topmost %d\n",
		(style & WS_CAPTION) == WS_CAPTION ? 1 : 0, (style & WS_THICKFRAME) ? 1 : 0, (style & WS_MAXIMIZEBOX) ? 1 : 0, (exStyle & WS_EX_TOPMOST) ? 1 : 0);
	printf("win: dpi of window         : %u\n", GetDpiForWindow(hwnd));
	const bool cover = origin.x <= 0 && origin.y <= 0 && origin.x + client.right >= screenW && origin.y + client.bottom >= screenH;
	printf("win: client covers desktop : %s\n", cover ? "yes" : "NO");
	if (!cover)
		printf("win:   missing: right %ld, bottom %ld ( px )\n",
			(long)(screenW - (origin.x + client.right)) > 0 ? (long)(screenW - (origin.x + client.right)) : 0L,
			(long)(screenH - (origin.y + client.bottom)) > 0 ? (long)(screenH - (origin.y + client.bottom)) : 0L);
	printf("\n");
}

// 画面の四辺に、赤い枠を描く
static void DrawFrame()
{
	int w = 0, h = 0;
	GetDrawScreenSize(&w, &h);
	ClearDrawScreen();
	DrawBox(0, 0, w, h, GetColor(0, 0, 80), TRUE);
	DrawBox(0, 0, w, 6, GetColor(255, 0, 0), TRUE);
	DrawBox(0, h - 6, w, h, GetColor(255, 0, 0), TRUE);
	DrawBox(0, 0, 6, h, GetColor(255, 0, 0), TRUE);
	DrawBox(w - 6, 0, w, h, GetColor(255, 0, 0), TRUE);
	DrawString(20, 20, "main102: ESC to quit", GetColor(255, 255, 255));
	ScreenFlip();
}

int main()
{
	SetGraphMode(640, 480, 32);
	ChangeWindowMode(TRUE);
	SetAlwaysRunFlag(TRUE);
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}
	SetDrawScreen(DX_SCREEN_BACK);
	PrintState("start 640x480");

	SetGraphMode(1920, 1080, 32);
	SetDrawScreen(DX_SCREEN_BACK);
	PrintState("after SetGraphMode 1920x1080");

	// 少し待ってから、もう一度測る( あとから Windows が大きさや位置を変えていないか )
	for (int i = 0; i < 120 && ProcessMessage() == 0; i++) DrawFrame();
	PrintState("120 frames later");

	printf("win: ESC to quit\n");
	while (ProcessMessage() == 0 && !CheckHitKey(KEY_INPUT_ESCAPE)) DrawFrame();
	DX12Lib_End();
	return 0;
}
