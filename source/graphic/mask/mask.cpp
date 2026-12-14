// マスク( マスクデータとマスク画面のバッファ。描画への効果は mask_draw.cpp。読み込みは、非同期にも対応 )
#include "mask.h"
#include "mask_internal.h"
#include "../graphic_internal.h"
#include "../image/image_internal.h"
#include "../draw_setting/draw_setting_internal.h"
#include "../screen/screen.h"
#include "../../system/system.h"
#include "../../system/handle/handle.h"
#include "../../system/handle/handle_internal.h"
#include "../../system/handle/async_loader_internal.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <stb_image.h>

// 同時に持てるマスクハンドルの最大数( 本家と同じ )
static const int MaxMaskNum = 32768;

// ------------------------------------------------------------------------------------------------
// マスクハンドルのデータ( calloc で確保される。先頭は必ず HandleInfo )
// ------------------------------------------------------------------------------------------------
struct MaskHandleData
{
	HandleInfo Info;
	unsigned char* SrcData;     // マスクのデータ( 1 画素 1 バイト )
	int SrcDataPitch;           // 1 行のバイト数( 4 の倍数 )
	int MaskWidth, MaskHeight;  // マスクの幅と高さ
	int TransMode;              // 透過色処理モード( 作成時は DX_MASKTRANS_BLACK )
};

// ------------------------------------------------------------------------------------------------
// マスク全体の状態
// ------------------------------------------------------------------------------------------------
struct MaskState
{
	int InitializeFlag;
	unsigned char* MaskBuffer;                  // マスク画面のバッファ( 無ければ NULL )
	int MaskBufferPitch;                        // 1 行のバイト数( 4 の倍数 )
	int MaskBufferSizeX, MaskBufferSizeY;       // マスク画面の大きさ
	int CreateMaskFlag;                         // マスク画面が作られているか
	int MaskUseFlag;                            // マスクを使うか
	int MaskValidFlag;                          // MaskUseFlag && CreateMaskFlag
	int MaskReverseEffectFlag;                  // 反転効果( 0 でない：マスク値が 255 の画素だけ描く )
	int MaskScreenGraphHandle;                  // マスクの値の代わりに使うグラフィック( 画面 )。0：使わない
	int MaskScreenGraphHandleUseChannel;        // そのグラフィックの、使うチャンネル( 既定は DX_MASKGRAPH_CH_A = 0 )
	RECT DirtyRect;                            // マスク画像( GPU 側 )へ、まだ転送していない範囲
	int HasDirty;
};
static MaskState g_Mask = {};

static HandleTable* Mask_GetTable()
{
	return HandleManager_GetTable(DX_HANDLETYPE_GMASK);
}

// 有効なマスクハンドルなら、そのデータ。無効なら NULL( 非同期の完了を待たない。作っている最中の内部処理用。本家の MASKHCHK_ASYNC )
static MaskHandleData* Mask_Find(int MaskHandle)
{
	return (MaskHandleData*)HandleTable_Find(Mask_GetTable(), MaskHandle);
}

// 同じ。ただし、非同期で読み込み中なら、完了まで待つ( 公開関数の先頭で使う。本家の MASKHCHK )
static MaskHandleData* Mask_Check(int MaskHandle)
{
	return (MaskHandleData*)HandleTable_Check(Mask_GetTable(), MaskHandle);
}

// ------------------------------------------------------------------------------------------------
// ハンドルの種類ごとの関数
// ------------------------------------------------------------------------------------------------
static int MaskHandle_Initialize(HandleInfo* Info)
{
	(void)Info;
	return 0;
}

