#pragma once

#include "miniaudio.h"
#include "sound.h"
#include "../system/handle/handle_internal.h"
#include <mutex>
#include <string>
#include <vector>

// オーディオエンジン（sound.cpp で定義）
// 使えるのは、Sound_Init が成功してから Sound_End までの間だけ
extern ma_engine g_SoundEngine;

int Sound_Init();
int Sound_End();
int Sound_ProcessPlayFinishDelete();    // 再生が終わった「自動削除」のハンドルを削除する（ProcessMessage から呼ぶ）

// ------------------------------------------------------------------------------------------------
// サウンドハンドル（mem / stream / 3d の各 cpp で共有する）
//   1つのハンドルが BufferNum 個の ma_sound を持つ（同じファイルを重ねて鳴らすため）。
//   同じファイルのデータは miniaudio のリソースマネージャが共有するので、メモリは増えない。
// ------------------------------------------------------------------------------------------------
const int MAX_SOUND_NUM = 32768;        // 本家と同じ
const int MAX_BUFFER_NUM = 10;          // 本家の MAX_SOUNDBUFFER_NUM
const int DX_DSBVOLUME_MIN = -10000;    // 本家と同じ
const int MAX_CHANNEL_NUM = 8;          // 本家の SOUNDBUFFER_MAX_CHANNEL_NUM

struct SoundStream;                 // ストリーム再生用のデータ（stream/stream.cpp で定義）

struct SoundHandleData
{
    HandleInfo Info;                // 必ず先頭
    ma_sound* Sounds;               // 長さ BufferNum
    int BufferNum;                  // 同時に鳴らせる数（本家の ValidBufferNum）
    int InitializedNum;             // ma_sound_init に成功した数（後始末用）
    int BackPlayBufferNo;           // 前回再生したバッファ（本家の Normal.BackPlayBufferNo。次はその次を使う）

    // 再生のときに使う設定（本家の BaseVolume / BasePan / BaseFrequency と、NextPlay の組）
    //   音量とパンは、本家と同じ 100分の1デシベル単位（音量 0 が最大、パン 0 が中央）。
    //   calloc で 0 になるので、既定は「最大音量・中央・元の周波数」になる。
    int BaseVolume[MAX_CHANNEL_NUM];            // 音量はチャンネルごとに持つ。音への反映はチャンネル 0 だけ（本家の既定の方式と同じ）
    int BasePan;
    int BaseFrequency;              // 0 は元の周波数
    int ValidNextPlayVolume[MAX_CHANNEL_NUM];
    int NextPlayVolume[MAX_CHANNEL_NUM];
    int ValidNextPlayPan;
    int NextPlayPan;
    int ValidNextPlayFrequency;
    int NextPlayFrequency;

    // バッファごとに、最後に反映した音量とパン（3D の更新で、同じ値から計算し直すために覚える）
    int BufferVolume[MAX_BUFFER_NUM][MAX_CHANNEL_NUM];
    int BufferPan[MAX_BUFFER_NUM];
    int PlayFinishDeleteFlag;       // 再生が終わったら削除するか（SetPlayFinishDeleteSoundMem）
    // ストリーム再生（本家の DX_SOUNDTYPE_STREAMSTYLE。AddStream… で最初のファイルを足すと有効になる）
    int IsStream;
    SoundStream* Stream;
    // ループ位置（本家の STREAMFILEDATA::LoopSamplePosition / LoopStartSamplePosition）
    //   LoopSamplePosition      : 戻る位置（ループの開始）
    //   LoopStartSamplePosition : 戻り始める位置（ループの終端）。-1 と 0 以下は、音の最後
    int LoopConverted;              // ループ位置を設定したか（本家は、設定するとストリーム再生に変える）
    long long LoopSamplePosition;
    long long LoopStartSamplePosition;
    int BufferFrequency[MAX_BUFFER_NUM];    // バッファごとに、最後に設定した周波数（0 は元の周波数。本家の SOUNDBUFFER::Frequency）

    // ---- 3D サウンド（3d/3d.cpp）----
    //   位置・半径・速度は、Set3DSoundOneMetre で割った値（メートル単位）で持つ（本家と同じ）。
    int Is3DSound;                  // 3D サウンドか
    VECTOR Base3DPosition;          // 既定は (0, 0, 0)
    float Base3DRadius;             // 既定は 14.0
    VECTOR Base3DVelocity;
    int ValidNextPlay3DPosition;
    VECTOR NextPlay3DPosition;
    int ValidNextPlay3DRadius;
    float NextPlay3DRadius;
    int ValidNextPlay3DVelocity;
    VECTOR NextPlay3DVelocity;
    VECTOR EmitterPosition[MAX_BUFFER_NUM];     // バッファごとの音源の位置・半径・速度
    float EmitterRadius[MAX_BUFFER_NUM];
    VECTOR EmitterVelocity[MAX_BUFFER_NUM];
    float Calc3DVolume[MAX_BUFFER_NUM];         // 3D の計算結果（本家の DSound_Calc3DVolume / Pan）
    float Calc3DPan[MAX_BUFFER_NUM];
    int PresetReverbParam;          // 設定したプリセット（-1 は、パラメータを直接設定した）
    SOUND3D_REVERB_PARAM ReverbParam;
};

