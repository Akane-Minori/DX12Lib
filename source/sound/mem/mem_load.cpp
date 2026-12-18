#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/system.h"
#include "../../system/handle/handle_internal.h"
#include "../../system/handle/async_loader_internal.h"
#include "../../window/window.h"
#include <string>
#include <cstdio>
#include <windows.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <mutex>
#include <vector>


// ------------------------------------------------------------------------------------------------
// 音ファイルをメモリに読みこむ
// ------------------------------------------------------------------------------------------------

// ハンドルの中身を読みこむ（同期でも、非同期のワーカーからでも呼ぶ）。成功で 0、失敗で -1
static int LoadSoundMem_Static(int SoundHandle, const char* FileName, int BufferNum)
{
	// 本家の LoadSoundMemBase_Static / LoadSoundMemBase_UseGParam に当たる。
	// ( LOADSOUND_GPARAM に当たる、作成時の設定( 3D・ピッチ等 )は、対応する関数を作るときに足す )
    if (g_EngineInitialized == 0) return -1;

    if (BufferNum < 1) BufferNum = 1;
    if (BufferNum > MAX_BUFFER_NUM) BufferNum = MAX_BUFFER_NUM;

    // 非同期の完了を待たずに、ハンドルを引く（作っている最中のため）
    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(Sound_GetTable(), SoundHandle);
    if (data == nullptr) return -1;

    data->BufferNum = BufferNum;
    data->Sounds = (ma_sound*)std::calloc((size_t)BufferNum, sizeof(ma_sound));
    if (data->Sounds == nullptr) return -1;

    // MA_SOUND_FLAG_DECODE : 先に全部デコードしてメモリに置く（ストリームではない）
    for (int i = 0; i < BufferNum; i++)
    {
        if (ma_sound_init_from_file(&g_SoundEngine, FileName, MA_SOUND_FLAG_DECODE, NULL, NULL, &data->Sounds[i]) != MA_SUCCESS)
        {
            // 作りかけの分は、ハンドルを削除するときに SoundHandle_Terminate が片付ける
            return -1;
        }
        data->InitializedNum = i + 1;
    }
    return 0;
}

// 音を読みこむ（本家の LoadSoundMemBase_UseGParam）。成功でハンドル、失敗で -1
//   ASyncLoadFlag : 非同期で読みこむか
//   ASyncThread   : 非同期のワーカーから呼んでいるか（内部用。公開関数からは FALSE）
int LoadSoundMemBase_UseGParam(const char* FileName, int BufferNum, int UnionHandle, int ASyncLoadFlag, int ASyncThread)
{
    // 未対応
    (void)UnionHandle;
    if (g_EngineInitialized == 0 || FileName == nullptr) return -1;

    HandleTable* table = Sound_GetTable();
    const int soundHandle = HandleTable_Add(table, ASyncThread, -1);
    if (soundHandle == -1) return -1;

    // 3D サウンドにするかは、呼んだ時点の設定で決める（非同期でも、ここで決める。本家と同じ）
    Sound3D_InitHandle((SoundHandleData*)HandleTable_Find(table, soundHandle), Sound3D_GetCreateFlag());

    if (ASyncLoadFlag != FALSE && ASyncThread == FALSE)
    {
        // 非同期：ジョブを登録して、すぐに戻る
        //   ワーカーに渡すので、文字列は複製する。
        //   カウントは、ジョブを登録する「前」に増やす（ジョブが先に終わって減らされても、カウントが狂わないように）
        const std::string path = FileName;
        IncASyncLoadCount(soundHandle, -1);

        const int jobId = AsyncLoader_AddJob([soundHandle, path, BufferNum]()
        {
            const int result = LoadSoundMem_Static(soundHandle, path.c_str(), BufferNum);

            // 読みこみの結果を、ハンドルに残す（待っている間に消えていたら、何もしない）
            HandleInfo* info = HandleTable_Find(Sound_GetTable(), soundHandle);
            if (info != nullptr) info->ASyncLoadResult = result;

            DecASyncLoadCount(soundHandle);

            // 失敗したら削除する（ワーカーからなので、削除リクエストに積むだけ）
            if (result < 0) HandleTable_Sub(Sound_GetTable(), soundHandle, FALSE, TRUE);
        });

        if (jobId < 0)
        {
            DecASyncLoadCount(soundHandle);
            HandleTable_Sub(table, soundHandle, ASyncLoadFlag, ASyncThread);
            return -1;
        }
        SetASyncDataNumber(soundHandle, jobId);
        return soundHandle;
    }

    // 同期：その場で読みこむ
    if (LoadSoundMem_Static(soundHandle, FileName, BufferNum) < 0)
    {
        if (ASyncThread != FALSE) DecASyncLoadCount(soundHandle);
        HandleTable_Sub(table, soundHandle, ASyncLoadFlag, ASyncThread);
        return -1;
    }
    if (ASyncThread != FALSE) DecASyncLoadCount(soundHandle);
    return soundHandle;
}

