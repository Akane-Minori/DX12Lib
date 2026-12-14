#pragma once

#include "../system/types.h"
#include <stddef.h>

// サウンド関係の公開関数（DXライブラリ互換）
// 文字列は UTF-8

#ifndef DX_HANDLETYPE_SOUND
#define DX_HANDLETYPE_SOUND 3 // サウンドハンドル（本家と同じ値）
#endif

#ifndef DX_HANDLETYPE_MUSIC
#define DX_HANDLETYPE_MUSIC 5 // ミュージックハンドル（本家と同じ値）
#endif

// ＭＩＤＩの演奏形態（SelectMidiMode）
#ifndef DX_MIDIMODE_MCI
#define DX_MIDIMODE_MCI                 (0)     // ＭＣＩによる演奏
#define DX_MIDIMODE_DM                  (1)     // ＤｉｒｅｃｔＭｕｓｉｃによる演奏
#define DX_MIDIMODE_DIRECT_MUSIC_REVERB (1)     // ＤｉｒｅｃｔＭｕｓｉｃ(リバーブあり)による演奏
#define DX_MIDIMODE_DIRECT_MUSIC_NORMAL (2)     // ＤｉｒｅｃｔＭｕｓｉｃ(リバーブなし)による演奏
#define DX_MIDIMODE_NUM                 (3)     // ＭＩＤＩの演奏モードの数
#endif

// ３Ｄサウンドリバーブエフェクトのプリセット
#define DX_REVERB_PRESET_DEFAULT        (0)     // デフォルト
#define DX_REVERB_PRESET_GENERIC        (1)     // 一般的な空間
#define DX_REVERB_PRESET_PADDEDCELL     (2)     // 精神病患者室(？)
#define DX_REVERB_PRESET_ROOM           (3)     // 部屋
#define DX_REVERB_PRESET_BATHROOM       (4)     // バスルーム
#define DX_REVERB_PRESET_LIVINGROOM     (5)     // リビングルーム
#define DX_REVERB_PRESET_STONEROOM      (6)     // 石の部屋
#define DX_REVERB_PRESET_AUDITORIUM     (7)     // 講堂
#define DX_REVERB_PRESET_CONCERTHALL    (8)     // コンサートホール
#define DX_REVERB_PRESET_CAVE           (9)     // 洞穴
#define DX_REVERB_PRESET_ARENA          (10)    // 舞台
#define DX_REVERB_PRESET_HANGAR         (11)    // 格納庫
#define DX_REVERB_PRESET_CARPETEDHALLWAY (12)   // カーペットが敷かれた玄関
#define DX_REVERB_PRESET_HALLWAY        (13)    // 玄関
#define DX_REVERB_PRESET_STONECORRIDOR  (14)    // 石の廊下
#define DX_REVERB_PRESET_ALLEY          (15)    // 裏通り
#define DX_REVERB_PRESET_FOREST         (16)    // 森
#define DX_REVERB_PRESET_CITY           (17)    // 都市
#define DX_REVERB_PRESET_MOUNTAINS      (18)    // 山
#define DX_REVERB_PRESET_QUARRY         (19)    // 採石場
#define DX_REVERB_PRESET_PLAIN          (20)    // 平原
#define DX_REVERB_PRESET_PARKINGLOT     (21)    // 駐車場
#define DX_REVERB_PRESET_SEWERPIPE      (22)    // 下水管
#define DX_REVERB_PRESET_UNDERWATER     (23)    // 水面下
#define DX_REVERB_PRESET_SMALLROOM      (24)    // 小部屋
#define DX_REVERB_PRESET_MEDIUMROOM     (25)    // 中部屋
#define DX_REVERB_PRESET_LARGEROOM      (26)    // 大部屋
#define DX_REVERB_PRESET_MEDIUMHALL     (27)    // 中ホール
#define DX_REVERB_PRESET_LARGEHALL      (28)    // 大ホール
#define DX_REVERB_PRESET_PLATE          (29)    // 板
#define DX_REVERB_PRESET_NUM            (30)    // プリセットの数