// ---- mem/mem_handle.cpp と mem/mem_param.cpp が提供する ----
HandleTable* Sound_GetTable();
int Sound_IsInitialized();
SoundHandleData* Sound_Check(int SoundHandle);                      // 有効なサウンドハンドルならデータ、無効なら NULL
int Sound_IsBufferPlaying(SoundHandleData* Data, int Index);
void Sound_SetBufferVolumePan(SoundHandleData* Data, int Index, int Volume, int Pan);   // 音量とパンを覚えて、反映する
void Sound_RefreshBufferVolume(SoundHandleData* Data, int Index);                       // 覚えている音量とパンを、3D の計算結果も入れて反映し直す

// ---- g_EngineInitialized は sound.cpp が、それ以外は mem/mem_param.cpp が提供する（mem/mem_position.cpp、stream/stream.cpp も使う）----
extern int g_EngineInitialized;
int Sound_GetOriginalFrequency(SoundHandleData* data);
void Sound_SetBufferChannelVolume(SoundHandleData* Data, int Index, int Channel, int Volume);
void Sound_SetBufferPan(SoundHandleData* Data, int Index, int Pan);
void Sound_SetBufferFrequency(SoundHandleData* data, int Index, int Frequency);

// ---- mem/mem_position.cpp が提供する（stream/stream.cpp も使う）----
long long Sound_GetTotalSample(SoundHandleData* data);
int Sound_GetBlockAlign(SoundHandleData* data);
int Sound_GetSamplesPerSec(SoundHandleData* data);
long long Sound_MilliSecToSample(int SamplesPerSec, long long MilliSec);
long long Sound_SampleToMilliSec(int SamplesPerSec, long long Sample);

// ---- stream/stream.cpp が提供する ----
void Stream_Destroy(SoundStream* s);

// ---- mem/mem_load.cpp が、music/music.cpp にも提供する ----
bool Sound_RegisterEncodedData(const char* Name, const void* Data, size_t Size);
int LoadSoundMemBase_UseGParam(const char* FileName, int BufferNum, int UnionHandle, int ASyncLoadFlag, int ASyncThread);

// ------------------------------------------------------------------------------------------------
// ミュージックハンドル（MIDI。music/music.cpp）
//   本家の MIDIHANDLEDATA / MIDISYSTEMDATA と同じ構成。環境ごとの処理（MusicPF_...）は
//   Windows が music/music_midi_win.cpp（演奏形態の呼び分け）と music/music_midi_mci.cpp（MCI）と music/music_midi_dm.cpp（DirectMusic）、それ以外が music/music_midi_tsf.cpp（TinySoundFont）
// ------------------------------------------------------------------------------------------------
const int MAX_MUSIC_NUM = 256;          // 本家の MAX_MUSIC_NUM

struct MusicHandleData
{
    HandleInfo Info;                // 必ず先頭
    void* DataImage;                // MIDI ファイルの中身（コピー）
    size_t DataSize;
    int Volume;                     // 0〜255（既定 255）
    int PlayFlag;                   // 演奏中か
    int PlayStartFlag;              // 演奏が始まったか
    int StartTime;                  // 演奏を始めた時間
    void* DirectMusicSegment;       // IDirectMusicSegment8*（DirectMusic のときだけ使う。本家の PF.DirectMusicSegmentObject）
};

struct MidiSystemData
{
    int PlayFlag;                   // 演奏中フラグ
    int PlayHandle;                 // 演奏中のハンドル
    int LoopFlag;                   // ループ演奏か
    int StartTime;
    int MemImagePlayFlag;           // 一時ファイルから演奏しているか
    int DefaultHandle;              // PlayMusic などで使うハンドル
    int DefaultHandleToSoundHandleFlag; // DefaultHandle は、サウンドハンドルか
};
extern MidiSystemData g_Midi;
extern int g_MidiSoundMode;         // ＭＩＤＩの演奏形態（DX_MIDIMODE_...）。SelectMidiMode でセットする。Sound_End では消えない（本家の SoundSysData.SoundMode）

int Music_Init();                   // Sound_Init から呼ぶ
int Music_End();                    // Sound_End から、エンジンを消す前に呼ぶ
int Music_Process();                // Sound_ProcessPlayFinishDelete から呼ぶ（ProcessMusicMem）

