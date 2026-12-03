#pragma once

// マスクの管理の初期化と終了( DirectX_Init / DirectX_End から呼ぶ )
// Init：マスクハンドルの管理テーブルを作る。成功で 0、初期化済みか失敗で -1
// End ：マスク画面と、全てのマスクハンドルを削除して、管理テーブルを閉じる
int GraphicMask_Init();
void GraphicMask_End();

// 確認用：マスク画面のバッファを読む。マスク画面が無ければ NULL
//   Pitch、SizeX、SizeY には、1 行のバイト数と、マスク画面の大きさが入る( 不要なら NULL )
const unsigned char* GraphicMask_GetBuffer(int* Pitch, int* SizeX, int* SizeY);
