#pragma once

#include "../system/types.h"
#include <stddef.h>

// サウンド関係の公開関数（DXライブラリ互換）
// 文字列は UTF-8

#ifndef DX_HANDLETYPE_SOUND
// サウンドハンドル（本家と同じ値）
#define DX_HANDLETYPE_SOUND 3
#endif

#ifndef DX_HANDLETYPE_MUSIC
// ミュージックハンドル（本家と同じ値）
#define DX_HANDLETYPE_MUSIC 5
#endif

// ＭＩＤＩの演奏形態（SelectMidiMode）
#ifndef DX_MIDIMODE_MCI
// ＭＣＩによる演奏
#define DX_MIDIMODE_MCI                 (0)
// ＤｉｒｅｃｔＭｕｓｉｃによる演奏
#define DX_MIDIMODE_DM                  (1)
// ＤｉｒｅｃｔＭｕｓｉｃ(リバーブあり)による演奏
#define DX_MIDIMODE_DIRECT_MUSIC_REVERB (1)
// ＤｉｒｅｃｔＭｕｓｉｃ(リバーブなし)による演奏
#define DX_MIDIMODE_DIRECT_MUSIC_NORMAL (2)
// ＭＩＤＩの演奏モードの数
#define DX_MIDIMODE_NUM                 (3)
#endif

// ３Ｄサウンドリバーブエフェクトのプリセット
// デフォルト
#define DX_REVERB_PRESET_DEFAULT        (0)
// 一般的な空間
#define DX_REVERB_PRESET_GENERIC        (1)
// 精神病患者室(？)
#define DX_REVERB_PRESET_PADDEDCELL     (2)
// 部屋
#define DX_REVERB_PRESET_ROOM           (3)
// バスルーム
#define DX_REVERB_PRESET_BATHROOM       (4)
// リビングルーム
#define DX_REVERB_PRESET_LIVINGROOM     (5)
// 石の部屋
#define DX_REVERB_PRESET_STONEROOM      (6)
// 講堂
#define DX_REVERB_PRESET_AUDITORIUM     (7)
// コンサートホール
#define DX_REVERB_PRESET_CONCERTHALL    (8)
// 洞穴
#define DX_REVERB_PRESET_CAVE           (9)
// 舞台
#define DX_REVERB_PRESET_ARENA          (10)
// 格納庫
#define DX_REVERB_PRESET_HANGAR         (11)
// カーペットが敷かれた玄関
#define DX_REVERB_PRESET_CARPETEDHALLWAY (12)
// 玄関
#define DX_REVERB_PRESET_HALLWAY        (13)
// 石の廊下
#define DX_REVERB_PRESET_STONECORRIDOR  (14)
// 裏通り
#define DX_REVERB_PRESET_ALLEY          (15)
// 森
#define DX_REVERB_PRESET_FOREST         (16)
// 都市
#define DX_REVERB_PRESET_CITY           (17)
// 山
#define DX_REVERB_PRESET_MOUNTAINS      (18)
// 採石場
#define DX_REVERB_PRESET_QUARRY         (19)
// 平原
#define DX_REVERB_PRESET_PLAIN          (20)
// 駐車場
#define DX_REVERB_PRESET_PARKINGLOT     (21)
// 下水管
#define DX_REVERB_PRESET_SEWERPIPE      (22)
// 水面下
#define DX_REVERB_PRESET_UNDERWATER     (23)
// 小部屋
#define DX_REVERB_PRESET_SMALLROOM      (24)
// 中部屋
#define DX_REVERB_PRESET_MEDIUMROOM     (25)
// 大部屋
#define DX_REVERB_PRESET_LARGEROOM      (26)
// 中ホール
#define DX_REVERB_PRESET_MEDIUMHALL     (27)
// 大ホール
#define DX_REVERB_PRESET_LARGEHALL      (28)
// 板
#define DX_REVERB_PRESET_PLATE          (29)
// プリセットの数
#define DX_REVERB_PRESET_NUM            (30)