static int MaskHandle_Terminate(HandleInfo* Info)
{
	MaskHandleData* mask = (MaskHandleData*)Info;
	if (mask->SrcData != nullptr)
	{
		std::free(mask->SrcData);
		mask->SrcData = nullptr;
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// 初期化と終了
// ------------------------------------------------------------------------------------------------
int GraphicMask_Init()
{
	if (g_Mask.InitializeFlag == TRUE) return -1;

	if (HandleTable_Initialize(Mask_GetTable(), DX_HANDLETYPE_GMASK, sizeof(MaskHandleData), MaxMaskNum,
		MaskHandle_Initialize, MaskHandle_Terminate, nullptr, "Mask") != 0) return -1;

	g_Mask = MaskState();
	g_Mask.InitializeFlag = TRUE;
	return 0;
}

void GraphicMask_End()
{
	if (g_Mask.InitializeFlag == FALSE) return;

	DeleteMaskScreen();
	InitMask();
	g_Mask.InitializeFlag = FALSE;
	HandleTable_Terminate(Mask_GetTable());
	GraphicMaskDraw_End();
}

// 確認用：マスク画面のバッファを読む
const unsigned char* GraphicMask_GetBuffer(int* Pitch, int* SizeX, int* SizeY)
{
	if (Pitch) *Pitch = g_Mask.MaskBufferPitch;
	if (SizeX) *SizeX = g_Mask.MaskBufferSizeX;
	if (SizeY) *SizeY = g_Mask.MaskBufferSizeY;
	return g_Mask.MaskBuffer;
}

// ------------------------------------------------------------------------------------------------
// 描画への効果( mask_draw.cpp )が読む状態
// ------------------------------------------------------------------------------------------------
bool GraphicMask_IsValid()
{
	return g_Mask.InitializeFlag != FALSE && g_Mask.MaskValidFlag != FALSE && g_Mask.MaskBuffer != nullptr;
}

bool GraphicMask_GetDrawInfo(GraphicMaskDrawInfo* pInfo)
{
	if (!GraphicMask_IsValid()) return false;
	pInfo->Buffer = g_Mask.MaskBuffer;
	pInfo->Pitch = g_Mask.MaskBufferPitch;
	pInfo->SizeX = g_Mask.MaskBufferSizeX;
	pInfo->SizeY = g_Mask.MaskBufferSizeY;
	pInfo->Reverse = g_Mask.MaskReverseEffectFlag;

	// マスク用のグラフィック。既に削除されていたら、設定も 0 に戻す( 本家と同じ )
	if (g_Mask.MaskScreenGraphHandle != 0 && GraphicImage_Find(g_Mask.MaskScreenGraphHandle) == nullptr)
		g_Mask.MaskScreenGraphHandle = 0;
	pInfo->GraphHandle = g_Mask.MaskScreenGraphHandle;
	pInfo->GraphChannel = g_Mask.MaskScreenGraphHandleUseChannel;
	return true;
}

bool GraphicMask_TakeDirtyRect(RECT* pRect)
{
	if (!g_Mask.HasDirty) return false;
	*pRect = g_Mask.DirtyRect;
	g_Mask.HasDirty = FALSE;
	return true;
}

// マスク画面のバッファの、指定の範囲が変わったことを覚える( バッファの内側に収める )
static void Mask_MarkDirty(int Left, int Top, int Right, int Bottom)
{
	Left = (std::max)(Left, 0);
	Top = (std::max)(Top, 0);
	Right = (std::min)(Right, g_Mask.MaskBufferSizeX);
	Bottom = (std::min)(Bottom, g_Mask.MaskBufferSizeY);
	if (Left >= Right || Top >= Bottom) return;

	if (!g_Mask.HasDirty)
	{
		g_Mask.DirtyRect = { Left, Top, Right, Bottom };
		g_Mask.HasDirty = TRUE;
		return;
	}
	g_Mask.DirtyRect.left = (std::min)((int)g_Mask.DirtyRect.left, Left);
	g_Mask.DirtyRect.top = (std::min)((int)g_Mask.DirtyRect.top, Top);
	g_Mask.DirtyRect.right = (std::max)((int)g_Mask.DirtyRect.right, Right);
	g_Mask.DirtyRect.bottom = (std::max)((int)g_Mask.DirtyRect.bottom, Bottom);
}

// 文字などを、マスク画面のバッファへ直接書くための口
//   Begin：溜まっている描画を、今のマスクで出し切ってから、書き込み用のバッファを返す。マスク画面が無ければ NULL
//   End  ：書いた範囲( 左上を含み、右下を含まない )を、マスク画像( GPU 側 )へ転送する印にする
unsigned char* GraphicMask_BeginDirectWrite(int* Pitch, int* SizeX, int* SizeY)
{
	if (g_Mask.InitializeFlag == FALSE || g_Mask.MaskBuffer == nullptr) return nullptr;
	FlushCurrentBatch();
	if (Pitch) *Pitch = g_Mask.MaskBufferPitch;
	if (SizeX) *SizeX = g_Mask.MaskBufferSizeX;
	if (SizeY) *SizeY = g_Mask.MaskBufferSizeY;
	return g_Mask.MaskBuffer;
}

void GraphicMask_EndDirectWrite(int Left, int Top, int Right, int Bottom)
{
	Mask_MarkDirty(Left, Top, Right, Bottom);
}

void GraphicMask_MarkAllDirty()
{
	g_Mask.HasDirty = FALSE;
	Mask_MarkDirty(0, 0, g_Mask.MaskBufferSizeX, g_Mask.MaskBufferSizeY);
}

// マスクの状態や中身を変える前に呼ぶ( 溜まっている描画を、今のマスクで出し切る。本家が、描画のたびに今のマスクで合成するのと同じ )
static void Mask_BeforeChange()
{
	FlushCurrentBatch();
}

// ------------------------------------------------------------------------------------------------
// 内部の部品
// ------------------------------------------------------------------------------------------------
// 1 画素 1 バイトのバッファを、0 で埋めて作る( ピッチは 4 の倍数 )
static int Mask_CreateSurface(unsigned char** Buffer, int* Pitch, int Width, int Height)
{
	const int pitch = (Width + 3) / 4 * 4;
	unsigned char* buffer = (unsigned char*)std::calloc((size_t)pitch * (size_t)Height, 1);
	if (buffer == nullptr) return -1;

	*Buffer = buffer;
	*Pitch = pitch;
	return 0;
}

static void Mask_IntersectRect(RECT* Rect, const RECT& Clip)
{
	Rect->left = (std::max)(Rect->left, Clip.left);
	Rect->top = (std::max)(Rect->top, Clip.top);
	Rect->right = (std::min)(Rect->right, Clip.right);
	Rect->bottom = (std::min)(Rect->bottom, Clip.bottom);
}

// Rect を、描画エリア( 描画先の内側 )に収める。何も残らなければ false
static bool Mask_ClipRect(RECT* Rect)
{
	int w = 0, h = 0;
	if (GetDrawScreenSize(&w, &h) != 0) return false;

	RECT area = { 0, 0, w, h };
	RECT drawArea;
	if (DrawSetting_GetDrawArea(&drawArea)) Mask_IntersectRect(&area, drawArea);

	Mask_IntersectRect(Rect, area);
	return Rect->left < Rect->right && Rect->top < Rect->bottom;
}

// メモリ上のデータ( 幅 SrcWidth で詰めた並び )を、DestBuf の ( DrawX, DrawY ) へ書く( 本家の DrawMaskToDirectData_Base )
//   TransMode が NONE なら、そのまま書く。それ以外は、透過色と同じ値の画素を書かない( WHITE は 0xff、それ以外は 0 )
//   描画エリアで切り取るだけ( 本家と同じ )。DestBuf より外へはみ出す描画エリアのときは、はみ出して書く
static void Mask_DrawToDirectData(int DrawX, int DrawY, unsigned char* DestBuf, int DestPitch,
	int SrcWidth, int SrcHeight, const unsigned char* SrcData, int TransMode)
{
	RECT rect = { DrawX, DrawY, DrawX + SrcWidth, DrawY + SrcHeight };
	if (!Mask_ClipRect(&rect)) return;

	const unsigned char transColor = (unsigned char)(TransMode == DX_MASKTRANS_WHITE ? 0xff : 0);
	for (int py = rect.top; py < rect.bottom; py++)
	{
		const unsigned char* src = SrcData + (size_t)(py - DrawY) * (size_t)SrcWidth + (size_t)(rect.left - DrawX);
		unsigned char* dest = DestBuf + (size_t)py * (size_t)DestPitch + (size_t)rect.left;
		const int count = rect.right - rect.left;
		if (TransMode == DX_MASKTRANS_NONE)
		{
			std::memcpy(dest, src, (size_t)count);
		}
		else
		{
			for (int i = 0; i < count; i++)
				if (src[i] != transColor) dest[i] = src[i];
		}
	}
	Mask_MarkDirty(rect.left, rect.top, rect.right, rect.bottom);
}

// マスク画面のバッファを作る。既にあれば、大きいほうに合わせて作り直し、中身を残す
static int Mask_CreateScreenBuffer(int Width, int Height)
{
	if (Width <= 0 || Height <= 0) return -1;

	if (g_Mask.MaskBuffer != nullptr)
	{
		Width = (std::max)(Width, g_Mask.MaskBufferSizeX);
		Height = (std::max)(Height, g_Mask.MaskBufferSizeY);
		if (Width == g_Mask.MaskBufferSizeX && Height == g_Mask.MaskBufferSizeY) return 0;
	}

	unsigned char* buffer = nullptr;
	int pitch = 0;
	if (Mask_CreateSurface(&buffer, &pitch, Width, Height) < 0) return -1;

	if (g_Mask.MaskBuffer != nullptr)
	{
		for (int y = 0; y < g_Mask.MaskBufferSizeY; y++)
			std::memcpy(buffer + (size_t)pitch * (size_t)y, g_Mask.MaskBuffer + (size_t)g_Mask.MaskBufferPitch * (size_t)y,
				(size_t)g_Mask.MaskBufferSizeX);
		std::free(g_Mask.MaskBuffer);
	}

	g_Mask.MaskBuffer = buffer;
	g_Mask.MaskBufferPitch = pitch;
	g_Mask.MaskBufferSizeX = Width;
	g_Mask.MaskBufferSizeY = Height;
	GraphicMask_MarkAllDirty();
	return 0;
}

// ------------------------------------------------------------------------------------------------
// マスク画面
// ------------------------------------------------------------------------------------------------
int CreateMaskScreen(void)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	Mask_BeforeChange();
	int sizeX = 0, sizeY = 0;
	GetScreenState(&sizeX, &sizeY, nullptr);
	if (Mask_CreateScreenBuffer(sizeX, sizeY) < 0) return -1;

	g_Mask.CreateMaskFlag = TRUE;
	g_Mask.MaskValidFlag = g_Mask.MaskUseFlag && g_Mask.CreateMaskFlag;

	// 作ったあとは、必ずマスクを有効にする( 本家と同じ )
	SetUseMaskScreenFlag(TRUE);
	return 0;
}

int DeleteMaskScreen(void)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	Mask_BeforeChange();
	if (g_Mask.MaskUseFlag) SetUseMaskScreenFlag(FALSE);

	if (g_Mask.MaskBuffer != nullptr)
	{
		std::free(g_Mask.MaskBuffer);
		g_Mask.MaskBuffer = nullptr;
	}
	g_Mask.HasDirty = FALSE;

	g_Mask.CreateMaskFlag = FALSE;
	g_Mask.MaskValidFlag = g_Mask.MaskUseFlag && g_Mask.CreateMaskFlag;
	return 0;
}

