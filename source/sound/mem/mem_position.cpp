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
// 再生位置とループ位置
// ------------------------------------------------------------------------------------------------
int SetCurrentPositionSoundMem(long long SamplePosition, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 本家と同じく、最後に再生したバッファの位置を変える
    if (ma_sound_seek_to_pcm_frame(&data->Sounds[data->BackPlayBufferNo], (ma_uint64)SamplePosition) != MA_SUCCESS) return -1;
    return 0;
}

// ミリ秒とサンプルの変換（本家の MilliSecPositionToSamplePosition / SamplePositionToMilliSecPosition。切り捨て）
//   a * b / c を、掛け算であふれないように計算する（本家は 128bit で計算する）
static long long Sound_MulDiv(long long a, long long b, long long c)
{
    return (a / c) * b + ((a % c) * b) / c;
}

long long Sound_MilliSecToSample(int SamplesPerSec, long long MilliSec)
{
    return Sound_MulDiv(MilliSec, SamplesPerSec, 1000);
}

long long Sound_SampleToMilliSec(int SamplesPerSec, long long Sample)
{
    return Sound_MulDiv(Sample, 1000, SamplesPerSec);
}

// 全長（サンプル）
long long Sound_GetTotalSample(SoundHandleData* data)
{
    ma_uint64 total = 0;
    ma_sound_get_length_in_pcm_frames(&data->Sounds[0], &total);
    return (long long)total;
}

// 1 サンプル（全チャンネル）のバイト数（本家の BufferFormat.nBlockAlign）。本家は 16bit PCM にして持つので、チャンネル数 × 2
int Sound_GetBlockAlign(SoundHandleData* data)
{
    ma_uint32 channels = 0;
    ma_sound_get_data_format(&data->Sounds[0], NULL, &channels, NULL, NULL, 0);
    return (int)channels * 2;
}

// 元の周波数（サンプリングレート）。取得できなければ 0
int Sound_GetSamplesPerSec(SoundHandleData* data)
{
    return Sound_GetOriginalFrequency(data);
}

// 最後に再生したバッファの再生位置（サンプル）
static long long Sound_GetCurrentSample(SoundHandleData* data)
{
    ma_uint64 cursor = 0;
    ma_sound_get_cursor_in_pcm_frames(&data->Sounds[data->BackPlayBufferNo], &cursor);
    return (long long)cursor;
}

// ------------------------------------------------------------------------------------------------
// 再生位置と長さ（バイト単位は、16bit PCM として数える）
// ------------------------------------------------------------------------------------------------
long long GetSoundTotalSample(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_GetTotalSample(data);
}

long long GetSoundTotalTime(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SampleToMilliSec(rate, Sound_GetTotalSample(data));
}

long long GetSoundCurrentPosition(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return GetStreamSoundCurrentPosition(SoundHandle);

    return Sound_GetCurrentSample(data) * Sound_GetBlockAlign(data);
}

long long GetCurrentPositionSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return Sound_GetCurrentSample(data);
}

long long GetSoundCurrentTime(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return GetStreamSoundCurrentTime(SoundHandle);

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SampleToMilliSec(rate, Sound_GetCurrentSample(data));
}

// バイト位置を変える。範囲の外ならエラー（本家の SoundBuffer_SetCurrentPosition と同じ。位置は DWORD に切り詰める）
static int Sound_SetCurrentByte(SoundHandleData* data, long long Byte)
{
    const int blockAlign = Sound_GetBlockAlign(data);
    if (blockAlign <= 0) return -1;

    const unsigned int newPos = (unsigned int)Byte;
    const long long sample = (long long)(newPos / (unsigned int)blockAlign);
    if (sample >= Sound_GetTotalSample(data)) return -1;

    if (ma_sound_seek_to_pcm_frame(&data->Sounds[data->BackPlayBufferNo], (ma_uint64)sample) != MA_SUCCESS) return -1;
    return 0;
}

int SetSoundCurrentPosition(long long Byte, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return SetStreamSoundCurrentPosition(Byte, SoundHandle);

    return Sound_SetCurrentByte(data, Byte);
}

int SetSoundCurrentTime(long long Time, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return SetStreamSoundCurrentTime(Time, SoundHandle);

    const int rate = Sound_GetSamplesPerSec(data);
    if (rate <= 0) return -1;
    return Sound_SetCurrentByte(data, Sound_MilliSecToSample(rate, Time) * Sound_GetBlockAlign(data));
}
