// Windows では、PlaySound は mmsystem.h のマクロで PlaySoundA（または PlaySoundW）に置き換わる。
// 呼ぶ側（利用者）が windows.h を読んでいると、PlaySound が PlaySoundA になるので、
// 定義する側も同じ状態にそろえる（sound.h より前に読む）。
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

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

// 再生が終わったら削除するハンドルのリスト（本家の PlayFinishDeleteSoundListFirst）。sound.cpp と mem_handle.cpp も使う（sound_internal.h で宣言）
std::vector<int> g_PlayFinishDeleteList;
std::mutex g_PlayFinishDeleteListMutex;
// PlaySoundFile 専用のサウンドハンドル（本家の PlayWavSoundHandle）
int g_PlayWavSoundHandle = -1;


// ------------------------------------------------------------------------------------------------
// 音ファイルを直接再生する（本家と同じく、専用のサウンドハンドルを1つだけ持つ）
// ------------------------------------------------------------------------------------------------
int PlaySoundFile(const char* FileName, int PlayType)
{
    if (g_EngineInitialized == 0) return -1;

    // 前に再生していたものは削除する
    if (g_PlayWavSoundHandle != -1)
    {
        DeleteSoundMem(g_PlayWavSoundHandle);
    }

    // 同期で読みこむ（本家と同じ）
    g_PlayWavSoundHandle = LoadSoundMemBase_UseGParam(FileName, 1, -1, FALSE, FALSE);
    if (g_PlayWavSoundHandle == -1) return -1;

    // 再生の結果は見ない（本家と同じ）
    PlaySoundMem(g_PlayWavSoundHandle, PlayType, TRUE);
    return 0;
}

int CheckSoundFile(void)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return CheckSoundMem(g_PlayWavSoundHandle);
}

int StopSoundFile(void)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return StopSoundMem(g_PlayWavSoundHandle, FALSE);
}

// 音ファイルの音量を設定する（再生用のハンドルが無ければ、何もせず 0）
int SetVolumeSoundFile(int VolumePal)
{
    if (g_EngineInitialized == 0) return -1;
    if (g_PlayWavSoundHandle == -1) return 0;
    return SetVolumeSoundMem(VolumePal, g_PlayWavSoundHandle);
}

// 旧名称（本家は、どれも別の関数を呼ぶだけ）
int PlaySoundDX(const char* FileName, int PlayType)
{
    return PlaySoundFile(FileName, PlayType);
}

int PlaySound(const char* FileName, int PlayType)
{
    return PlaySoundDX(FileName, PlayType);
}

int CheckSound(void)
{
    return CheckSoundFile();
}

int StopSound(void)
{
    return StopSoundFile();
}

int SetVolumeSound(int VolumePal)
{
    return SetVolumeSoundFile(VolumePal);
}