int SetUseMaskScreenFlag(int ValidFlag)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;
	if (g_Mask.MaskBuffer == nullptr) return -1;

	Mask_BeforeChange();
	g_Mask.MaskUseFlag = ValidFlag;
	g_Mask.MaskValidFlag = g_Mask.MaskUseFlag && g_Mask.CreateMaskFlag;
	return 0;
}

int SetMaskReverseEffectFlag(int ReverseFlag)
{
	// 本家は保存するだけ( 初期化の有無も見ない )。描画の前に積んだ分は、今の設定で出し切る
	if (g_Mask.InitializeFlag != FALSE) Mask_BeforeChange();
	g_Mask.MaskReverseEffectFlag = ReverseFlag;
	return 0;
}

int GetUseMaskScreenFlag(void)
{
	// 本家は、初期化の有無も、マスク画面の有無も見ずに、設定の値を返す
	return g_Mask.MaskUseFlag;
}

int SetMaskScreenGraph(int GraphHandle)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	if (GraphHandle == -1)
	{
		GraphHandle = 0; // 解除
	}
	else
	{
		// 無効なハンドルや、描画対象にできない( MakeScreen の画面でない )画像は、エラー
		GraphicHandleData* pGraph = GraphicImage_Find(GraphHandle);
		if (pGraph == nullptr || !pGraph->IsScreen) return -1;
	}

	// 今までと同じなら、何もしない
	if (GraphHandle == g_Mask.MaskScreenGraphHandle) return 0;

	// 積んでいる描画は、今の設定で出し切る
	Mask_BeforeChange();
	g_Mask.MaskScreenGraphHandle = GraphHandle;
	return 0;
}