// ３Ｄサウンドのリバーブエフェクトのパラメータ（本家と同じ。各項目の範囲も本家と同じ）
typedef struct tagSOUND3D_REVERB_PARAM
{
    float           WetDryMix;              // リバーブとなる出力の割合( 0.0f ～ 100.0f )
    unsigned int    ReflectionsDelay;       // ダイレクト パスに対する初期反射の遅延時間、ミリ秒( 0 ～ 300 )
    unsigned char   ReverbDelay;            // 初期反射に対するリバーブの遅延時間、ミリ秒( 0 ～ 85 )
    unsigned char   RearDelay;              // 左後方出力および右後方出力の遅延時間、ミリ秒( 0 ～ 5 )
    unsigned char   PositionLeft;           // 視聴者に対する左入力の位置( 0 ～ 30 )
    unsigned char   PositionRight;          // 視聴者に対する右入力の位置( 0 ～ 30 )
    unsigned char   PositionMatrixLeft;     // 音源から視聴者までの距離による印象の増減( 0 ～ 30 )
    unsigned char   PositionMatrixRight;    // 同上( 0 ～ 30 )
    unsigned char   EarlyDiffusion;         // 個々の壁の反射特性( 0 ～ 15 )
    unsigned char   LateDiffusion;          // 個々の壁のリバーブ特性( 0 ～ 15 )
    unsigned char   LowEQGain;              // 低周波数の減衰時間調整値( 0 ～ 12 )
    unsigned char   LowEQCutoff;            // LowEQGain のフィルターの折点周波数( 0 ～ 9 )
    unsigned char   HighEQGain;             // 高周波数の減衰時間調整値( 0 ～ 8 )
    unsigned char   HighEQCutoff;           // HighEQGain のフィルターの折点周波数( 0 ～ 14 )
    float           RoomFilterFreq;         // 室内エフェクトのローパス フィルターの折点周波数、Hz( 20.0f ～ 20000.0f )
    float           RoomFilterMain;         // 初期反射と後期残響に適用するフィルターのパス バンド強度、dB( -100.0f ～ 0.0f )
    float           RoomFilterHF;           // 折点周波数でのパス バンド強度、dB( -100.0f ～ 0.0f )
    float           ReflectionsGain;        // 初期反射の強度、dB( -100.0f ～ 20.0f )
    float           ReverbGain;             // リバーブの強度、dB( -100.0f ～ 20.0f )
    float           DecayTime;              // 1 kHz における残響減衰時間、秒( 0.1f ～ )
    float           Density;                // 後期残響のモード密度、パーセント( 0.0f ～ 100.0f )
    float           RoomSize;               // 音響空間の見かけ上のサイズ、フィート( 1.0f ～ 100.0f )
} SOUND3D_REVERB_PARAM;

// 再生タイプ
#define DX_PLAYTYPE_LOOPBIT 0x0002 // ループ再生ビット
#define DX_PLAYTYPE_BACKBIT 0x0001 // バックグラウンド再生ビット
#define DX_PLAYTYPE_NORMAL  0                                       // ノーマル再生（再生が終わるまで戻らない）
#define DX_PLAYTYPE_BACK    (DX_PLAYTYPE_BACKBIT)                   // バックグラウンド再生
#define DX_PLAYTYPE_LOOP    (DX_PLAYTYPE_LOOPBIT | DX_PLAYTYPE_BACKBIT) // ループ再生

// 音ファイルをメモリに読みこむ（失敗で -1）。UnionHandle は今は未対応（無視する）
int LoadSoundMem(const char* FileName, int BufferNum = 3, int UnionHandle = -1);