// ３Ｄサウンドのリバーブエフェクトのパラメータ（本家と同じ。各項目の範囲も本家と同じ）
typedef struct tagSOUND3D_REVERB_PARAM
{
    // リバーブとなる出力の割合( 0.0f ～ 100.0f )
    float           WetDryMix;
    // ダイレクト パスに対する初期反射の遅延時間、ミリ秒( 0 ～ 300 )
    unsigned int    ReflectionsDelay;
    // 初期反射に対するリバーブの遅延時間、ミリ秒( 0 ～ 85 )
    unsigned char   ReverbDelay;
    // 左後方出力および右後方出力の遅延時間、ミリ秒( 0 ～ 5 )
    unsigned char   RearDelay;
    // 視聴者に対する左入力の位置( 0 ～ 30 )
    unsigned char   PositionLeft;
    // 視聴者に対する右入力の位置( 0 ～ 30 )
    unsigned char   PositionRight;
    // 音源から視聴者までの距離による印象の増減( 0 ～ 30 )
    unsigned char   PositionMatrixLeft;
    // 同上( 0 ～ 30 )
    unsigned char   PositionMatrixRight;
    // 個々の壁の反射特性( 0 ～ 15 )
    unsigned char   EarlyDiffusion;
    // 個々の壁のリバーブ特性( 0 ～ 15 )
    unsigned char   LateDiffusion;
    // 低周波数の減衰時間調整値( 0 ～ 12 )
    unsigned char   LowEQGain;
    // LowEQGain のフィルターの折点周波数( 0 ～ 9 )
    unsigned char   LowEQCutoff;
    // 高周波数の減衰時間調整値( 0 ～ 8 )
    unsigned char   HighEQGain;
    // HighEQGain のフィルターの折点周波数( 0 ～ 14 )
    unsigned char   HighEQCutoff;
    // 室内エフェクトのローパス フィルターの折点周波数、Hz( 20.0f ～ 20000.0f )
    float           RoomFilterFreq;
    // 初期反射と後期残響に適用するフィルターのパス バンド強度、dB( -100.0f ～ 0.0f )
    float           RoomFilterMain;
    // 折点周波数でのパス バンド強度、dB( -100.0f ～ 0.0f )
    float           RoomFilterHF;
    // 初期反射の強度、dB( -100.0f ～ 20.0f )
    float           ReflectionsGain;
    // リバーブの強度、dB( -100.0f ～ 20.0f )
    float           ReverbGain;
    // 1 kHz における残響減衰時間、秒( 0.1f ～ )
    float           DecayTime;
    // 後期残響のモード密度、パーセント( 0.0f ～ 100.0f )
    float           Density;
    // 音響空間の見かけ上のサイズ、フィート( 1.0f ～ 100.0f )
    float           RoomSize;
} SOUND3D_REVERB_PARAM;

// 再生タイプ
// ループ再生ビット
#define DX_PLAYTYPE_LOOPBIT 0x0002
// バックグラウンド再生ビット
#define DX_PLAYTYPE_BACKBIT 0x0001
// ノーマル再生（再生が終わるまで戻らない）
#define DX_PLAYTYPE_NORMAL  0
// バックグラウンド再生
#define DX_PLAYTYPE_BACK    (DX_PLAYTYPE_BACKBIT)
// ループ再生
#define DX_PLAYTYPE_LOOP    (DX_PLAYTYPE_LOOPBIT | DX_PLAYTYPE_BACKBIT)

// 音ファイルをメモリに読みこむ（失敗で -1）。UnionHandle は今は未対応（無視する）
int LoadSoundMem(const char* FileName, int BufferNum = 3, int UnionHandle = -1);

// サウンドファイルからサウンドハンドルを作成する（LoadSoundMem の本体。LoadSoundMem は別名）
int LoadSoundMemBase(const char* FileName, int BufferNum, int UnionHandle = -1);
// 実行ファイルのリソースから音声ファイルを読み込んで、サウンドハンドルを作成する( 見つからなければ -1 )
int LoadSoundMemByResource(const char* ResourceName, const char* ResourceType, int BufferNum = 3);