int SetMaskScreenGraphUseChannel(int UseChannel)
{
	if (UseChannel < 0 || UseChannel > DX_MASKGRAPH_CH_B) return -1;

	if (g_Mask.InitializeFlag != FALSE) Mask_BeforeChange();
	g_Mask.MaskScreenGraphHandleUseChannel = UseChannel;
	return 0;
}

int FillMaskScreen(int Flag)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;
	if (g_Mask.MaskBuffer == nullptr) return -1;

	// 描画先の高さの分だけ塗る( 本家と同じ。バッファより高い描画先のときは、バッファの外まで書く )
	int w = 0, h = 0;
	if (GetDrawScreenSize(&w, &h) != 0) return -1;
	Mask_BeforeChange();
	if (h > 0)
	{
		std::memset(g_Mask.MaskBuffer, Flag ? 0xff : 0, (size_t)g_Mask.MaskBufferPitch * (size_t)h);
		Mask_MarkDirty(0, 0, g_Mask.MaskBufferSizeX, h);
	}
	return 0;
}

// ------------------------------------------------------------------------------------------------
// マスクデータ
//   作る関数( MakeMask / LoadMask / LoadDivMask )は、SetUseASyncLoadFlag( TRUE ) のとき、非同期で作る。
//   作り方は、サウンドと同じ( ジョブを登録して、すぐにハンドルを返す。完了前の公開関数は、完了まで待つ )
// ------------------------------------------------------------------------------------------------
// 画像から、マスクデータ( Mask )の中身を作る。各画素の青の値が、マスクの値になる
//   Pixels：RGBA8、幅 ImageWidth。( OffsetX, OffsetY ) から、Width x Height の分を使う
static int Mask_CreateFromPixels(MaskHandleData* Mask, int Width, int Height, const unsigned char* Pixels, int ImageWidth,
	int OffsetX, int OffsetY)
{
	if (Mask_CreateSurface(&Mask->SrcData, &Mask->SrcDataPitch, Width, Height) < 0) return -1;
	Mask->MaskWidth = Width;
	Mask->MaskHeight = Height;
	Mask->TransMode = DX_MASKTRANS_BLACK;

	for (int y = 0; y < Height; y++)
	{
		const unsigned char* src = Pixels + ((size_t)(OffsetY + y) * (size_t)ImageWidth + (size_t)OffsetX) * 4 + 2;
		unsigned char* dest = Mask->SrcData + (size_t)y * (size_t)Mask->SrcDataPitch;
		for (int x = 0; x < Width; x++) dest[x] = src[(size_t)x * 4];
	}
	return 0;
}

