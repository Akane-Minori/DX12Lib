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
// ループ位置
// ------------------------------------------------------------------------------------------------
// 覚えているループ位置を、全バッファに反映する（戻る位置〜戻り始める位置）
static void Sound_ApplyLoopPoint(SoundHandleData* data)
{
	// 本家は、ループ位置を設定するとストリーム再生に変える。こちらは変えずに、miniaudio のループ点で再現する
    const long long total = Sound_GetTotalSample(data);
    const long long begin = data->LoopSamplePosition;
    const long long end = data->LoopStartSamplePosition > 0 ? data->LoopStartSamplePosition : total;
    if (begin >= end) return;

    for (int i = 0; i < data->BufferNum; i++)
    {
        ma_data_source_set_loop_point_in_pcm_frames(ma_sound_get_data_source(&data->Sounds[i]), (ma_uint64)begin, (ma_uint64)end);
    }
}

// 初めて設定するときに、ストリーム再生に変える代わりの準備（本家は、変えるときに終端を -1 にする）
static void Sound_SetupLoop(SoundHandleData* data)
{
    if (data->LoopConverted != 0) return;
    data->LoopConverted = 1;
    data->LoopStartSamplePosition = -1;
}

// ループ位置（戻る位置）をサンプル単位で設定する。-1 で解除
int SetLoopSamplePosSoundMem(long long LoopSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 音の長さ以上の位置は設定できない（本家と同じ）
    if (Sound_GetTotalSample(data) <= LoopSamplePosition) return -1;

    if (LoopSamplePosition == -1)
    {
        data->LoopSamplePosition = 0;
    }
    else
    {
        Sound_SetupLoop(data);
        data->LoopSamplePosition = LoopSamplePosition;
    }
    Sound_ApplyLoopPoint(data);
    return 0;
}

// ループ位置（戻り始める位置）をサンプル単位で設定する。-1 で解除
int SetLoopStartSamplePosSoundMem(long long LoopStartSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (Sound_GetTotalSample(data) <= LoopStartSamplePosition) return -1;

    if (LoopStartSamplePosition == -1)
    {
        data->LoopStartSamplePosition = -1;
    }
    else
    {
        Sound_SetupLoop(data);
        data->LoopStartSamplePosition = LoopStartSamplePosition;
    }
    Sound_ApplyLoopPoint(data);
    return 0;
}

// ループ位置をミリ秒で設定する。-1 で解除
int SetLoopTimePosSoundMem(long long LoopTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    return SetLoopSamplePosSoundMem(LoopTime == -1 ? -1 : Sound_MilliSecToSample(rate, LoopTime), SoundHandle);
}

int SetLoopPosSoundMem(long long LoopTime, int SoundHandle)
{
    // 本家も同じ
    return SetLoopTimePosSoundMem(LoopTime, SoundHandle);
}

int SetLoopStartTimePosSoundMem(long long LoopStartTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    return SetLoopStartSamplePosSoundMem(LoopStartTime == -1 ? -1 : Sound_MilliSecToSample(rate, LoopStartTime), SoundHandle);
}

int SetLoopAreaSamplePosSoundMem(long long LoopStartSamplePosition, long long LoopEndSamplePosition, int SoundHandle)
{
    if (LoopStartSamplePosition >= LoopEndSamplePosition) return -1;
    if (SetLoopSamplePosSoundMem(LoopStartSamplePosition, SoundHandle) < 0) return -1;
    if (SetLoopStartSamplePosSoundMem(LoopEndSamplePosition, SoundHandle) < 0) return -1;
    return 0;
}

int SetLoopAreaTimePosSoundMem(long long LoopStartTime, long long LoopEndTime, int SoundHandle)
{
    if (LoopStartTime >= LoopEndTime) return -1;
    if (SetLoopTimePosSoundMem(LoopStartTime, SoundHandle) < 0) return -1;
    if (SetLoopStartTimePosSoundMem(LoopEndTime, SoundHandle) < 0) return -1;
    return 0;
}

int GetLoopAreaSamplePosSoundMem(long long* LoopStartSamplePosition, long long* LoopEndSamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (LoopStartSamplePosition != nullptr) *LoopStartSamplePosition = data->LoopSamplePosition;
    if (LoopEndSamplePosition != nullptr) *LoopEndSamplePosition = data->LoopStartSamplePosition;
    return 0;
}

int GetLoopAreaTimePosSoundMem(long long* LoopStartTime, long long* LoopEndTime, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    long long start = 0;
    long long end = 0;
    if (GetLoopAreaSamplePosSoundMem(&start, &end, SoundHandle) < 0) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    if (LoopStartTime != nullptr) *LoopStartTime = Sound_SampleToMilliSec(rate, start);
    if (LoopEndTime != nullptr) *LoopEndTime = Sound_SampleToMilliSec(rate, end);
    return 0;
}