// ストリーム再生（ファイルを順に読んで再生する。本家の DX_SOUNDTYPE_STREAMSTYLE）
//   本家の先読み（ProcessStreamSoundMem）は miniaudio が行うので、ProcessStreamSoundMem(All) は何もしない
// サウンドハンドルを作成する
int AddSoundData(int Handle = -1);
// 再生するファイルを足す（LoopNum：0 は 1 回、-1 は無限ループ）
int AddStreamSoundMemToFile(const char* WaveFile, int LoopNum, int SoundHandle, int StreamDataType, int UnionHandle = -1);
// 再生準備（何もしない）
int SetupStreamSoundMem(int SoundHandle);
// 再生を開始する
int PlayStreamSoundMem(int SoundHandle, int PlayType = DX_PLAYTYPE_LOOP, int TopPositionFlag = 1);
// 再生中か（1:再生中 0:停止中 -1:エラー）
int CheckStreamSoundMem(int SoundHandle);
// 再生を停止する
int StopStreamSoundMem(int SoundHandle, int IsNextLoopEnd = 0);
// 再生位置をバイト単位で設定する
int SetStreamSoundCurrentPosition(long long Byte, int SoundHandle);
// 再生位置をバイト単位で取得する
long long GetStreamSoundCurrentPosition(int SoundHandle);
// 再生位置をミリ秒単位で設定する
int SetStreamSoundCurrentTime(long long Time, int SoundHandle);
// 再生位置をミリ秒単位で取得する
long long GetStreamSoundCurrentTime(int SoundHandle);
// 周期的な処理（何もしない）
int ProcessStreamSoundMem(int SoundHandle);
// 全ハンドルの周期的な処理（何もしない）
int ProcessStreamSoundMemAll(void);
// 前奏部とループ部に分かれたファイルを読みこむ
int LoadSoundMem2(const char* FileName1, const char* FileName2);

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
// 100分の1デシベル単位 -10000 ～ 10000
int SetPanSoundMem(int PanPal, int SoundHandle);
int GetPanSoundMem(int SoundHandle);
// 100分の1デシベル単位 0 ～ 10000
int SetVolumeSoundMem(int VolumePal, int SoundHandle);
int GetVolumeSoundMem(int SoundHandle);
// 0 ～ 255
int GetVolumeSoundMem2(int SoundHandle);
int SetNextPlayPanSoundMem(int PanPal, int SoundHandle);
int SetNextPlayVolumeSoundMem(int VolumePal, int SoundHandle);
// 100分の1デシベル単位 0 ～ 10000
int SetChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);
// 0 ～ 255
int ChangeChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);
int GetChannelVolumeSoundMem(int Channel, int SoundHandle);
int GetChannelVolumeSoundMem2(int Channel, int SoundHandle);
int SetNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);
int ChangeNextPlayChannelVolumeSoundMem(int Channel, int VolumePal, int SoundHandle);

// 再生位置をサンプル単位で変更する
int SetCurrentPositionSoundMem(long long SamplePosition, int SoundHandle);

// ループ位置を設定する（再生が最後まで来たら、この位置に戻る。-1 で解除）
// ミリ秒
int SetLoopPosSoundMem(long long LoopTime, int SoundHandle);
// サンプル
int SetLoopSamplePosSoundMem(long long LoopSamplePosition, int SoundHandle);
int SetLoopTimePosSoundMem(long long LoopTime, int SoundHandle);
int SetLoopStartTimePosSoundMem(long long LoopStartTime, int SoundHandle);
int SetLoopStartSamplePosSoundMem(long long LoopStartSamplePosition, int SoundHandle);
int SetLoopAreaTimePosSoundMem(long long LoopStartTime, long long LoopEndTime, int SoundHandle);
int GetLoopAreaTimePosSoundMem(long long* LoopStartTime, long long* LoopEndTime, int SoundHandle);
int SetLoopAreaSamplePosSoundMem(long long LoopStartSamplePosition, long long LoopEndSamplePosition, int SoundHandle);
int GetLoopAreaSamplePosSoundMem(long long* LoopStartSamplePosition, long long* LoopEndSamplePosition, int SoundHandle);
// サンプル
long long GetCurrentPositionSoundMem(int SoundHandle);
int SetSoundCurrentPosition(long long Byte, int SoundHandle);
// バイト
long long GetSoundCurrentPosition(int SoundHandle);
// ミリ秒
int SetSoundCurrentTime(long long Time, int SoundHandle);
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
// コメントの数（開けない、Ogg Vorbis でないときは -1）
int GetOggCommentNum(const char* FileName);
// ファイルが開ければ 0
int GetOggComment(const char* FileName, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes);
int GetOggCommentNumWithStrLen(const char* FileName, size_t FileNameLength);
int GetOggCommentWithStrLen(const char* FileName, size_t FileNameLength, int CommentIndex, char* CommentNameBuffer, size_t CommentNameBufferBytes, char* CommentBuffer, size_t CommentBufferBytes);