// サウンドファイルからサウンドハンドルを作成する（LoadSoundMem の本体。LoadSoundMem は別名）
int LoadSoundMemBase(const char* FileName, int BufferNum, int UnionHandle = -1);
// 実行ファイルのリソースから音声ファイルを読み込んで、サウンドハンドルを作成する( 見つからなければ -1 )
int LoadSoundMemByResource(const char* ResourceName, const char* ResourceType, int BufferNum = 3);

// ストリーム再生（ファイルを順に読んで再生する。本家の DX_SOUNDTYPE_STREAMSTYLE）
//   本家の先読み（ProcessStreamSoundMem）は miniaudio が行うので、ProcessStreamSoundMem(All) は何もしない
int AddSoundData(int Handle = -1);                                                                          // サウンドハンドルを作成する
int AddStreamSoundMemToFile(const char* WaveFile, int LoopNum, int SoundHandle, int StreamDataType, int UnionHandle = -1);   // 再生するファイルを足す（LoopNum：0 は 1 回、-1 は無限ループ）
int SetupStreamSoundMem(int SoundHandle);                                                                   // 再生準備（何もしない）
int PlayStreamSoundMem(int SoundHandle, int PlayType = DX_PLAYTYPE_LOOP, int TopPositionFlag = 1);          // 再生を開始する
int CheckStreamSoundMem(int SoundHandle);                                                                   // 再生中か（1:再生中 0:停止中 -1:エラー）
int StopStreamSoundMem(int SoundHandle, int IsNextLoopEnd = 0);                                             // 再生を停止する
int SetStreamSoundCurrentPosition(long long Byte, int SoundHandle);                                         // 再生位置をバイト単位で設定する
long long GetStreamSoundCurrentPosition(int SoundHandle);                                                   // 再生位置をバイト単位で取得する
int SetStreamSoundCurrentTime(long long Time, int SoundHandle);                                             // 再生位置をミリ秒単位で設定する
long long GetStreamSoundCurrentTime(int SoundHandle);                                                       // 再生位置をミリ秒単位で取得する
int ProcessStreamSoundMem(int SoundHandle);                                                                 // 周期的な処理（何もしない）
int ProcessStreamSoundMemAll(void);                                                                         // 全ハンドルの周期的な処理（何もしない）
int LoadSoundMem2(const char* FileName1, const char* FileName2);                                            // 前奏部とループ部に分かれたファイルを読みこむ

// 同時再生数指定型（LoadSoundMem を使うこと）
int LoadSoundMemToBufNumSitei(const char* FileName, int BufferNum);

// 主にＢＧＭを読み込むための関数
int LoadBGM(const char* FileName);

// 既にメモリに読み込んである音データを使う、新しいサウンドハンドルを作る（失敗で -1）
int DuplicateSoundMem(int SrcSoundHandle, int BufferNum = 3);

// 音ファイルを再生する（成功で 0、失敗で -1）。同時に1つだけ
int PlaySoundFile(const char* FileName, int PlayType);

// 音ファイルが再生中か調べる（1:再生中 0:停止中 -1:エラー）
int CheckSoundFile(void);

// 音ファイルの再生を止める
int StopSoundFile(void);

// 音ファイルの音量を設定する（0 ～ 255）
int SetVolumeSoundFile(int VolumePal);

// 旧名称
int PlaySound(const char* FileName, int PlayType);
int PlaySoundDX(const char* FileName, int PlayType);
int CheckSound(void);
int StopSound(void);
int SetVolumeSound(int VolumePal);

// メモリに読みこんだ音データを再生する（成功で 0、失敗で -1）
int PlaySoundMem(int SoundHandle, int PlayType, int TopPositionFlag = 1);

// メモリに読みこんだ音データが再生中か調べる（1:再生中 0:停止中 -1:エラー）
int CheckSoundMem(int SoundHandle);

// メモリに読み込んだ音データの再生を止める（成功で 0、失敗で -1）
int StopSoundMem(int SoundHandle, int IsNextLoopEnd = 0);

// メモリに読みこんだ音データを削除する（成功で 0、失敗で -1）
int DeleteSoundMem(int SoundHandle);