// 作った結果を、ハンドルに残して、非同期のカウントを減らす( ワーカーから呼ぶ )
static void Mask_FinishASync(int MaskHandle, int Result)
{
	HandleInfo* info = HandleTable_Find(Mask_GetTable(), MaskHandle);
	if (info != nullptr) info->ASyncLoadResult = Result;
	DecASyncLoadCount(MaskHandle);
}

// --- MakeMask
static int Mask_MakeMask_Static(int MaskHandle, int Width, int Height)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	MaskHandleData* mask = Mask_Find(MaskHandle);
	if (mask == nullptr) return -1;

	if (Mask_CreateSurface(&mask->SrcData, &mask->SrcDataPitch, Width, Height) < 0) return -1;
	mask->MaskWidth = Width;
	mask->MaskHeight = Height;
	mask->TransMode = DX_MASKTRANS_BLACK;
	return 0;
}

static int Mask_MakeMask_UseGParam(int Width, int Height, int ASyncLoadFlag)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	HandleTable* table = Mask_GetTable();
	const int maskHandle = HandleTable_Add(table, FALSE, -1);
	if (maskHandle == -1) return -1;

	if (ASyncLoadFlag != FALSE)
	{
		// カウントは、ジョブを登録する「前」に増やす( ジョブが先に終わって減らされても、カウントが狂わないように )
		IncASyncLoadCount(maskHandle, -1);
		const int jobId = AsyncLoader_AddJob([maskHandle, Width, Height]()
		{
			const int result = Mask_MakeMask_Static(maskHandle, Width, Height);
			Mask_FinishASync(maskHandle, result);
			// 失敗したら削除する( ワーカーからなので、削除リクエストに積むだけ )
			if (result < 0) HandleTable_Sub(Mask_GetTable(), maskHandle, FALSE, TRUE);
		});
		if (jobId < 0)
		{
			DecASyncLoadCount(maskHandle);
			HandleTable_Sub(table, maskHandle, ASyncLoadFlag, FALSE);
			return -1;
		}
		SetASyncDataNumber(maskHandle, jobId);
		return maskHandle;
	}

	if (Mask_MakeMask_Static(maskHandle, Width, Height) < 0)
	{
		HandleTable_Sub(table, maskHandle, ASyncLoadFlag, FALSE);
		return -1;
	}
	return maskHandle;
}

int MakeMask(int Width, int Height)
{
	return Mask_MakeMask_UseGParam(Width, Height, GetASyncLoadFlag());
}

// 長さの手前に \0 があれば、そこまでをファイル名にする
static std::string Mask_ClipName(const char* FileName, size_t FileNameLength)
{
	size_t length = 0;
	while (length < FileNameLength && FileName[length] != '\0') length++;
	return std::string(FileName, length);
}

// --- LoadMask / CreateMaskFromMem
// 画像の読み込み元( ファイルか、メモリ上のファイルイメージ )。非同期のときは、値でワーカーに渡す
struct MaskImageSource
{
	std::string Path;
	std::vector<unsigned char> Image;
	bool FromMemory;
};

static MaskImageSource Mask_FileSource(const char* FileName)
{
	MaskImageSource source;
	source.Path = FileName;
	source.FromMemory = false;
	return source;
}

static MaskImageSource Mask_MemorySource(const void* FileImage, int FileImageSize)
{
	MaskImageSource source;
	const unsigned char* top = (const unsigned char*)FileImage;
	source.Image.assign(top, top + FileImageSize);
	source.FromMemory = true;
	return source;
}

// RGBA8 で読み込む( 失敗は NULL。解放は stbi_image_free )
static unsigned char* Mask_LoadPixels(const MaskImageSource& Source, int* Width, int* Height)
{
	int channels = 0;
	if (Source.FromMemory)
		return stbi_load_from_memory(Source.Image.data(), (int)Source.Image.size(), Width, Height, &channels, 4);
	return stbi_load(Source.Path.c_str(), Width, Height, &channels, 4);
}

