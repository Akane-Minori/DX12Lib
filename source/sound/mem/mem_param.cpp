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


// 100分の1デシベルを、振幅の倍率にする
static float Sound_DecibelToRatio(int Hundredth)
{
    return std::pow(10.0f, (float)Hundredth / 100.0f / 20.0f);
}

// 振幅の倍率を、100分の1デシベルにする（0 以下は、下限（-10000）にする）
static int Sound_RatioToHundredthDecibel(float Ratio)
{
    if (Ratio <= 0.0f) return DX_DSBVOLUME_MIN;
    float decibel = 20.0f * std::log10(Ratio) * 100.0f;
    // int に収まらない値を作らないため
    if (decibel < (float)DX_DSBVOLUME_MIN) decibel = (float)DX_DSBVOLUME_MIN;
    if (decibel > 0.0f) decibel = 0.0f;
    return (int)decibel;
}

// 音量とパンを、バッファに反映する
//   本家の DirectSound 方式（既定）の合成を写している。
//   ・音量は -10000〜0 に収める（100分の1デシベル）
//   ・3D サウンドは、3D のパン（-1〜1）で左右を分け、3D の音量を掛けてから、音量にする
//     ( 本家は、このあとの左右の合成で、左の音量（TempVolume[0]）を右にも使う。そのまま写している )
//   ・結果は「大きい方の音量」と「小さい方を下げる量（パン）」になる。miniaudio も、全体の音量と左右のバランスで持つ
void Sound_RefreshBufferVolume(SoundHandleData* Data, int Index)
{
    // 本家の既定の方式は、チャンネル 0 だけを使う
    const int volume = Data->BufferVolume[Index][0];
    const int pan = Data->BufferPan[Index];

    int tempVolume = volume;
    if (Data->Is3DSound != FALSE)
    {
        float left = Sound_DecibelToRatio(volume);
        const float pan3D = Data->Calc3DPan[Index];
        if (pan3D < 0.0f) left *= 1.0f + pan3D;
        // 右（right *= 1.0f - pan3D）は、本家でも、このあと使われない
        tempVolume = Sound_RatioToHundredthDecibel(left * Data->Calc3DVolume[Index]);
    }
    if (tempVolume > 0) tempVolume = 0;
    else if (tempVolume < DX_DSBVOLUME_MIN) tempVolume = DX_DSBVOLUME_MIN;

    // 左右の割合（10000 が 100%）。パンが負なら右を、正なら左を下げる
    int calc0;
    int calc1;
    if (pan < 0) { calc0 = 10000; calc1 = 10000 + pan; }
    else         { calc0 = 10000 - pan; calc1 = 10000; }
    calc0 = calc0 * (tempVolume + 10000) / 10000;
    calc1 = calc1 * (tempVolume + 10000) / 10000;

    int finalVolume;
    int finalPan;
    if (calc0 > calc1)
    {
        finalVolume = calc0 - 10000;
        finalPan = (int)((float)calc1 * (10000.0f / (float)calc0)) - 10000;
    }
    else if (calc0 < calc1)
    {
        finalVolume = calc1 - 10000;
        finalPan = -((int)((float)calc0 * (10000.0f / (float)calc1)) - 10000);
    }
    else
    {
        finalVolume = calc0 - 10000;
        finalPan = 0;
    }

    // 音量は全体の倍率、パンは小さい方を下げる量（負なら右、正なら左）
    ma_sound_set_volume(&Data->Sounds[Index], Sound_DecibelToRatio(finalVolume));
    float balance = 0.0f;
    if (finalPan < 0) balance = Sound_DecibelToRatio(finalPan) - 1.0f;
    else if (finalPan > 0) balance = 1.0f - Sound_DecibelToRatio(-finalPan);
    ma_sound_set_pan(&Data->Sounds[Index], balance);
}

void Sound_SetBufferVolumePan(SoundHandleData* Data, int Index, int Volume, int Pan)
{
    // 本家の SoundBuffer_SetVolumeAll
    for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++) Data->BufferVolume[Index][ch] = Volume;
    Data->BufferPan[Index] = Pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 1 チャンネルだけ音量を変える（本家の SoundBuffer_SetVolume）
void Sound_SetBufferChannelVolume(SoundHandleData* Data, int Index, int Channel, int Volume)
{
    Data->BufferVolume[Index][Channel] = Volume;
    Sound_RefreshBufferVolume(Data, Index);
}

// パンだけ変える（本家の SoundBuffer_SetPan）
void Sound_SetBufferPan(SoundHandleData* Data, int Index, int Pan)
{
    if (Pan < -10000) Pan = -10000;
    if (Pan > 10000) Pan = 10000;
    Data->BufferPan[Index] = Pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 周波数を、バッファに反映する（0 は元の周波数。本家は、元の周波数との比で設定する）
void Sound_SetBufferFrequency(SoundHandleData* data, int Index, int Frequency)
{
    float ratio = 1.0f;
    if (Frequency > 0)
    {
        ma_uint32 sampleRate = 0;
        ma_sound_get_data_format(&data->Sounds[Index], NULL, NULL, &sampleRate, NULL, 0);
        if (sampleRate != 0) ratio = (float)Frequency / (float)sampleRate;
    }
    ma_sound_set_pitch(&data->Sounds[Index], ratio);
    data->BufferFrequency[Index] = Frequency;
}

// 元の周波数（サンプリングレート）を調べる。調べられなければ 0
int Sound_GetOriginalFrequency(SoundHandleData* data)
{
    ma_uint32 sampleRate = 0;
    ma_sound_get_data_format(&data->Sounds[0], NULL, NULL, &sampleRate, NULL, 0);
    return (int)sampleRate;
}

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

    // 本家は、0 ～ 255 に丸めてから変換する
    if (VolumePal > 255) VolumePal = 255;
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

    // 本家は、上限（0）では丸めない
    VolumePal -= 10000;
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

    // 本家は、上限（0）では丸めない
    VolumePal -= 10000;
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

    // 本家と同じ（-1 は元の周波数）
    if (FrequencyPal == -1) FrequencyPal = 0;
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