// 本家は、LoadSoundMemBase が本体で、LoadSoundMem はその別名
int LoadSoundMemBase(const char* FileName, int BufferNum, int UnionHandle)
{
    return LoadSoundMemBase_UseGParam(FileName, BufferNum, UnionHandle, GetASyncLoadFlag(), FALSE);
}

int LoadSoundMem(const char* FileName, int BufferNum, int UnionHandle)
{
    return LoadSoundMemBase(FileName, BufferNum, UnionHandle);
}

// リソースから読み込む。本家は、ResourceName と ResourceType から探したデータを元に、サウンドハンドルを作る
int LoadSoundMemByResource(const char* ResourceName, const char* ResourceType, int BufferNum)
{
    const HMODULE module = GetModuleHandleA(nullptr);
    const HRSRC resource = FindResourceA(module, ResourceName, ResourceType);
    if (resource == nullptr) return -1;
    const HGLOBAL global = LoadResource(module, resource);
    if (global == nullptr) return -1;
    const void* data = LockResource(global);
    const size_t size = (size_t)SizeofResource(module, resource);
    if (data == nullptr || size == 0) return -1;

    // 名前が整数( MAKEINTRESOURCE )の場合もあるので、登録名にはポインタ値を使う
    char key[64];
    snprintf(key, sizeof(key), "res://%p", data);
    if (!Sound_RegisterEncodedData(key, data, size)) return -1;
    return LoadSoundMemBase(key, BufferNum, -1);
}

// 同時再生数指定型（本家は、LoadSoundMemBase( 名前, BufferNum, -1 ) を呼ぶだけ）
int LoadSoundMemToBufNumSitei(const char* FileName, int BufferNum)
{
    return LoadSoundMemBase(FileName, BufferNum, -1);
}

// 主にＢＧＭ用（本家は、拡張子で作成するデータの種類を変えて LoadSoundMem( 名前, 1 ) を呼ぶ。
// こちらは、種類の設定がなく、常に全部デコードして持つので、LoadSoundMem( 名前, 1 ) と同じになる）
int LoadBGM(const char* FileName)
{
    return LoadSoundMem(FileName, 1, -1);
}

// ------------------------------------------------------------------------------------------------
// 音データを共有するハンドルを作る
// ------------------------------------------------------------------------------------------------
int DuplicateSoundMem(int SrcSoundHandle, int BufferNum)
{
	// 本家は、元の音データを共有して、新しい再生用バッファを作る。こちらは、元の ma_sound を複製する。
    SoundHandleData* src = Sound_Check(SrcSoundHandle);
    if (src == nullptr) return -1;
    // ストリーム再生用のハンドルは複製できない（本家と同じ）
    if (src->IsStream != 0) return -1;

    if (BufferNum > MAX_BUFFER_NUM) BufferNum = MAX_BUFFER_NUM;
    if (BufferNum < 1) return -1;

    HandleTable* table = Sound_GetTable();
    const int handle = HandleTable_Add(table, FALSE, -1);
    if (handle == -1) return -1;

    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(table, handle);
    if (data == nullptr) return -1;

    // 3D サウンドかは、元と同じ。3D サウンドのバッファ数は 1（本家と同じ）
    Sound3D_InitHandle(data, src->Is3DSound);
    if (data->Is3DSound != FALSE) BufferNum = 1;

    data->BufferNum = BufferNum;
    data->Sounds = (ma_sound*)std::calloc((size_t)BufferNum, sizeof(ma_sound));
    if (data->Sounds == nullptr)
    {
        HandleTable_Sub(table, handle, FALSE, FALSE);
        return -1;
    }

    // 音量・パンなどの設定は、引き継がない（本家も、新しいハンドルとして既定値から始める）
    for (int i = 0; i < BufferNum; i++)
    {
        if (ma_sound_init_copy(&g_SoundEngine, &src->Sounds[0], 0, NULL, &data->Sounds[i]) != MA_SUCCESS)
        {
            HandleTable_Sub(table, handle, FALSE, FALSE);
            return -1;
        }
        data->InitializedNum = i + 1;
    }
    return handle;
}

