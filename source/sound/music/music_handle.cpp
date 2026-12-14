#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/system.h"
#include "../../system/handle/handle_internal.h"
#include "../../system/handle/async_loader_internal.h"
#include "../../window/window.h"
#include <cstdlib>
#include <cstring>


HandleTable* Music_GetTable()
{
    return HandleManager_GetTable(DX_HANDLETYPE_MUSIC);
}

// 有効なミュージックハンドルなら、そのデータを返す。無効なら NULL（本家の MIDI_MASKHCHK / MIDI_MASKHCHK_ASYNC）
//   ASyncThread : 非同期のワーカーから呼ぶ場合は 0 以外（完了を待たない）
MusicHandleData* Music_Find(int MusicHandle, int ASyncThread)
{
    if (Sound_IsInitialized() == 0) return nullptr;
    if (HandleValue_GetType(MusicHandle) != DX_HANDLETYPE_MUSIC) return nullptr;
    if (ASyncThread != FALSE) return (MusicHandleData*)HandleTable_Find(Music_GetTable(), MusicHandle);
    return (MusicHandleData*)HandleTable_Check(Music_GetTable(), MusicHandle);
}

// ------------------------------------------------------------------------------------------------
// ハンドルの初期化と後始末
// ------------------------------------------------------------------------------------------------
int MusicHandle_Initialize(HandleInfo* Info)
{
    MusicHandleData* data = (MusicHandleData*)Info;
    data->Volume = 255;
    return 0;
}

int MusicHandle_Terminate(HandleInfo* Info)
{
    MusicHandleData* data = (MusicHandleData*)Info;

    // 音の再生を止める（本家は CheckMusicMem / StopMusicMem を呼ぶ。削除の途中なので、ハンドルの有効判定を通さず、直接止める）
    if (data->PlayFlag == TRUE)
    {
        g_Midi.LoopFlag = FALSE;
        MusicPF_Stop(data);
        data->PlayFlag = FALSE;
    }

    // 環境依存処理
    if (MusicPF_Terminate(data) < 0) return -1;

    // MIDI データの解放
    if (data->DataImage != nullptr)
    {
        std::memset(data->DataImage, 0, data->DataSize);
        std::free(data->DataImage);
        data->DataImage = nullptr;
    }
    return 0;
}