// メモリに読みこんだ音データをすべて消去する
int InitSoundMem(void);

// 音量を設定する（0〜255）
int ChangeVolumeSoundMem(int VolumePal, int SoundHandle);

// パンを設定する（-255〜255）
int ChangePanSoundMem(int PanPal, int SoundHandle);

// 次の再生にだけ使う音量・パンを設定する
int ChangeNextPlayVolumeSoundMem(int VolumePal, int SoundHandle);
int ChangeNextPlayPanSoundMem(int PanPal, int SoundHandle);

// 音量の計算式を、Ver3.10c 以前のものにするか（TRUE：旧式  FALSE：新式（既定））。音量・パンの変換と、GetChannelVolumeSoundMem2 などに効く
int SetUseOldVolumeCalcFlag(int Flag);

// 再生周波数を設定する（-1 または 0 で、元の周波数）
int SetFrequencySoundMem(int FrequencyPal, int SoundHandle);
int GetFrequencySoundMem(int SoundHandle);
int ResetFrequencySoundMem(int SoundHandle);
int SetNextPlayFrequencySoundMem(int FrequencyPal, int SoundHandle);
int SetPanSoundMem(int PanPal, int SoundHandle);            // 100分の1デシベル単位 -10000 ～ 10000
int GetPanSoundMem(int SoundHandle);
int SetVolumeSoundMem(int VolumePal, int SoundHandle);      // 100分の1デシベル単位 0 ～ 10000
int GetVolumeSoundMem(int SoundHandle);
int GetVolumeSoundMem2(int SoundHandle);                    // 0 ～ 255
int SetNextPlayPanSoundMem(int PanPal, int SoundHandle);
int SetNextPlayVolumeSoundMem(int VolumePal, int SoundHandle);
int SetChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);      // 100分の1デシベル単位 0 ～ 10000
int ChangeChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);   // 0 ～ 255
int GetChannelVolumeSoundMem(int Channel, int SoundHandle);
int GetChannelVolumeSoundMem2(int Channel, int SoundHandle);
int SetNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);
int ChangeNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);

// 再生位置をサンプル単位で変更する
int SetCurrentPositionSoundMem(long long SamplePosition, int SoundHandle);

// ループ位置を設定する（再生が最後まで来たら、この位置に戻る。-1 で解除）
int SetLoopPosSoundMem(long long LoopTime, int SoundHandle);        // ミリ秒
int SetLoopSamplePosSoundMem(long long LoopSamplePosition, int SoundHandle); // サンプル
int SetLoopTimePosSoundMem(long long LoopTime, int SoundHandle);
int SetLoopStartTimePosSoundMem(long long LoopStartTime, int SoundHandle);
int SetLoopStartSamplePosSoundMem(long long LoopStartSamplePosition, int SoundHandle);
int SetLoopAreaTimePosSoundMem(long long LoopStartTime, long long LoopEndTime, int SoundHandle);
int GetLoopAreaTimePosSoundMem(long long* LoopStartTime, long long* LoopEndTime, int SoundHandle);
int SetLoopAreaSamplePosSoundMem(long long LoopStartSamplePosition, long long LoopEndSamplePosition, int SoundHandle);
int GetLoopAreaSamplePosSoundMem(long long* LoopStartSamplePosition, long long* LoopEndSamplePosition, int SoundHandle);
long long GetCurrentPositionSoundMem(int SoundHandle);      // サンプル
int SetSoundCurrentPosition(long long Byte, int SoundHandle);
long long GetSoundCurrentPosition(int SoundHandle);         // バイト
int SetSoundCurrentTime(long long Time, int SoundHandle);   // ミリ秒
long long GetSoundCurrentTime(int SoundHandle);
long long GetSoundTotalSample(int SoundHandle);
long long GetSoundTotalTime(int SoundHandle);
int SetPlayFinishDeleteSoundMem(int DeleteFlag, int SoundHandle);

