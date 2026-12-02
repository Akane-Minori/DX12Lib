#ifdef _WIN32

#include "../sound.h"
#include "../sound_internal.h"

// ------------------------------------------------------------------------------------------------
// ＭＩＤＩ演奏の環境依存処理（Windows）の入口
//   MCI（music_midi_mci.cpp）と DirectMusic（music_midi_dm.cpp）を、演奏形態（g_MidiSoundMode）を見て呼び分ける（本家の switch( SoundMode )）。
// ------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
// 演奏形態による呼び分け（本家の switch( SoundSysData.SoundMode )）
// ------------------------------------------------------------------------------------------------
static int IsDirectMusicMode()
{
    return (g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_REVERB || g_MidiSoundMode == DX_MIDIMODE_DIRECT_MUSIC_NORMAL) ? 1 : 0;
}

int MusicPF_Init()
{
    if (IsDirectMusicMode() != 0)
    {
        const int result = MusicDM_Init();

        // ローダーかパフォーマンスを作れなかったときは、MCI に切り替えて続ける（本家と同じ）
        if (result == -1) g_MidiSoundMode = DX_MIDIMODE_MCI;

        // それ以外の失敗は、サウンドシステム全体の初期化失敗（本家と同じ。Sound_Init が後始末をする）
        else if (result < 0) return -1;
    }

    return Mci_Init();
}

int MusicPF_End()
{
    Mci_End();
    MusicDM_End();
    return 0;
}

int MusicPF_Load(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Load(Data);
    return Mci_Load(Data);
}

int MusicPF_Terminate(MusicHandleData* Data)
{
    // DirectMusic のセグメントは、どの形式でも解放する（本家の TerminateMidiHandle_PF）
    MusicDM_Terminate(Data);
    return Mci_Terminate(Data);
}

int MusicPF_Play(MusicHandleData* Data, int PlayType)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Play(Data, PlayType);
    return Mci_Play(Data, PlayType);
}

int MusicPF_Stop(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Stop(Data);
    return Mci_Stop(Data);
}

int MusicPF_Check(MusicHandleData* Data)
{
    // DirectMusic は、ハンドルごとの演奏中フラグ（本家の MusicData->PlayFlag）
    if (IsDirectMusicMode() != 0) return Data->PlayFlag;
    return Mci_Check(Data);
}

int MusicPF_Process(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_Process(Data);
    return Mci_Process(Data);
}

int MusicPF_GetMemPosition(MusicHandleData* Data)
{
    if (IsDirectMusicMode() != 0) return MusicDM_GetMemPosition(Data);
    return Mci_GetMemPosition(Data);
}

int MusicPF_SetVolume(int Volume)
{
    if (IsDirectMusicMode() != 0) return MusicDM_SetVolume(Volume);
    return Mci_SetVolume(Volume);
}

int MusicPF_GetPosition()
{
    if (IsDirectMusicMode() != 0) return MusicDM_GetPosition();
    return Mci_GetPosition();
}

#endif // _WIN32