static int Mask_LoadMask_Static(int MaskHandle, const MaskImageSource& Source)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	MaskHandleData* mask = Mask_Find(MaskHandle);
	if (mask == nullptr) return -1;

	int width = 0, height = 0;
	unsigned char* pixels = Mask_LoadPixels(Source, &width, &height);
	if (pixels == nullptr) return -1;

	const int result = Mask_CreateFromPixels(mask, width, height, pixels, width, 0, 0);
	stbi_image_free(pixels);
	return result;
}

static int Mask_LoadMask_UseGParam(const MaskImageSource& Source, int ASyncLoadFlag)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	HandleTable* table = Mask_GetTable();
	const int maskHandle = HandleTable_Add(table, FALSE, -1);
	if (maskHandle == -1) return -1;

	if (ASyncLoadFlag != FALSE)
	{
		IncASyncLoadCount(maskHandle, -1);
		const int jobId = AsyncLoader_AddJob([maskHandle, Source]()
		{
			const int result = Mask_LoadMask_Static(maskHandle, Source);
			Mask_FinishASync(maskHandle, result);
			if (result < 0) HandleTable_Sub(Mask_GetTable(), maskHandle, FALSE, TRUE);
		});
		if (jobId < 0)
		{
			DecASyncLoadCount(maskHandle);
			HandleTable_Sub(table, maskHandle, ASyncLoadFlag, FALSE);
			return -1;
		}
		SetASyncDataNumber(maskHandle, jobId);
		return maskHandle;
	}

	if (Mask_LoadMask_Static(maskHandle, Source) < 0)
	{
		HandleTable_Sub(table, maskHandle, ASyncLoadFlag, FALSE);
		return -1;
	}
	return maskHandle;
}

int LoadMask(const char* FileName)
{
	if (FileName == nullptr) return -1;
	return Mask_LoadMask_UseGParam(Mask_FileSource(FileName), GetASyncLoadFlag());
}

int LoadMaskWithStrLen(const char* FileName, size_t FileNameLength)
{
	if (FileName == nullptr) return -1;
	return LoadMask(Mask_ClipName(FileName, FileNameLength).c_str());
}

int CreateMaskFromMem(const void* FileImage, int FileImageSize)
{
	if (FileImage == nullptr || FileImageSize <= 0) return -1;
	return Mask_LoadMask_UseGParam(Mask_MemorySource(FileImage, FileImageSize), GetASyncLoadFlag());
}

// --- LoadDivMask
// HandleArray の AllNum 個のハンドルに、分割した画像を入れる。失敗なら -1( ハンドルは、呼んだ側が削除する )
static int Mask_LoadDivMask_Static(const MaskImageSource& Source, int AllNum, int XNum, int YNum, int XSize, int YSize, const int* HandleArray)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	int width = 0, height = 0;
	unsigned char* pixels = Mask_LoadPixels(Source, &width, &height);
	if (pixels == nullptr) return -1;

	// 分割した大きさが、元の画像からはみ出す場合は失敗( 本家と同じ判定 )
	if (XNum * XSize > width || YNum * YSize > height)
	{
		stbi_image_free(pixels);
		return -1;
	}

	int k = 0;
	for (int i = 0; k != AllNum && i < YNum; i++)
	{
		for (int j = 0; k != AllNum && j < XNum; j++, k++)
		{
			MaskHandleData* mask = Mask_Find(HandleArray[k]);
			if (mask == nullptr || Mask_CreateFromPixels(mask, XSize, YSize, pixels, width, XSize * j, YSize * i) < 0)
			{
				stbi_image_free(pixels);
				return -1;
			}
		}
	}
	stbi_image_free(pixels);
	return 0;
}

static int Mask_LoadDivMask_UseGParam(const MaskImageSource& Source, int AllNum, int XNum, int YNum, int XSize, int YSize,
	int* HandleArray, int ASyncLoadFlag)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;
	if (AllNum <= 0) return -1; // 本家は 0 だけ弾く( 負の値は、本家では異常終了する )

	HandleTable* table = Mask_GetTable();

	// 先にハンドルを AllNum 個作る( 本家と同じ )
	for (int i = 0; i < AllNum; i++) HandleArray[i] = 0;
	for (int i = 0; i < AllNum; i++)
	{
		HandleArray[i] = HandleTable_Add(table, FALSE, -1);
		if (HandleArray[i] < 0) goto ERR;
	}

	if (ASyncLoadFlag != FALSE)
	{
		// ワーカーに渡すので、ハンドルの配列は複製する
		const std::vector<int> handles(HandleArray, HandleArray + AllNum);
		for (int i = 0; i < AllNum; i++) IncASyncLoadCount(handles[i], -1);

		const int jobId = AsyncLoader_AddJob([Source, handles, AllNum, XNum, YNum, XSize, YSize]()
		{
			const int result = Mask_LoadDivMask_Static(Source, AllNum, XNum, YNum, XSize, YSize, handles.data());
			for (int i = 0; i < AllNum; i++) Mask_FinishASync(handles[i], result);
			// 失敗したら、全部削除する( ワーカーからなので、削除リクエストに積むだけ )
			if (result < 0)
				for (int i = 0; i < AllNum; i++) HandleTable_Sub(Mask_GetTable(), handles[i], FALSE, TRUE);
		});
		if (jobId < 0)
		{
			for (int i = 0; i < AllNum; i++) DecASyncLoadCount(handles[i]);
			goto ERR;
		}
		for (int i = 0; i < AllNum; i++) SetASyncDataNumber(handles[i], jobId);
		return 0;
	}

	if (Mask_LoadDivMask_Static(Source, AllNum, XNum, YNum, XSize, YSize, HandleArray) < 0) goto ERR;
	return 0;

