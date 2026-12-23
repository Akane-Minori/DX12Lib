// 画像ファイルから、既存のグラフィックハンドルへ画像を読み直す関数( Reload 系 )
// 画素の準備は GraphicImage_LoadPixels、テクスチャへの書き込みは GraphicImage_UpdateRegion を使う
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <windows.h>
#include "image.h"
#include "image_internal.h"
#include "../../system/system.h"
#include "../../system/log/log.h"
#include "../../system/handle/handle_internal.h"
#include "../screen/screen_internal.h"
#include "../text/text_internal.h"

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
// 読み直したハンドルは、以後の復元でも、新しいファイルから読む( 本家と同じ )
static void SetReloadReadBase(int GrHandle, const std::shared_ptr<const GraphicImageReadBase>& ReadBase, int BaseX, int BaseY)
{
	GraphicHandleData* data = GraphicImage_Find(GrHandle);
	data->ReadBase = ReadBase;
	data->UseBaseXI = BaseX;
	data->UseBaseYI = BaseY;
}

// 画像の大きさが、ハンドルの大きさと違えば -1( 本家と同じ )。成功は 0
int ReloadGraph(const char* FileName, int GrHandle, int ReverseFlag)
{
	if (FileName == nullptr || !IsReloadableHandle(GrHandle)) return -1;

	int width = 0, height = 0;
	unsigned char* pixels = GraphicImage_LoadHandlePixels(*GraphicImage_Find(GrHandle), FileName, ReverseFlag == TRUE, nullptr, 0, &width, &height);
	if (pixels == nullptr) return -1;

	// 溜まっている描画は、書き換える前の画像で描く( 本家と同じ )
	Screen_SyncGpu();

	int result = -1;
	const GraphicHandleData* data = GraphicImage_Find(GrHandle);
	if (data->Width == width && data->Height == height)
	{
		result = GraphicImage_UpdateRegion(GrHandle, 0, 0, width, height, pixels, width * 4) == 0 ? 0 : -1;
	}
	if (result == 0) SetReloadReadBase(GrHandle, GraphicImage_MakeReadBase(FileName, ReverseFlag == TRUE, nullptr, 0), 0, 0);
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
	unsigned char* pixels = GraphicImage_LoadHandlePixels(*GraphicImage_Find(HandleArray[0]), FileName, Reverse, nullptr, 0, &width, &height);
	if (pixels == nullptr) return -1;
	int transColor = GraphicImage_Find(HandleArray[0])->TransColor;
	bool blendGraphFlag = GraphicImage_Find(HandleArray[0])->BlendGraphFlag;

	// 分割後の大きさが、元の画像より大きくなる場合は失敗( LoadDivGraph と同じ判定 )
	bool failed = width < XSize * XNum || height < YSize * YNum;

	const std::shared_ptr<const GraphicImageReadBase> readBase = GraphicImage_MakeReadBase(FileName, Reverse, nullptr, 0);

	// 溜まっている描画は、書き換える前の画像で描く( 本家と同じ )
	Screen_SyncGpu();

	int k = 0;
	for (int i = 0; !failed && k < AllNum && i < YNum; i++)
	{
		for (int j = 0; k < AllNum && j < XNum; j++, k++)
		{
			const int srcX = XSize * (Reverse ? XNum - 1 - j : j);
			const int srcY = YSize * i;
			// ハンドルごとの透過色とブレンド画像の設定が違えば、読み直す
			const GraphicHandleData* data = GraphicImage_Find(HandleArray[k]);
			if (data->TransColor != transColor || data->BlendGraphFlag != blendGraphFlag)
			{
				stbi_image_free(pixels);
				pixels = GraphicImage_LoadHandlePixels(*data, FileName, Reverse, nullptr, 0, &width, &height);
				if (pixels == nullptr) return -1;
				transColor = data->TransColor;
				blendGraphFlag = data->BlendGraphFlag;
			}
			const unsigned char* src = pixels + ((size_t)srcY * (size_t)width + (size_t)srcX) * 4;
			if (GraphicImage_UpdateRegion(HandleArray[k], 0, 0, XSize, YSize, src, width * 4) != 0)
			{
				failed = true;
				break;
			}
			SetReloadReadBase(HandleArray[k], readBase, srcX, srcY);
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
// デフォルトの復元( 本家の Graphics_Image_DefaultRestoreGraphFunction )：読み込み元のある画像を、読み直す
static void DefaultRestoreGraphFunction(void)
{
	LogFileAdd("グラフィックを復帰します\n");
	// 溜まっている描画は、書き換える前の画像で描く( 本家と同じ )
	Screen_SyncGpu();

	// 対象のハンドルを集める( 読み直しの間は、表をロックしない )
	std::vector<int> handles;
	{
		HandleTable* table = GraphicImage_GetTable();
		std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);
		for (int i = table->AreaMin; table->InitializeFlag && i <= table->AreaMax; i++)
		{
			const HandleInfo* info = table->Handle[i];
			if (info != nullptr) handles.push_back(info->Handle);
		}
	}

	// 本家と同じく、一つ前と読み込み元が同じなら、読み直さずに使い回す
	std::shared_ptr<const GraphicImageReadBase> back;
	unsigned char* pixels = nullptr;
	int width = 0, height = 0;
	int backTransColor = 0;
	bool backBlendGraphFlag = false;

	for (const int handle : handles)
	{
		// 削除済みのハンドルや、読み込み元のないハンドルは、何もしない
		const GraphicHandleData* data = GraphicImage_Find(handle);
		if (data == nullptr || data->ReadBase == nullptr) continue;

		const std::shared_ptr<const GraphicImageReadBase> base = data->ReadBase;
		const bool same = pixels != nullptr && back != nullptr &&
			// ファイルはパス、メモリは同じ控えかで見る
			(base->MemImage.empty() ? base->FileName == back->FileName : base == back) &&
			base->ReverseFlag == back->ReverseFlag &&
			base->ConvertPremultipliedAlpha == back->ConvertPremultipliedAlpha &&
			data->TransColor == backTransColor && data->BlendGraphFlag == backBlendGraphFlag;
		if (!same)
		{
			if (pixels != nullptr) stbi_image_free(pixels);
			pixels = GraphicImage_LoadReadBasePixels(*data, &width, &height);
			back = base;
			backTransColor = data->TransColor;
			backBlendGraphFlag = data->BlendGraphFlag;
			// 読めなかった画像は、そのままにして次へ
			if (pixels == nullptr)
			{
				if (base->MemImage.empty()) LogFileAdd(("Image File Load Error : " + base->FileName + "\n").c_str());
				else LogFileAdd("メモリからの画像データのローができませんでした");
				continue;
			}
		}

		// ファイルの大きさが変わっていたら、重なる範囲だけを書く
		const int srcX = data->UseBaseXI;
		const int srcY = data->UseBaseYI;
		const int w = data->Width < width - srcX ? data->Width : width - srcX;
		const int h = data->Height < height - srcY ? data->Height : height - srcY;
		if (srcX < 0 || srcY < 0 || w <= 0 || h <= 0) continue;
		GraphicImage_UpdateRegion(handle, 0, 0, w, h, pixels + ((size_t)srcY * (size_t)width + (size_t)srcX) * 4, width * 4);
	}
	if (pixels != nullptr) stbi_image_free(pixels);

	LogFileAdd("グラフィックの復帰が完了しました\n");
}

// nullptr はデフォルトの復元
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
	else DefaultRestoreGraphFunction();

	// フォントハンドルを作り直す( 本家と同じく、復元関数を登録していても行う )
	InitCacheFontToHandle();

	SetUseASyncLoadFlag(useASync);
	return 0;
}


