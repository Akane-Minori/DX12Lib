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
// 音量・パン（0〜255 を、100分の1デシベルにする計算は、本家と同じ）
// ------------------------------------------------------------------------------------------------
// 音量計算式のタイプ（SetUseOldVolumeCalcFlag。本家の SoundSysData.OldVolumeTypeFlag）
//   FALSE：Ver3.10d 以降の式（既定。係数 50）  TRUE：Ver3.10c 以前の式（係数 10）
static int g_OldVolumeTypeFlag = 0;

static double Sound_VolumeCalcCoef()
{
    return g_OldVolumeTypeFlag != 0 ? 10.0 : 50.0;
}

// ChangeVolumeSoundMem、ChangeNextPlayVolumeSoundMem などの音量計算式を、Ver3.10c 以前のものにするかを設定する
int SetUseOldVolumeCalcFlag(int Flag)
{
    g_OldVolumeTypeFlag = Flag;
    return 0;
}

static int Sound_VolumeToHundredthDB(int VolumePal)
{
    if (VolumePal < 0) VolumePal = 0;
    if (VolumePal == 0) return DX_DSBVOLUME_MIN;
    int vol = (int)(std::log10(VolumePal / 255.0) * Sound_VolumeCalcCoef() * 100.0);
    if (vol < DX_DSBVOLUME_MIN) vol = DX_DSBVOLUME_MIN;
    return vol;
}

static int Sound_PanToHundredthDB(int PanPal)
{
    if (PanPal > 255) PanPal = 255;
    if (PanPal < -255) PanPal = -255;
    if (PanPal == 0) return 0;

    int pan;
    if (PanPal > 0)
    {
        if (PanPal == 255) return 10000;
        pan = -(int)(std::log10((255 - PanPal) / 255.0) * Sound_VolumeCalcCoef() * 100.0);
        if (pan > 10000) pan = 10000;
    }
    else
    {
        if (PanPal == -255) return -10000;
        pan = (int)(std::log10((255 + PanPal) / 255.0) * Sound_VolumeCalcCoef() * 100.0);
        if (pan < -10000) pan = -10000;
    }
    return pan;
}

// 再生中のものも含めて、全バッファに音量・パンを反映する
static void Sound_ApplyVolumePanAll(SoundHandleData* data)
{
    for (int i = 0; i < data->BufferNum; i++)
    {
        for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BufferVolume[i][ch] = data->BaseVolume[ch];
        Sound_SetBufferPan(data, i, data->BasePan);
    }
}

int ChangeVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BaseVolume[ch] = volume;
    Sound_ApplyVolumePanAll(data);
    return 0;
}

int ChangePanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 本家どおり、パンだけを全バッファに反映する（音量には触らない）
    const int pan = Sound_PanToHundredthDB(PanPal);
    for (int i = 0; i < data->BufferNum; i++) Sound_SetBufferPan(data, i, pan);
    data->BasePan = pan;
    return 0;
}

// 次の再生にだけ使う設定（反映は、次の PlaySoundMem のとき）
int ChangeNextPlayVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (VolumePal > 255) VolumePal = 255;   // 本家は、0 ～ 255 に丸めてから変換する
    else if (VolumePal < 0) VolumePal = 0;
    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
    {
        data->NextPlayVolume[ch] = volume;
        data->ValidNextPlayVolume[ch] = 1;
    }
    return 0;
}

int ChangeNextPlayPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->NextPlayPan = Sound_PanToHundredthDB(PanPal);
    data->ValidNextPlayPan = 1;
    return 0;
}

// 本家の SetPanSoundMem / SetVolumeSoundMem（100分の1デシベル単位）
//   パンだけ、音量だけを、全バッファに反映する。覚えている値は、そのまま返すために、丸めたものを持つ
int SetPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (PanPal > 10000) PanPal = 10000;
    if (PanPal < -10000) PanPal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferPan(data, i, PanPal);
    }
    data->BasePan = PanPal;
    return 0;
}

int SetVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    VolumePal -= 10000;     // 本家は、上限（0）では丸めない
    if (VolumePal < -10000) VolumePal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferVolumePan(data, i, VolumePal, data->BufferPan[i]);
    }
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) data->BaseVolume[ch] = VolumePal;
    return 0;
}