ERR:
	for (int i = 0; i < AllNum; i++)
	{
		if (HandleArray[i] > 0) HandleTable_Sub(table, HandleArray[i], FALSE, FALSE);
		HandleArray[i] = -1;
	}
	return -1;
}

int LoadDivMask(const char* FileName, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray)
{
	if (FileName == nullptr || HandleArray == nullptr) return -1;
	return Mask_LoadDivMask_UseGParam(Mask_FileSource(FileName), AllNum, XNum, YNum, XSize, YSize, HandleArray, GetASyncLoadFlag());
}

int LoadDivMaskWithStrLen(const char* FileName, size_t FileNameLength, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray)
{
	if (FileName == nullptr) return -1;
	return LoadDivMask(Mask_ClipName(FileName, FileNameLength).c_str(), AllNum, XNum, YNum, XSize, YSize, HandleArray);
}

int CreateDivMaskFromMem(const void* FileImage, int FileImageSize, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray)
{
	if (FileImage == nullptr || FileImageSize <= 0 || HandleArray == nullptr) return -1;
	return Mask_LoadDivMask_UseGParam(Mask_MemorySource(FileImage, FileImageSize), AllNum, XNum, YNum, XSize, YSize, HandleArray,
		GetASyncLoadFlag());
}

// --- 削除と情報
int DeleteMask(int MaskHandle)
{
	return HandleTable_Sub(Mask_GetTable(), MaskHandle, GetASyncLoadFlag(), FALSE);
}

int InitMask(void)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;
	return HandleTable_SubAll(Mask_GetTable(), nullptr);
}

int GetMaskSize(int* WidthBuf, int* HeightBuf, int MaskHandle)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	const MaskHandleData* mask = Mask_Check(MaskHandle);
	if (mask == nullptr) return -1;

	if (WidthBuf) *WidthBuf = mask->MaskWidth;
	if (HeightBuf) *HeightBuf = mask->MaskHeight;
	return 0;
}

int SetDataToMask(int Width, int Height, const void* MaskData, int MaskHandle)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	MaskHandleData* mask = Mask_Check(MaskHandle);
	if (mask == nullptr) return -1;
	if (mask->MaskWidth != Width || mask->MaskHeight != Height) return -1;
	if (MaskData == nullptr) return 0;

	// 本家と同じく、描画エリアの外は転送しない
	Mask_DrawToDirectData(0, 0, mask->SrcData, mask->SrcDataPitch,
		Width, Height, (const unsigned char*)MaskData, DX_MASKTRANS_NONE);
	return 0;
}

// ------------------------------------------------------------------------------------------------
// マスク画面への描画( マスク画面のバッファを書き換える )
// ------------------------------------------------------------------------------------------------
int DrawMask(int x, int y, int MaskHandle, int TransMode)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	const MaskHandleData* mask = Mask_Check(MaskHandle);
	if (mask == nullptr) return -1;
	if (g_Mask.MaskBuffer == nullptr) return 0;

	RECT rect = { x, y, x + mask->MaskWidth, y + mask->MaskHeight };
	if (!Mask_ClipRect(&rect)) return 0;

	Mask_BeforeChange();
	const int count = rect.right - rect.left;
	for (int py = rect.top; py < rect.bottom; py++)
	{
		const unsigned char* src = mask->SrcData + (size_t)(py - y) * (size_t)mask->SrcDataPitch + (size_t)(rect.left - x);
		unsigned char* dest = g_Mask.MaskBuffer + (size_t)py * (size_t)g_Mask.MaskBufferPitch + (size_t)rect.left;
		switch (TransMode)
		{
		case DX_MASKTRANS_NONE:
			std::memcpy(dest, src, (size_t)count);
			break;
		case DX_MASKTRANS_BLACK:
			for (int i = 0; i < count; i++) dest[i] |= src[i];
			break;
		case DX_MASKTRANS_WHITE:
			for (int i = 0; i < count; i++) dest[i] &= src[i];
			break;
		default:
			break;
		}
	}
	Mask_MarkDirty(rect.left, rect.top, rect.right, rect.bottom);
	return 0;
}