// ---- 環境ごとの処理（music/music_midi_win.cpp / music/music_midi_tsf.cpp が提供する。本家の ..._PF）----
int MusicPF_Init();
int MusicPF_End();
int MusicPF_Load(MusicHandleData* Data);                // 読み込みの環境依存処理
int MusicPF_Terminate(MusicHandleData* Data);
int MusicPF_Play(MusicHandleData* Data, int PlayType);  // 失敗は -1
int MusicPF_Stop(MusicHandleData* Data);
int MusicPF_Check(MusicHandleData* Data);
int MusicPF_Process(MusicHandleData* Data);
int MusicPF_GetMemPosition(MusicHandleData* Data);
int MusicPF_SetVolume(int Volume);
int MusicPF_GetPosition();

// ---- DirectMusic による演奏（music/music_midi_dm.cpp が提供する。Windows のみ。music/music_midi_win.cpp が、演奏形態を見て呼び分ける）----
#ifdef _WIN32
int Dm_Init();                                     // 0:成功  -1:MCI に切り替えて続ける失敗  -2:全体の初期化失敗にする失敗
int Dm_End();
int Dm_Load(MusicHandleData* Data);
int Dm_Terminate(MusicHandleData* Data);
int Dm_Play(MusicHandleData* Data, int PlayType);
int Dm_Stop(MusicHandleData* Data);
int Dm_Process(MusicHandleData* Data);
int Dm_GetMemPosition(MusicHandleData* Data);
int Dm_SetVolume(int Volume);
int Dm_GetPosition();
#endif

// ---- beep/beep.cpp が提供する ----
void Beep_End();                                                    // ビープ音の後始末（Sound_End から、エンジンを消す前に呼ぶ）

// ---- 3d/3d.cpp が提供する ----
int Sound3D_Init();
int Sound3D_End();
int Sound3D_GetCreateFlag();                                        // SetCreate3DSoundFlag の値
void Sound3D_InitHandle(SoundHandleData* Data, int Is3DSound);      // 作った直後に呼ぶ（3D なら、リストに登録する）
void Sound3D_Unregister(int SoundHandle);                           // 削除するときに呼ぶ
void Sound3D_SetupPlay(SoundHandleData* Data, int Index);           // 再生の準備（NextPlay の反映と、3D の計算）


// ------------------------------------------------------------------------------------------------
// ファイルの整理（mem / stream / 3d / beep / music / file のフォルダに分けた）で、ファイルをまたぐようになったもの
// ------------------------------------------------------------------------------------------------
// ---- mem/mem_handle.cpp が提供する（サウンドハンドル表の初期化と後始末。sound.cpp の Sound_Init と、mem_load.cpp が使う）----
int SoundHandle_Initialize(HandleInfo* Info);
int SoundHandle_Terminate(HandleInfo* Info);

// ---- mem/mem_play.cpp が持つ（sound.cpp と mem/mem_handle.cpp も使う）----
extern std::vector<int> g_PlayFinishDeleteList;         // 再生が終わったら削除するハンドルのリスト（本家の PlayFinishDeleteSoundListFirst）
extern std::mutex g_PlayFinishDeleteListMutex;
extern int g_PlayWavSoundHandle;                        // PlaySoundFile 専用のサウンドハンドル（本家の PlayWavSoundHandle）

// ---- mem/mem_load.cpp が提供する ----
int Sound_CopyWithStrLen(const char* Str, size_t Length, std::string* Out);     // 文字列の長さ分を複製する（WithStrLen 版が使う）

// ---- stream/stream.cpp が提供する ----
int Stream_AddFile(SoundHandleData* Data, const char* Path, int LoopNum);       // mem/mem_load.cpp の LoadSoundMem2 が使う

// ---- music/music_handle.cpp が提供する ----
HandleTable* Music_GetTable();
MusicHandleData* Music_Find(int MusicHandle, int ASyncThread);
int MusicHandle_Initialize(HandleInfo* Info);
int MusicHandle_Terminate(HandleInfo* Info);

// ---- file/file.cpp が提供する ----
int File_ReadWholeFile(const char* Path, std::vector<unsigned char>* Out);     // ファイルを丸ごと読む（パスは UTF-8）

// ---- music/music_midi_mci.cpp が提供する（Windows のみ。music/music_midi_win.cpp が、演奏形態を見て呼び分ける）----
#ifdef _WIN32
int Mci_Init();
int Mci_End();
int Mci_Load(MusicHandleData* Data);
int Mci_Terminate(MusicHandleData* Data);
int Mci_Play(MusicHandleData* Data, int PlayType);
int Mci_Stop(MusicHandleData* Data);
int Mci_Check(MusicHandleData* Data);
int Mci_Process(MusicHandleData* Data);
int Mci_GetMemPosition(MusicHandleData* Data);
int Mci_SetVolume(int Volume);
int Mci_GetPosition();
#endif

