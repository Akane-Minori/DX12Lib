#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/system.h"
#include "../../system/handle/handle_internal.h"
#include "../../system/handle/async_loader_internal.h"
#include "../../window/window.h"
#include <string>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <mutex>
#include <vector>



// ------------------------------------------------------------------------------------------------
// サウンドハンドル
//   1つのハンドルが BufferNum 個の ma_sound を持つ（同じファイルを重ねて鳴らすため）。
//   同じファイルのデータは miniaudio のリソースマネージャが共有するので、メモリは増えない。
// ------------------------------------------------------------------------------------------------
HandleTable* Sound_GetTable()
{
    return HandleManager_GetTable(DX_HANDLETYPE_SOUND);
}

int SoundHandle_Initialize(HandleInfo* Info)
{
    // calloc で 0 になっているので、0 でないものだけ設定する（本家の InitializeSoundHandle と同じ）
    SoundHandleData* data = (SoundHandleData*)Info;
    data->Base3DRadius = 14.0f;
    for (int i = 0; i < MAX_BUFFER_NUM; i++)
    {
        data->Calc3DVolume[i] = 1.0f;
    }
    return 0;
}

int SoundHandle_Terminate(HandleInfo* Info)
{
    SoundHandleData* data = (SoundHandleData*)Info;
    Sound3D_Unregister(Info->Handle);
    if (data->PlayFinishDeleteFlag != 0)
    {
        std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
        for (size_t i = 0; i < g_PlayFinishDeleteList.size(); i++)
        {
            if (g_PlayFinishDeleteList[i] == Info->Handle)
            {
                g_PlayFinishDeleteList.erase(g_PlayFinishDeleteList.begin() + (long)i);
                break;
            }
        }
    }
    if (data->Sounds != nullptr)
    {
        for (int i = 0; i < data->InitializedNum; i++)
        {
            ma_sound_uninit(&data->Sounds[i]);
        }
        std::free(data->Sounds);
        data->Sounds = nullptr;
    }
    if (data->Stream != nullptr)
    {
        Stream_Destroy(data->Stream);
        data->Stream = nullptr;
    }
    return 0;
}

// 有効なサウンドハンドルなら、そのデータを返す。無効なら NULL
SoundHandleData* Sound_Check(int SoundHandle)
{
    if (g_EngineInitialized == 0) return nullptr;
    if (HandleValue_GetType(SoundHandle) != DX_HANDLETYPE_SOUND) return nullptr;
    return (SoundHandleData*)HandleTable_Check(Sound_GetTable(), SoundHandle);
}

int Sound_IsInitialized()
{
    return g_EngineInitialized;
}

int Sound_IsBufferPlaying(SoundHandleData* data, int Index)
{
    return ma_sound_is_playing(&data->Sounds[Index]) ? 1 : 0;
}
