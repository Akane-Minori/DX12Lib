// 画像ファイルから、既存のグラフィックハンドルへ画像を読み直す関数( Reload 系 )
// 画素の準備は GraphicImage_LoadPixels、テクスチャへの書き込みは GraphicImage_UpdateRegion を使う
#include <string>
#include <windows.h>
#include "image.h"
#include "image_internal.h"
#include "../../system/system.h"

int SetUseASyncLoadFlag(int Flag); // system.cpp

// STB_IMAGE_IMPLEMENTATION は image_load.cpp で定義している
#include <stb_image.h>

// 長さの手前に \0 があれば、そこまでをファイル名にする
static std::string ClipReloadFileName(const char* FileName, size_t FileNameLength)
{
	size_t length = 0;
	while (length < FileNameLength && FileName[length] != '\0') length++;
	return std::string(FileName, length);
}

// 読み直せるハンドルか( 画像のハンドルで、MakeScreen の画面ではない )
static bool IsReloadableHandle(int GrHandle)
{
	const GraphicHandleData* data = GraphicImage_Find(GrHandle);
	return data != nullptr && data->Texture != nullptr && !data->IsScreen;
}

// ------------------------------------------------------------------------------------------------
// 1 枚の読み直し
// ------------------------------------------------------------------------------------------------
// 画像の大きさが、ハンドルの大きさと違えば -1( 本家と同じ )。成功は 0
int ReloadGraph(const char* FileName, int GrHandle, int ReverseFlag)
{
	if (FileName == nullptr || !IsReloadableHandle(GrHandle)) return -1;

	int width = 0, height = 0;
	unsigned char* pixels = GraphicImage_LoadPixels(FileName, ReverseFlag == TRUE, nullptr, 0, &width, &height);
	if (pixels == nullptr) return -1;

	int result = -1;
	const GraphicHandleData* data = GraphicImage_Find(GrHandle);
	if (data->Width == width && data->Height == height)
	{
		result = GraphicImage_UpdateRegion(GrHandle, 0, 0, width, height, pixels, width * 4) == 0 ? 0 : -1;
	}
	stbi_image_free(pixels);
	return result;
}

int ReloadReverseGraph(const char* FileName, int GrHandle)
{
	return ReloadGraph(FileName, GrHandle, TRUE);
}

int ReloadGraphWithStrLen(const char* FileName, size_t FileNameLength, int GrHandle, int ReverseFlag)
{
	if (FileName == nullptr) return -1;
	return ReloadGraph(ClipReloadFileName(FileName, FileNameLength).c_str(), GrHandle, ReverseFlag);
}

int ReloadReverseGraphWithStrLen(const char* FileName, size_t FileNameLength, int GrHandle)
{
	return ReloadGraphWithStrLen(FileName, FileNameLength, GrHandle, TRUE);
}

// ------------------------------------------------------------------------------------------------
// 分割の読み直し
// ------------------------------------------------------------------------------------------------
// 渡された配列の各ハンドルに、分割した画像を書く( LoadDivGraph と同じ分け方。反転なら、横は右の列から )
// 1 つでも読み直せないハンドルや、大きさの違うハンドルがあれば、何も書かずに -1
static int ReloadDivGraphCore(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray, bool Reverse)
{
	if (FileName == nullptr || HandleArray == nullptr || AllNum <= 0) return -1;
	if (XNum <= 0 || YNum <= 0 || XSize <= 0 || YSize <= 0) return -1;
	if (XNum * YNum < AllNum) return -1;

	for (int n = 0; n < AllNum; n++)
	{
		if (!IsReloadableHandle(HandleArray[n])) return -1;
		const GraphicHandleData* data = GraphicImage_Find(HandleArray[n]);
		if (data->Width != XSize || data->Height != YSize) return -1;
	}

	int width = 0, height = 0;
	unsigned char* pixels = GraphicImage_LoadPixels(FileName, Reverse, nullptr, 0, &width, &height);
	if (pixels == nullptr) return -1;

	// 分割後の大きさが、元の画像より大きくなる場合は失敗( LoadDivGraph と同じ判定 )
	bool failed = width < XSize * XNum || height < YSize * YNum;

	int k = 0;
	for (int i = 0; !failed && k < AllNum && i < YNum; i++)
	{
		for (int j = 0; k < AllNum && j < XNum; j++, k++)
		{
			const int srcX = XSize * (Reverse ? XNum - 1 - j : j);
			const int srcY = YSize * i;
			const unsigned char* src = pixels + ((size_t)srcY * (size_t)width + (size_t)srcX) * 4;
			if (GraphicImage_UpdateRegion(HandleArray[k], 0, 0, XSize, YSize, src, width * 4) != 0)
			{
				failed = true;
				break;
			}
		}
	}

	stbi_image_free(pixels);
	return failed ? -1 : 0;
}

int ReloadDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray, int ReverseFlag)
{
	return ReloadDivGraphCore(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, ReverseFlag == TRUE);
}

// float 版：テクスチャには整数の画素で書くので、大きさは整数に切り捨てる( 本家の _FTOL と同じ )
int ReloadDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray, int ReverseFlag)
{
	return ReloadDivGraphCore(FileName, AllNum, XNum, YNum, (int)XSize, (int)YSize, HandleArray, ReverseFlag == TRUE);
}

int ReloadReverseDivGraph(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray)
{
	return ReloadDivGraph(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, TRUE);
}

int ReloadReverseDivGraphF(const char* FileName, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray)
{
	return ReloadDivGraphF(FileName, AllNum, XNum, YNum, XSize, YSize, HandleArray, TRUE);
}

int ReloadDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray, int ReverseFlag)
{
	if (FileName == nullptr) return -1;
	return ReloadDivGraph(ClipReloadFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, ReverseFlag);
}

int ReloadDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray, int ReverseFlag)
{
	if (FileName == nullptr) return -1;
	return ReloadDivGraphF(ClipReloadFileName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray, ReverseFlag);
}

int ReloadReverseDivGraphWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray)
{
	return ReloadDivGraphWithStrLen(FileName, FileNameLength, AllNum, XNum, YNum, XSize, YSize, HandleArray, TRUE);
}

int ReloadReverseDivGraphFWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, float XSize, float YSize, const int* HandleArray)
{
	return ReloadDivGraphFWithStrLen(FileName, FileNameLength, AllNum, XNum, YNum, XSize, YSize, HandleArray, TRUE);
}

// ------------------------------------------------------------------------------------------------
// グラフィック復元関数
// ------------------------------------------------------------------------------------------------
// nullptr はデフォルトの復元( ファイルなどからの読み直し )。デフォルトの中身は未実装
static void (*g_RestoreGraphCallback)(void) = nullptr;

int SetRestoreGraphCallback(void (*Callback)(void))
{
	g_RestoreGraphCallback = Callback;
	return 0;
}

int SetRestoreShredPoint(void (*ShredPoint)(void))
{
	return SetRestoreGraphCallback(ShredPoint);
}

int RunRestoreShred(void)
{
	// 復元の間は非同期読み込みを切る
	const int useASync = GetASyncLoadFlag();
	SetUseASyncLoadFlag(FALSE);

	if (g_RestoreGraphCallback != nullptr) g_RestoreGraphCallback();

	SetUseASyncLoadFlag(useASync);
	return 0;
}