// ------------------------------------------------------------------------------------------------
// 文字列の長さを渡す版（WithStrLen）
// ------------------------------------------------------------------------------------------------
int Sound_CopyWithStrLen(const char* Str, size_t Length, std::string* Out)
{
	// 本家と同じく、長さ分だけを切り出して、終わりに 0 を付けた複製を作り、本体を呼ぶ。文字列が NULL なら -1
    if (Str == nullptr) return -1;
    Out->assign(Str, Length);
    return 0;
}

int LoadSoundMemBaseWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum, int UnionHandle)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMemBase(name.c_str(), BufferNum, UnionHandle);
}

int LoadSoundMemWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum, int UnionHandle)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMem(name.c_str(), BufferNum, UnionHandle);
}

int LoadSoundMemToBufNumSiteiWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadSoundMemToBufNumSitei(name.c_str(), BufferNum);
}

int LoadBGMWithStrLen(const char* FileName, size_t FileNameLength)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return LoadBGM(name.c_str());
}

int LoadSoundMem2WithStrLen(const char* FileName1, size_t FileName1Length, const char* FileName2, size_t FileName2Length)
{
    std::string name1;
    std::string name2;
    if (Sound_CopyWithStrLen(FileName1, FileName1Length, &name1) != 0) return -1;
    if (Sound_CopyWithStrLen(FileName2, FileName2Length, &name2) != 0) return -1;
    return LoadSoundMem2(name1.c_str(), name2.c_str());
}

// 前奏部とループ部に分かれたサウンドファイルを読みこむ（本家は、1 つ目を LoopNum 0、2 つ目を -1 で足す）
static int LoadSoundMem2_Static(int SoundHandle, const char* FileName1, const char* FileName2)
{
    if (g_EngineInitialized == 0) return -1;

    // 非同期の完了を待たずに、ハンドルを引く（作っている最中のため）
    SoundHandleData* data = (SoundHandleData*)HandleTable_Find(Sound_GetTable(), SoundHandle);
    if (data == nullptr) return -1;

    if (Stream_AddFile(data, FileName1, 0) != 0) return -1;
    if (Stream_AddFile(data, FileName2, -1) != 0) return -1;
    return 0;
}

int LoadSoundMem2(const char* FileName1, const char* FileName2)
{
    if (g_EngineInitialized == 0 || FileName1 == nullptr || FileName2 == nullptr) return -1;

    HandleTable* table = Sound_GetTable();
    const int soundHandle = HandleTable_Add(table, FALSE, -1);
    if (soundHandle == -1) return -1;

    Sound3D_InitHandle((SoundHandleData*)HandleTable_Find(table, soundHandle), Sound3D_GetCreateFlag());

    if (GetASyncLoadFlag() != FALSE)
    {
        // 非同期：ジョブを登録して、すぐに戻る（LoadSoundMemBase と同じ手順）
        const std::string path1 = FileName1;
        const std::string path2 = FileName2;
        IncASyncLoadCount(soundHandle, -1);

        const int jobId = AsyncLoader_AddJob([soundHandle, path1, path2]()
        {
            const int result = LoadSoundMem2_Static(soundHandle, path1.c_str(), path2.c_str());

            HandleInfo* info = HandleTable_Find(Sound_GetTable(), soundHandle);
            if (info != nullptr) info->ASyncLoadResult = result;

            DecASyncLoadCount(soundHandle);

            if (result < 0) HandleTable_Sub(Sound_GetTable(), soundHandle, FALSE, TRUE);
        });

        if (jobId < 0)
        {
            DecASyncLoadCount(soundHandle);
            HandleTable_Sub(table, soundHandle, TRUE, FALSE);
            return -1;
        }
        SetASyncDataNumber(soundHandle, jobId);
        return soundHandle;
    }

    // 同期：その場で読みこむ
    if (LoadSoundMem2_Static(soundHandle, FileName1, FileName2) < 0)
    {
        HandleTable_Sub(table, soundHandle, FALSE, FALSE);
        return -1;
    }
    return soundHandle;
}