// 文字列の長さを渡す版（本家と同じ。長さ分だけを使う。文字列が NULL なら -1）
int LoadSoundMemBaseWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum, int UnionHandle = -1);
int LoadSoundMemWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum = 3, int UnionHandle = -1);
int LoadSoundMemToBufNumSiteiWithStrLen(const char* FileName, size_t FileNameLength, int BufferNum);
int LoadBGMWithStrLen(const char* FileName, size_t FileNameLength);
int LoadSoundMem2WithStrLen(const char* FileName1, size_t FileName1Length, const char* FileName2, size_t FileName2Length);
int AddStreamSoundMemToFileWithStrLen(const char* WaveFile, size_t WaveFilePathLength, int LoopNum, int SoundHandle, int StreamDataType, int UnionHandle = -1);
int PlaySoundFileWithStrLen(const char* FileName, size_t FileNameLength, int PlayType);
int PlaySoundWithStrLen(const char* FileName, size_t FileNameLength, int PlayType);
int PlaySoundDXWithStrLen(const char* FileName, size_t FileNameLength, int PlayType);

// Ogg ファイルのコメント情報（Ogg Vorbis のみ。sound_tag.cpp。文字列は UTF-8）
int GetOggCommentNum(const char* FileName);                                                         // コメントの数（開けない、Ogg Vorbis でないときは -1）
int GetOggComment(const char* FileName, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes);   // ファイルが開ければ 0
int GetOggCommentNumWithStrLen(const char* FileName, size_t FileNameLength);
int GetOggCommentWithStrLen(const char* FileName, size_t FileNameLength, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes);

// ------------------------------------------------------------------------------------------------
// ３Ｄサウンド（本家の、XAudio を使わない（既定の）方式の動き）
//   VECTOR は、system\types.h で定義している
//   位置・半径・速度は、Set3DSoundOneMetre の値で割って内部に持つ
//   リバーブと速度は、値を覚えるだけで、音は変わらない（本家の既定の方式と同じ）
// ------------------------------------------------------------------------------------------------

// 次に作成するサウンドハンドルを３Ｄサウンド用にするか（既定は FALSE）
int SetCreate3DSoundFlag(int Flag);

// ３Ｄ空間の１メートルに相当する距離を設定する（DxLib_Init より前に呼ぶ。初期化後は -1）
int Set3DSoundOneMetre(float Distance);

// リスナーの位置と前方位置を設定する
int Set3DSoundListenerPosAndFrontPos_UpVecY(VECTOR Position, VECTOR FrontPosition);
int Set3DSoundListenerPosAndFrontPosAndUpVec(VECTOR Position, VECTOR FrontPosition, VECTOR UpVector);

// リスナーの移動速度を設定する
int Set3DSoundListenerVelocity(VECTOR Velocity);

// リスナーの可聴角度範囲と、その音量倍率を設定する
int Set3DSoundListenerConeAngle(float InnerAngle, float OuterAngle);
int Set3DSoundListenerConeVolume(float InnerAngleVolume, float OuterAngleVolume);

// 音源の位置・音が聞こえる距離・移動速度を設定する（３Ｄサウンドでなければ -1）
int Set3DPositionSoundMem(VECTOR Position, int SoundHandle);
int Set3DRadiusSoundMem(float Radius, int SoundHandle);
int Set3DVelocitySoundMem(VECTOR Velocity, int SoundHandle);

// 次の再生のみに使う、位置・音が聞こえる距離・移動速度を設定する
int SetNextPlay3DPositionSoundMem(VECTOR Position, int SoundHandle);
int SetNextPlay3DRadiusSoundMem(float Radius, int SoundHandle);
int SetNextPlay3DVelocitySoundMem(VECTOR Velocity, int SoundHandle);