// 最後に再生したバッファの値を返す（本家と同じ）
int GetPanSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return data->BufferPan[data->BackPlayBufferNo];
}

int GetVolumeSoundMem(int SoundHandle)
{
    return GetChannelVolumeSoundMem(0, SoundHandle);
}

int GetVolumeSoundMem2(int SoundHandle)
{
    return GetChannelVolumeSoundMem2(0, SoundHandle);
}

int SetNextPlayPanSoundMem(int PanPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (PanPal > 10000) PanPal = 10000;
    if (PanPal < -10000) PanPal = -10000;
    data->NextPlayPan = PanPal;
    data->ValidNextPlayPan = 1;
    return 0;
}

int SetNextPlayVolumeSoundMem(int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    VolumePal -= 10000;
    if (VolumePal > 0) VolumePal = 0;
    if (VolumePal < -10000) VolumePal = -10000;
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
    {
        data->NextPlayVolume[ch] = VolumePal;
        data->ValidNextPlayVolume[ch] = 1;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// チャンネルごとの音量（音への反映は、チャンネル 0 だけ。本家の既定の方式と同じ）
// ------------------------------------------------------------------------------------------------
int SetChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    VolumePal -= 10000;     // 本家は、上限（0）では丸めない
    if (VolumePal < -10000) VolumePal = -10000;
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferChannelVolume(data, i, Channel, VolumePal);
    }
    data->BaseVolume[Channel] = VolumePal;
    return 0;
}

int ChangeChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    const int volume = Sound_VolumeToHundredthDB(VolumePal);
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferChannelVolume(data, i, Channel, volume);
    }
    data->BaseVolume[Channel] = volume;
    return 0;
}

int GetChannelVolumeSoundMem(int Channel, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    return data->BufferVolume[data->BackPlayBufferNo][Channel] + 10000;
}

int GetChannelVolumeSoundMem2(int Channel, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    const int result = data->BufferVolume[data->BackPlayBufferNo][Channel];
    const double Min = 0.0000000001;
    const double Max = 1.0;
    return (int)((std::pow(10.0f, result / (float)Sound_VolumeCalcCoef() / 100.0f) / (Max - Min)) * 255);
}

// 本家は、チャンネル番号を検査せず、範囲外に書き込む。ここでは -1 を返す
int SetNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    VolumePal -= 10000;
    if (VolumePal > 0) VolumePal = 0;
    if (VolumePal < -10000) VolumePal = -10000;
    data->NextPlayVolume[Channel] = VolumePal;
    data->ValidNextPlayVolume[Channel] = 1;
    return 0;
}

int ChangeNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (Channel < 0 || Channel >= MAX_CHANNEL_NUM) return -1;

    if (VolumePal > 255) VolumePal = 255;
    else if (VolumePal < 0) VolumePal = 0;
    data->NextPlayVolume[Channel] = Sound_VolumeToHundredthDB(VolumePal);
    data->ValidNextPlayVolume[Channel] = 1;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 周波数
// ------------------------------------------------------------------------------------------------
int SetFrequencySoundMem(int FrequencyPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (FrequencyPal == -1) FrequencyPal = 0; // 本家と同じ（-1 は元の周波数）
    for (int i = 0; i < data->BufferNum; i++)
    {
        Sound_SetBufferFrequency(data, i, FrequencyPal);
    }
    data->BaseFrequency = FrequencyPal;
    return 0;
}

// 最後に再生したバッファの周波数を返す（元の周波数のときは、元の周波数。本家の XAudio 方式と同じ）
int GetFrequencySoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    const int frequency = data->BufferFrequency[data->BackPlayBufferNo];
    if (frequency <= 0) return Sound_GetOriginalFrequency(data);
    return frequency;
}

// 元の周波数を設定し直す
int ResetFrequencySoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    return SetFrequencySoundMem(Sound_GetOriginalFrequency(data), SoundHandle);
}

int SetNextPlayFrequencySoundMem(int FrequencyPal, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (FrequencyPal == -1) FrequencyPal = 0;
    data->NextPlayFrequency = FrequencyPal;
    data->ValidNextPlayFrequency = 1;
    return 0;
}