// ------------------------------------------------------------------------------------------------
// ３Ｄサウンド（本家の、XAudio を使わない（既定の）方式の動き）
// ------------------------------------------------------------------------------------------------
// VECTOR は、system\types.h で定義している
// 位置・半径・速度は、Set3DSoundOneMetre の値で割って内部に持つ
// リバーブと速度は、値を覚えるだけで、音は変わらない（本家の既定の方式と同じ）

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
// 本家の既定の方式では、常に -1
int Get3DPresetReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int PresetNo);
int Set3DReverbParamSoundMemAll(const SOUND3D_REVERB_PARAM* Param, int PlaySoundOnly = 0);
int Set3DPresetReverbParamSoundMemAll(int PresetNo, int PlaySoundOnly = 0);
int Get3DReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int SoundHandle);

// ＭＩＤＩ・音楽再生（Windows は MSGS を MCI で、それ以外は TinySoundFont で鳴らす。sound_music.cpp）
// ＭＩＤＩファイルを読み込みＭＩＤＩハンドルを作成する
int LoadMusicMem(const char* FileName);
int LoadMusicMemWithStrLen(const char* FileName, size_t FileNameLength);
// ＭＩＤＩハンドルを削除する
int DeleteMusicMem(int MusicHandle);
// ＭＩＤＩハンドルをすべて削除する
int InitMusicMem(void);
// ＭＩＤＩハンドルの演奏を開始する
int PlayMusicMem(int MusicHandle, int PlayType);
// ＭＩＤＩハンドルの演奏を停止する
int StopMusicMem(int MusicHandle);
// ＭＩＤＩハンドルが演奏中かどうかを取得する( TRUE:演奏中  FALSE:停止中 )
int CheckMusicMem(int MusicHandle);
// ＭＩＤＩハンドルの再生音量をセットする
int SetVolumeMusicMem(int Volume, int MusicHandle);
// ＭＩＤＩハンドルの現在の再生位置を取得する( ミリ秒 )
int GetMusicMemPosition(int MusicHandle);
// ＭＩＤＩハンドルの周期的処理( 内部で呼ばれます )
int ProcessMusicMem(void);
// ＭＩＤＩ又はＭＰ３ファイルを演奏(再生)する
int PlayMusic(const char* FileName, int PlayType);
int PlayMusicWithStrLen(const char* FileName, size_t FileNameLength, int PlayType);
// ＭＩＤＩ又はＭＰ３ファイルが演奏(再生)中かの情報を取得する
int CheckMusic(void);
// ＭＩＤＩ又はＭＰ３ファイルの演奏(再生)停止
int StopMusic(void);
// ＭＩＤＩ又はＭＰ３ファイルの演奏(再生)の音量を設定する
int SetVolumeMusic(int Volume);
// ＭＩＤＩの現在の再生位置を取得する( ミリ秒 )
int GetMusicPosition(void);
// ＭＩＤＩの演奏形態をセットする( DX_MIDIMODE_MCI 等 )
int SelectMidiMode(int Mode);

// MP3 ファイルのタグ情報( ID3v1、ID3v2 )を取得する。取り出す文字列は、SetUseCharCodeFormat の形式( FileName は UTF-8 )。不要な項目は NULL( 大きさ 0 )でよい
//   タグが無いか、開けなければ -1。PictureGrHandle には、埋め込み画像のグラフィックハンドル( 無ければ -1 )が入る
int GetMP3TagInfo(const char* FileName, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle);
int GetMP3TagInfoWithStrLen(const char* FileName, size_t FileNameLength, char* TitleBuffer, size_t TitleBufferBytes, char* ArtistBuffer, size_t ArtistBufferBytes,
    char* AlbumBuffer, size_t AlbumBufferBytes, char* YearBuffer, size_t YearBufferBytes, char* CommentBuffer, size_t CommentBufferBytes,
    char* TrackBuffer, size_t TrackBufferBytes, char* GenreBuffer, size_t GenreBufferBytes, int* PictureGrHandle);

// ビープ音
// ビープ音周波数設定関数（0 以下と 22050 より大きい値は -1）
int SetBeepFrequency(int Freq);
// ビープ音を再生する（周波数が未設定なら 1500Hz）
int PlayBeep(void);
// ビープ音を止める
int StopBeep(void);

// ------------------------------------------------------------------------------------------------
// miniaudio のエンジン（本家にはない、この実装独自の関数）
// ------------------------------------------------------------------------------------------------
// ma_engine* を void* で返す。使う側で (ma_engine*)GetMASoundEngine() のようにキャストする
// DxLib_Init より前、または DxLib_End のあとは nullptr を返す。DxLib_End のあとは、返したポインタを使ってはいけない
void* GetMASoundEngine(void);



