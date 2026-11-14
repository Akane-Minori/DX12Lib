#include "dx12lib.h"
#include <string>

int main()
{
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	int t0 = GetNowCount();
	WaitTimer(100);
	printf("WaitTimer(100) = %d ms\n", GetNowCount() - t0);

	int grhandle = LoadGraph("test\\glass_walk1.png");

	int screenHandle = MakeScreen(256, 256, FALSE);


	while (ProcessMessage() == 0)
	{

		SetDrawScreen(screenHandle);
		ClearDrawScreen();
		DrawBox(0, 0, 256, 256, 0xff0000, TRUE); // screenHandleに描く

		SetDrawScreen(DX_SCREEN_BACK);
		ClearDrawScreen();
		DrawGraph(100, 100, screenHandle, TRUE); // screenHandleを普通の画像として描画

		ClearDrawScreen();
		SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
		DrawBox(100, 100, 300, 200, 0xff0000, TRUE);
		DrawBox(200, 150, 400, 250, 0xaf0000, TRUE);
		DrawBox(400, 200, 600, 300, 0x6f0000, TRUE);
		DrawCircle(500, 300, 80, 0x00ff00, TRUE);

		DrawRotaGraph(300, 300, 1.0, 3.14159265 / 4.0, grhandle, TRUE); // 画像中心を(300,300)に置き、45度回転

		ScreenFlip();
	}

	DX12Lib_End();
	return 0;
}