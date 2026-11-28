#pragma once

#include "miniaudio.h"
#include "sound.h"
#include "../system/handle/handle_internal.h"

// オーディオエンジン（sound.cpp で定義）
// 使えるのは、Sound_Init が成功してから Sound_End までの間だけ
extern ma_engine g_SoundEngine;

int Sound_Init();
int Sound_End();
int Sound_ProcessPlayFinishDelete();    // 再生が終わった「自動削除」のハンドルを削除する（ProcessMessage から呼ぶ）

// ------------------------------------------------------------------------------------------------
// サウンドハンドル（sound.cpp と sound_3d.cpp で共有する）
//   1つのハンドルが BufferNum 個の ma_sound を持つ（同じファイルを重ねて鳴らすため）。
//   同じファイルのデータは miniaudio のリソースマネージャが共有するので、メモリは増えない。
// ------------------------------------------------------------------------------------------------
const int MAX_SOUND_NUM = 32768;        // 本家と同じ
const int MAX_BUFFER_NUM = 10;          // 本家の MAX_SOUNDBUFFER_NUM
const int DX_DSBVOLUME_MIN = -10000;    // 本家と同じ
const int MAX_CHANNEL_NUM = 8;          // 本家の SOUNDBUFFER_MAX_CHANNEL_NUM

struct SoundStream;                 // ストリーム再生用のデータ（sound.cpp で定義）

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

    // ---- 3D サウンド（sound_3d.cpp）----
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

// ---- sound.cpp が提供する ----
HandleTable* Sound_GetTable();
int Sound_IsInitialized();
SoundHandleData* Sound_Check(int SoundHandle);                      // 有効なサウンドハンドルならデータ、無効なら NULL
int Sound_IsBufferPlaying(SoundHandleData* Data, int Index);
void Sound_SetBufferVolumePan(SoundHandleData* Data, int Index, int Volume, int Pan);   // 音量とパンを覚えて、反映する
void Sound_RefreshBufferVolume(SoundHandleData* Data, int Index);                       // 覚えている音量とパンを、3D の計算結果も入れて反映し直す

// ---- sound_3d.cpp が提供する ----
int Sound3D_Init();
int Sound3D_End();
int Sound3D_GetCreateFlag();                                        // SetCreate3DSoundFlag の値
void Sound3D_InitHandle(SoundHandleData* Data, int Is3DSound);      // 作った直後に呼ぶ（3D なら、リストに登録する）
void Sound3D_Unregister(int SoundHandle);                           // 削除するときに呼ぶ
void Sound3D_SetupPlay(SoundHandleData* Data, int Index);           // 再生の準備（NextPlay の反映と、3D の計算）