// リバーブのパラメータ
int Set3DReverbParamSoundMem(const SOUND3D_REVERB_PARAM* Param, int SoundHandle);
int Set3DPresetReverbParamSoundMem(int PresetNo, int SoundHandle);
int Get3DPresetReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int PresetNo);    // 本家の既定の方式では、常に -1
int Set3DReverbParamSoundMemAll(const SOUND3D_REVERB_PARAM* Param, int PlaySoundOnly = 0);
int Set3DPresetReverbParamSoundMemAll(int PresetNo, int PlaySoundOnly = 0);
int Get3DReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int SoundHandle);

// ＭＩＤＩ・音楽再生（Windows は MSGS を MCI で、それ以外は TinySoundFont で鳴らす。sound_music.cpp）
int LoadMusicMem(const char* FileName);                                 // ＭＩＤＩファイルを読み込みＭＩＤＩハンドルを作成する
int LoadMusicMemWithStrLen(const char* FileName, size_t FileNameLength);
int DeleteMusicMem(int MusicHandle);                                    // ＭＩＤＩハンドルを削除する
int InitMusicMem(void);                                                 // ＭＩＤＩハンドルをすべて削除する
int PlayMusicMem(int MusicHandle, int PlayType);                        // ＭＩＤＩハンドルの演奏を開始する
int StopMusicMem(int MusicHandle);                                      // ＭＩＤＩハンドルの演奏を停止する
int CheckMusicMem(int MusicHandle);                                     // ＭＩＤＩハンドルが演奏中かどうかを取得する( TRUE:演奏中  FALSE:停止中 )
int SetVolumeMusicMem(int Volume, int MusicHandle);                     // ＭＩＤＩハンドルの再生音量をセットする
int GetMusicMemPosition(int MusicHandle);                               // ＭＩＤＩハンドルの現在の再生位置を取得する( ミリ秒 )
int ProcessMusicMem(void);                                              // ＭＩＤＩハンドルの周期的処理( 内部で呼ばれます )
int PlayMusic(const char* FileName, int PlayType);                      // ＭＩＤＩ又はＭＰ３ファイルを演奏(再生)する
int PlayMusicWithStrLen(const char* FileName, size_t FileNameLength, int PlayType);
int CheckMusic(void);                                                   // ＭＩＤＩ又はＭＰ３ファイルが演奏(再生)中かの情報を取得する
int StopMusic(void);                                                    // ＭＩＤＩ又はＭＰ３ファイルの演奏(再生)停止
int SetVolumeMusic(int Volume);                                         // ＭＩＤＩ又はＭＰ３ファイルの演奏(再生)の音量を設定する
int GetMusicPosition(void);                                             // ＭＩＤＩの現在の再生位置を取得する( ミリ秒 )
int SelectMidiMode(int Mode);                                           // ＭＩＤＩの演奏形態をセットする( DX_MIDIMODE_MCI 等 )

// MP3 ファイルのタグ情報( ID3v1、ID3v2 )を取得する。取り出す文字列は、SetUseCharCodeFormat の形式( FileName は UTF-8 )。不要な項目は NULL( 大きさ 0 )でよい
//   タグが無いか、開けなければ -1。PictureGrHandle には、埋め込み画像のグラフィックハンドル( 無ければ -1 )が入る
int GetMP3TagInfo(const char* FileName, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle);
int GetMP3TagInfoWithStrLen(const char* FileName, size_t FileNameLength, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle);

// ビープ音
int SetBeepFrequency(int Freq);    // ビープ音周波数設定関数（0 以下と 22050 より大きい値は -1）
int PlayBeep(void);                 // ビープ音を再生する（周波数が未設定なら 1500Hz）
int StopBeep(void);                 // ビープ音を止める

// ------------------------------------------------------------------------------------------------
// miniaudio のエンジン（本家にはない、この実装独自の関数）
//   ma_engine* を void* で返す。使う側で (ma_engine*)GetMASoundEngine() のようにキャストする
//   DxLib_Init より前、または DxLib_End のあとは nullptr を返す。DxLib_End のあとは、返したポインタを使ってはいけない
// ------------------------------------------------------------------------------------------------
void* GetMASoundEngine(void);