// ------------------------------------------------------------------------------------------------
// 再生
// ------------------------------------------------------------------------------------------------
int PlaySoundMem(int SoundHandle, int PlayType, int TopPositionFlag)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return PlayStreamSoundMem(SoundHandle, PlayType, TopPositionFlag);

    // ---- 再生準備（本家の _PlaySetupSoundMem）----
    // 前回再生したバッファの再生位置を覚えておく（TopPositionFlag が FALSE のとき、次のバッファに引き継ぐ）
    ma_uint64 position = 0;
    ma_sound_get_cursor_in_pcm_frames(&data->Sounds[data->BackPlayBufferNo], &position);

    // 今回使うバッファは、前回の次（最後まで来たら先頭に戻る）
    int use = data->BackPlayBufferNo + 1;
    if (use >= data->BufferNum) use = 0;
    data->BackPlayBufferNo = use;

    // そのバッファが再生中の場合
    if (Sound_IsBufferPlaying(data, use) != 0)
    {
        // 先頭からの再生指定ではないなら、何もせず正常終了
        if (TopPositionFlag == FALSE) return 0;

        // 再生停止
        ma_sound_stop(&data->Sounds[use]);
    }

    // 再生位置を、先頭または前回の位置にする
    ma_sound_seek_to_pcm_frame(&data->Sounds[use], TopPositionFlag == TRUE ? 0 : position);

    // 音量・パン・周波数をセットする（NextPlay の指定があればそれを使って、使ったら無効にする。本家と同じ）
    {
        for (int ch = 0; ch < MAX_CHANNEL_NUM; ch++)
        {
            int volume = data->BaseVolume[ch];
            if (data->ValidNextPlayVolume[ch]) { volume = data->NextPlayVolume[ch]; data->ValidNextPlayVolume[ch] = 0; }
            Sound_SetBufferChannelVolume(data, use, ch, volume);
        }
        int pan = data->BasePan;
        if (data->ValidNextPlayPan) { pan = data->NextPlayPan; data->ValidNextPlayPan = 0; }
        Sound_SetBufferPan(data, use, pan);
        int frequency = data->BaseFrequency;
        if (data->ValidNextPlayFrequency) { frequency = data->NextPlayFrequency; data->ValidNextPlayFrequency = 0; }
        Sound_SetBufferFrequency(data, use, frequency);
    }

    // 3D サウンドは、位置・半径・速度を反映して、3D の音量とパンを計算する
    if (data->Is3DSound != FALSE) Sound3D_SetupPlay(data, use);

    // ---- 再生（ループは DX_PLAYTYPE_LOOP のときだけ。PlayType の値は検査しない。本家と同じ）----
    ma_sound_set_looping(&data->Sounds[use], PlayType == DX_PLAYTYPE_LOOP ? MA_TRUE : MA_FALSE);
    if (ma_sound_start(&data->Sounds[use]) != MA_SUCCESS) return -1;

    // ノーマル再生は、鳴り終わるまで戻らない（待っている間もメッセージ処理を行う）
    if (PlayType == DX_PLAYTYPE_NORMAL)
    {
        while (ProcessMessage() == 0 && CheckSoundMem(SoundHandle) == 1)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 再生中か調べる
// ------------------------------------------------------------------------------------------------
int CheckSoundMem(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return CheckStreamSoundMem(SoundHandle);

    for (int i = 0; i < data->BufferNum; i++)
    {
        if (Sound_IsBufferPlaying(data, i) != 0) return 1;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 再生を止める
// ------------------------------------------------------------------------------------------------
int StopSoundMem(int SoundHandle, int IsNextLoopEnd)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (data->IsStream != 0) return StopStreamSoundMem(SoundHandle, IsNextLoopEnd);

    for (int i = 0; i < data->BufferNum; i++)
    {
        if (Sound_IsBufferPlaying(data, i) == 0) continue;

        if (IsNextLoopEnd != FALSE)
        {
            // 今のループが終わったら止める（今すぐは止めない）
            ma_sound_set_looping(&data->Sounds[i], MA_FALSE);
        }
        else
        {
            ma_sound_stop(&data->Sounds[i]);
        }
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 削除
// ------------------------------------------------------------------------------------------------
int DeleteSoundMem(int SoundHandle)
{
    if (g_EngineInitialized == 0) return -1;
    if (HandleValue_GetType(SoundHandle) != DX_HANDLETYPE_SOUND) return -1;
    return HandleTable_Sub(Sound_GetTable(), SoundHandle, FALSE, FALSE);
}

int InitSoundMem(void)
{
    if (g_EngineInitialized == 0) return -1;
    return HandleTable_SubAll(Sound_GetTable(), nullptr);
}

// ------------------------------------------------------------------------------------------------
// 再生が終わったらハンドルを自動で削除する
// ------------------------------------------------------------------------------------------------
int SetPlayFinishDeleteSoundMem(int DeleteFlag, int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return -1;

    // 今までと同じなら何もしない（本家と同じ）
    if (data->PlayFinishDeleteFlag == DeleteFlag) return 0;
    data->PlayFinishDeleteFlag = DeleteFlag;

    std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
    if (DeleteFlag != 0)
    {
        g_PlayFinishDeleteList.push_back(SoundHandle);
    }
    else
    {
        for (size_t i = 0; i < g_PlayFinishDeleteList.size(); i++)
        {
            if (g_PlayFinishDeleteList[i] == SoundHandle)
            {
                g_PlayFinishDeleteList.erase(g_PlayFinishDeleteList.begin() + (long)i);
                break;
            }
        }
    }
    return 0;
}

// 再生中ではないハンドルを削除する（本家の ProcessPlayFinishDeleteSoundMemAll）
int Sound_ProcessPlayFinishDelete()
{
    if (g_EngineInitialized == 0) return -1;

    std::vector<int> list;
    {
        std::lock_guard<std::mutex> lock(g_PlayFinishDeleteListMutex);
        list = g_PlayFinishDeleteList;
    }
    for (size_t i = 0; i < list.size(); i++)
    {
        // 削除すると、リストからも外れる
        if (CheckSoundMem(list[i]) == 0) DeleteSoundMem(list[i]);
    }
    // MIDI の周期的処理（本家の ProcessMusicMem）
    Music_Process();
    return 0;
}

int PlaySoundFileWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return PlaySoundFile(name.c_str(), PlayType);
}

int PlaySoundWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    return PlaySoundDXWithStrLen(FileName, FileNameLength, PlayType);
}

int PlaySoundDXWithStrLen(const char* FileName, size_t FileNameLength, int PlayType)
{
    std::string name;
    if (Sound_CopyWithStrLen(FileName, FileNameLength, &name) != 0) return -1;
    return PlaySoundDX(name.c_str(), PlayType);
}