int DrawFillMask(int x1, int y1, int x2, int y2, int MaskHandle)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	const MaskHandleData* mask = Mask_Check(MaskHandle);
	if (mask == nullptr) return -1;
	if (g_Mask.MaskBuffer == nullptr) return 0;
	if (x1 == x2 || y1 == y2) return 0;

	RECT rect = { x1, y1, x2, y2 };
	if (!Mask_ClipRect(&rect)) return 0;

	Mask_BeforeChange();
	// タイルの起点は、( x1, y1 )。描画エリアで切り取られても、並びはずれない
	for (int py = rect.top; py < rect.bottom; py++)
	{
		const unsigned char* srcRow = mask->SrcData + (size_t)((py - y1) % mask->MaskHeight) * (size_t)mask->SrcDataPitch;
		unsigned char* dest = g_Mask.MaskBuffer + (size_t)py * (size_t)g_Mask.MaskBufferPitch;
		for (int px = rect.left; px < rect.right; px++)
			dest[px] = srcRow[(px - x1) % mask->MaskWidth];
	}
	Mask_MarkDirty(rect.left, rect.top, rect.right, rect.bottom);
	return 0;
}

int DrawMaskToDirectData(int x, int y, int Width, int Height, const void* MaskData, int TransMode)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;
	if (g_Mask.MaskBuffer == nullptr) return 0;
	if (MaskData == nullptr) return 0;

	Mask_BeforeChange();
	Mask_DrawToDirectData(x, y, g_Mask.MaskBuffer, g_Mask.MaskBufferPitch,
		Width, Height, (const unsigned char*)MaskData, TransMode);
	return 0;
}

int DrawFillMaskToDirectData(int x1, int y1, int x2, int y2, int Width, int Height, const void* MaskData)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	// 一時的なマスクデータを作って、DrawFillMask で埋める( 本家と同じ )
	const int maskHandle = MakeMask(Width, Height);
	if (maskHandle == -1) return -1;

	SetDataToMask(Width, Height, MaskData, maskHandle);
	DrawFillMask(x1, y1, x2, y2, maskHandle);
	HandleTable_Sub(Mask_GetTable(), maskHandle, FALSE, FALSE);
	return 0;
}

int GetMaskUseFlag(void)
{
	return g_Mask.MaskUseFlag;
}

// マスク画面の矩形を、マスクデータに写す。矩形を描画先で切り取った大きさが、マスクデータと同じでないと -1
//   本家と同じく、1 行の送り幅は、書く側がマスク画面の幅、読む側がマスクデータの幅( 入れ替わっている )
//   本家がバッファの外を読み書きする分だけは、行わない
int GetMaskScreenData(int x1, int y1, int x2, int y2, int MaskHandle)
{
	if (g_Mask.InitializeFlag == FALSE) return -1;

	MaskHandleData* mask = Mask_Check(MaskHandle);
	if (mask == nullptr) return -1;
	if (g_Mask.MaskBuffer == nullptr) return 0;

	int screenX = 0, screenY = 0;
	if (GetDrawScreenSize(&screenX, &screenY) != 0) return -1;

	RECT rect = { x1, y1, x2, y2 };
	const RECT screen = { 0, 0, screenX, screenY };
	Mask_IntersectRect(&rect, screen);
	if (rect.left >= rect.right || rect.top >= rect.bottom) return -1;
	if (rect.right - rect.left != mask->MaskWidth || rect.bottom - rect.top != mask->MaskHeight) return -1;

	// 画面の外にはみ出していた分は、マスクデータの中の位置がずれる
	const size_t destTop = (size_t)(rect.top - y1) * (size_t)mask->SrcDataPitch + (size_t)(rect.left - x1);
	const size_t srcTop = (size_t)rect.top * (size_t)g_Mask.MaskBufferPitch + (size_t)rect.left;
	const size_t destSize = (size_t)mask->SrcDataPitch * (size_t)mask->MaskHeight;
	const size_t srcSize = (size_t)g_Mask.MaskBufferPitch * (size_t)g_Mask.MaskBufferSizeY;
	for (int y = 0; y < mask->MaskHeight; y++)
	{
		const size_t dest = destTop + (size_t)y * (size_t)g_Mask.MaskBufferPitch;
		const size_t src = srcTop + (size_t)y * (size_t)mask->SrcDataPitch;
		for (int x = 0; x < mask->MaskWidth; x++)
		{
			if (dest + x < destSize && src + x < srcSize) mask->SrcData[dest + x] = g_Mask.MaskBuffer[src + x];
		}
	}
	return 0;
}
