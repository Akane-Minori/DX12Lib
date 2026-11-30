#include "sound.h"

#include "sound_internal.h"
#include "../system/system.h"
#include "../system/handle/handle_internal.h"
#include "../system/handle/async_loader_internal.h"
#include "../window/window.h"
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

// ------------------------------------------------------------------------------------------------
// ループ位置
//   本家は、ループ位置を設定するとストリーム再生に変える。こちらは変えずに、miniaudio のループ点で再現する
// ------------------------------------------------------------------------------------------------
// 覚えているループ位置を、全バッファに反映する（戻る位置〜戻り始める位置）
static void Sound_ApplyLoopPoint(SoundHandleData* data)
{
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
    return SetLoopTimePosSoundMem(LoopTime, SoundHandle);   // 本家も同じ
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

