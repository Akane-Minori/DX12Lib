#include "../sound.h"
#include "../sound_internal.h"
#include "../../system/system.h"
#include <cmath>
#include <mutex>
#include <vector>

// ------------------------------------------------------------------------------------------------
// ３Ｄサウンド
//   本家の、XAudio を使わない（既定の）方式の計算を写している。
//   ・音量は「距離の比 × 角度の比」、パンは「リスナーの横方向の成分（上限 0.8）」
//   ・速度とリバーブは、値を覚えるだけで、音は変わらない
// ------------------------------------------------------------------------------------------------

static const float PI_F = 3.14159265358979323846f;

// ---- ベクトルの計算（VECTOR の x, y, z だけを使う）----
static VECTOR V3(float x, float y, float z)
{
    VECTOR v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}
static VECTOR V3Sub(VECTOR a, VECTOR b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
static VECTOR V3Scale(VECTOR a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
static float V3Dot(VECTOR a, VECTOR b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static VECTOR V3Cross(VECTOR a, VECTOR b) { return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float V3Size(VECTOR a) { return std::sqrt(V3Dot(a, a)); }
static VECTOR V3Normalize(VECTOR a)
{
    const float size = V3Size(a);
    if (size == 0.0f) return a;     // 長さ 0 は、そのまま（0 で割らない）
    return V3Scale(a, 1.0f / size);
}
static int V3Near(VECTOR a, VECTOR b)   // 3成分とも、差が 0.001 未満（本家の「変わっていない」の判定）
{
    return std::fabs(a.x - b.x) < 0.001f && std::fabs(a.y - b.y) < 0.001f && std::fabs(a.z - b.z) < 0.001f;
}

// ---- 全体の設定 ----
struct SoundListener
{
    VECTOR Position;
    VECTOR FrontDirection;
    VECTOR UpDirection;
    VECTOR SideDirection;
    VECTOR Velocity;
    float InnerAngle;
    float OuterAngle;
    float InnerVolume;
    float OuterVolume;
};

static SoundListener g_Listener;
static float g_3DSoundOneMetre = 1.0f;          // 3D 空間の 1 メートルに相当する距離
static int g_3DSoundOneMetreEnable = 0;         // Set3DSoundOneMetre で設定されたか
static int g_Create3DSoundFlag = 0;             // SetCreate3DSoundFlag の値

// 3D サウンドのハンドルの一覧（リスナーが動いたとき、全部を更新するため）
static std::vector<int> g_3DSoundList;
static std::mutex g_3DSoundListMutex;

// ------------------------------------------------------------------------------------------------
// 初期化と終了
// ------------------------------------------------------------------------------------------------
int Sound3D_Init()
{
    // 1メートルの設定は、初期化の前に行うので、ここでは触らない。未設定なら 1.0（本家と同じ）
    if (g_3DSoundOneMetreEnable == 0) g_3DSoundOneMetre = 1.0f;

    g_Listener.Position = V3(0.0f, 0.0f, 0.0f);
    g_Listener.FrontDirection = V3(0.0f, 0.0f, 1.0f);
    g_Listener.UpDirection = V3(0.0f, 0.0f, 0.0f);      // 本家は、既定では設定しない
    g_Listener.SideDirection = V3(1.0f, 0.0f, 0.0f);
    g_Listener.Velocity = V3(0.0f, 0.0f, 0.0f);
    g_Listener.InnerAngle = PI_F * 5.0f / 6.0f;
    g_Listener.OuterAngle = PI_F * 11.0f / 6.0f;
    g_Listener.InnerVolume = 1.0f;
    g_Listener.OuterVolume = 0.75f;
    return 0;
}

int Sound3D_End()
{
    std::lock_guard<std::mutex> lock(g_3DSoundListMutex);
    g_3DSoundList.clear();
    return 0;
}

int Sound3D_GetCreateFlag()
{
    return g_Create3DSoundFlag;
}

// 作った直後に呼ぶ。3D サウンドなら、一覧に登録する
void Sound3D_InitHandle(SoundHandleData* Data, int Is3DSound)
{
    Data->Is3DSound = Is3DSound != FALSE ? TRUE : FALSE;
    if (Data->Is3DSound == FALSE) return;

    std::lock_guard<std::mutex> lock(g_3DSoundListMutex);
    g_3DSoundList.push_back(Data->Info.Handle);
}

void Sound3D_Unregister(int SoundHandle)
{
    std::lock_guard<std::mutex> lock(g_3DSoundListMutex);
    for (size_t i = 0; i < g_3DSoundList.size(); i++)
    {
        if (g_3DSoundList[i] == SoundHandle)
        {
            g_3DSoundList.erase(g_3DSoundList.begin() + (long)i);
            return;
        }
    }
}

// ------------------------------------------------------------------------------------------------
// 3D の計算（本家の SoundBuffer_Refresh3DSoundParam_PF の、XAudio を使わない側）
// ------------------------------------------------------------------------------------------------
static void Sound3D_RefreshBuffer(SoundHandleData* Data, int Index)
{
    VECTOR listenerToEmitter = V3Sub(Data->EmitterPosition[Index], g_Listener.Position);

    // 距離（0 にならないようにする。本家と同じ）
    float distance = V3Size(listenerToEmitter);
    if (distance < 0.0000000000001f) distance = 0.0000000000001f;

    // 距離による音量：半径の外は 0、近づくほど 1 に近づく
    float distanceVolumeRatio;
    if (distance > Data->EmitterRadius[Index]) distanceVolumeRatio = 0.0f;
    else distanceVolumeRatio = 1.0f - distance / Data->EmitterRadius[Index];

    // 角度による音量：リスナーの前方との角度の 2 倍で、内側と外側の間を補間する
    listenerToEmitter = V3Scale(listenerToEmitter, 1.0f / distance);
    float cosine = V3Dot(g_Listener.FrontDirection, listenerToEmitter);
    if (cosine > 1.0f) cosine = 1.0f;       // 誤差で 1 を超えると acos が NaN になるので、収める（本家は収めない）
    if (cosine < -1.0f) cosine = -1.0f;
    const float angle = std::acos(cosine) * 2.0f;

    float angleVolumeRatio;
    if (angle < g_Listener.InnerAngle)
    {
        angleVolumeRatio = g_Listener.InnerVolume;
    }
    else if (angle > g_Listener.OuterAngle)
    {
        angleVolumeRatio = g_Listener.OuterVolume;
    }
    else
    {
        angleVolumeRatio = (angle - g_Listener.InnerAngle) / (g_Listener.OuterAngle - g_Listener.InnerAngle);
        angleVolumeRatio = (g_Listener.OuterVolume - g_Listener.InnerVolume) * angleVolumeRatio + g_Listener.InnerVolume;
    }

    const float volume = distanceVolumeRatio * angleVolumeRatio;

    // パン：リスナーの横方向の成分。絶対値は 0.80 まで
    const float x = V3Dot(listenerToEmitter, g_Listener.SideDirection);
    float pan = x < 0.0f ? -x : x;
    if (pan > 0.80f) pan = 0.80f;
    if (x < 0.0f) pan = -pan;

    Data->Calc3DVolume[Index] = volume;
    Data->Calc3DPan[Index] = pan;
    Sound_RefreshBufferVolume(Data, Index);
}

// 再生中の 3D サウンドを、全部計算し直す（リスナーが変わったとき）
static void Sound3D_RefreshAll()
{
    std::vector<int> list;
    {
        std::lock_guard<std::mutex> lock(g_3DSoundListMutex);
        list = g_3DSoundList;
    }
    for (size_t n = 0; n < list.size(); n++)
    {
        SoundHandleData* data = Sound_Check(list[n]);
        if (data == nullptr) continue;
        for (int i = 0; i < data->BufferNum; i++)
        {
            if (Sound_IsBufferPlaying(data, i) != 0) Sound3D_RefreshBuffer(data, i);
        }
    }
}

// ------------------------------------------------------------------------------------------------
// バッファごとの音源の設定（本家の SoundBuffer_Set3D...。変わっていなければ何もしない。再生中なら計算し直す）
// ------------------------------------------------------------------------------------------------
static void Sound3D_SetBufferPosition(SoundHandleData* Data, int Index, VECTOR Position)
{
    if (V3Near(Data->EmitterPosition[Index], Position)) return;
    Data->EmitterPosition[Index] = Position;
    if (Sound_IsBufferPlaying(Data, Index) != 0) Sound3D_RefreshBuffer(Data, Index);
}

static void Sound3D_SetBufferRadius(SoundHandleData* Data, int Index, float Radius)
{
    if (std::fabs(Data->EmitterRadius[Index] - Radius) < 0.001f) return;
    Data->EmitterRadius[Index] = Radius;
    if (Sound_IsBufferPlaying(Data, Index) != 0) Sound3D_RefreshBuffer(Data, Index);
}

static void Sound3D_SetBufferVelocity(SoundHandleData* Data, int Index, VECTOR Velocity)
{
    if (V3Near(Data->EmitterVelocity[Index], Velocity)) return;
    Data->EmitterVelocity[Index] = Velocity;
    if (Sound_IsBufferPlaying(Data, Index) != 0) Sound3D_RefreshBuffer(Data, Index);
}

// 再生の準備（本家の _PlaySetupSoundMem の 3D の部分）。NextPlay の指定があればそれを使い、使ったら無効にする
void Sound3D_SetupPlay(SoundHandleData* Data, int Index)
{
    VECTOR position = Data->Base3DPosition;
    if (Data->ValidNextPlay3DPosition) { position = Data->NextPlay3DPosition; Data->ValidNextPlay3DPosition = 0; }

    float radius = Data->Base3DRadius;
    if (Data->ValidNextPlay3DRadius) { radius = Data->NextPlay3DRadius; Data->ValidNextPlay3DRadius = 0; }

    VECTOR velocity = Data->Base3DVelocity;
    if (Data->ValidNextPlay3DVelocity) { velocity = Data->NextPlay3DVelocity; Data->ValidNextPlay3DVelocity = 0; }

    Sound3D_SetBufferPosition(Data, Index, position);
    Sound3D_SetBufferRadius(Data, Index, radius);
    Sound3D_SetBufferVelocity(Data, Index, velocity);
    Sound3D_RefreshBuffer(Data, Index);
}

// ------------------------------------------------------------------------------------------------
// 作成フラグと、1メートルの距離
// ------------------------------------------------------------------------------------------------
int SetCreate3DSoundFlag(int Flag)
{
    g_Create3DSoundFlag = Flag != FALSE ? TRUE : FALSE;
    return 0;
}

// 本家と同じく、サウンドの初期化の後に呼ぶと -1（DxLib_Init より前に呼ぶ）
int Set3DSoundOneMetre(float Distance)
{
    if (Sound_IsInitialized() != 0) return -1;

    if (Distance <= 0.0f)
    {
        g_3DSoundOneMetreEnable = 0;
        g_3DSoundOneMetre = 1.0f;
    }
    else
    {
        g_3DSoundOneMetreEnable = 1;
        g_3DSoundOneMetre = Distance;
    }
    return 0;
}

// ------------------------------------------------------------------------------------------------
// リスナー
// ------------------------------------------------------------------------------------------------
int Set3DSoundListenerPosAndFrontPos_UpVecY(VECTOR Position, VECTOR FrontPosition)
{
    return Set3DSoundListenerPosAndFrontPosAndUpVec(Position, FrontPosition, V3(0.0f, 1.0f, 0.0f));
}

int Set3DSoundListenerPosAndFrontPosAndUpVec(VECTOR Position, VECTOR FrontPosition, VECTOR UpVector)
{
    if (Sound_IsInitialized() == 0) return -1;

    // 前方・横・上の向きを作る（本家と同じ順）
    const VECTOR dirVec = V3Normalize(V3Sub(FrontPosition, Position));
    Position = V3Scale(Position, 1.0f / g_3DSoundOneMetre);
    VECTOR sideVec = V3Cross(dirVec, UpVector);
    UpVector = V3Normalize(V3Cross(sideVec, dirVec));
    sideVec = V3Normalize(sideVec);

    // 何も変わっていなければ、何もしない
    if (V3Near(g_Listener.Position, Position) && V3Near(g_Listener.FrontDirection, dirVec) && V3Near(g_Listener.UpDirection, UpVector))
    {
        return 0;
    }

    g_Listener.Position = Position;
    g_Listener.FrontDirection = dirVec;
    g_Listener.UpDirection = UpVector;
    g_Listener.SideDirection = sideVec;

    Sound3D_RefreshAll();
    return 0;
}

int Set3DSoundListenerVelocity(VECTOR Velocity)
{
    if (Sound_IsInitialized() == 0) return -1;

    Velocity = V3Scale(Velocity, 1.0f / g_3DSoundOneMetre);
    if (V3Near(g_Listener.Velocity, Velocity)) return 0;

    g_Listener.Velocity = Velocity;
    Sound3D_RefreshAll();
    return 0;
}

int Set3DSoundListenerConeAngle(float InnerAngle, float OuterAngle)
{
    if (Sound_IsInitialized() == 0) return -1;

    // 0〜2π に収めて、内側が外側より大きければ入れ替える（本家と同じ）
    if (OuterAngle < 0.0f) OuterAngle = 0.0f;
    else if (OuterAngle > PI_F * 2.0f) OuterAngle = PI_F * 2.0f;

    if (InnerAngle < 0.0f) InnerAngle = 0.0f;
    else if (InnerAngle > PI_F * 2.0f) InnerAngle = PI_F * 2.0f;

    if (OuterAngle < InnerAngle)
    {
        const float temp = InnerAngle;
        InnerAngle = OuterAngle;
        OuterAngle = temp;
    }

    if (std::fabs(g_Listener.InnerAngle - InnerAngle) < 0.001f && std::fabs(g_Listener.OuterAngle - OuterAngle) < 0.001f)
    {
        return 0;
    }

    g_Listener.InnerAngle = InnerAngle;
    g_Listener.OuterAngle = OuterAngle;
    Sound3D_RefreshAll();
    return 0;
}

int Set3DSoundListenerConeVolume(float InnerAngleVolume, float OuterAngleVolume)
{
    if (Sound_IsInitialized() == 0) return -1;

    if (std::fabs(g_Listener.InnerVolume - InnerAngleVolume) < 0.001f && std::fabs(g_Listener.OuterVolume - OuterAngleVolume) < 0.001f)
    {
        return 0;
    }

    g_Listener.InnerVolume = InnerAngleVolume;
    g_Listener.OuterVolume = OuterAngleVolume;
    Sound3D_RefreshAll();
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 音源（3D サウンドのハンドルだけ。そうでなければ -1）
// ------------------------------------------------------------------------------------------------
static SoundHandleData* Sound3D_Check(int SoundHandle)
{
    SoundHandleData* data = Sound_Check(SoundHandle);
    if (data == nullptr) return nullptr;
    if (data->Is3DSound == FALSE) return nullptr;
    return data;
}

int Set3DPositionSoundMem(VECTOR Position, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    Position = V3Scale(Position, 1.0f / g_3DSoundOneMetre);
    for (int i = 0; i < data->BufferNum; i++) Sound3D_SetBufferPosition(data, i, Position);
    data->Base3DPosition = Position;
    return 0;
}

int Set3DRadiusSoundMem(float Radius, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    Radius /= g_3DSoundOneMetre;
    for (int i = 0; i < data->BufferNum; i++) Sound3D_SetBufferRadius(data, i, Radius);
    data->Base3DRadius = Radius;
    return 0;
}

int Set3DVelocitySoundMem(VECTOR Velocity, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    Velocity = V3Scale(Velocity, 1.0f / g_3DSoundOneMetre);
    for (int i = 0; i < data->BufferNum; i++) Sound3D_SetBufferVelocity(data, i, Velocity);
    data->Base3DVelocity = Velocity;
    return 0;
}

int SetNextPlay3DPositionSoundMem(VECTOR Position, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->NextPlay3DPosition = V3Scale(Position, 1.0f / g_3DSoundOneMetre);
    data->ValidNextPlay3DPosition = 1;
    return 0;
}

int SetNextPlay3DRadiusSoundMem(float Radius, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->NextPlay3DRadius = Radius / g_3DSoundOneMetre;
    data->ValidNextPlay3DRadius = 1;
    return 0;
}

int SetNextPlay3DVelocitySoundMem(VECTOR Velocity, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->NextPlay3DVelocity = V3Scale(Velocity, 1.0f / g_3DSoundOneMetre);
    data->ValidNextPlay3DVelocity = 1;
    return 0;
}

// ------------------------------------------------------------------------------------------------
// リバーブ
//   本家の既定の方式（XAudio を使わない）では、バッファへの反映が空なので、値を覚えるだけ。
//   プリセットの取得は、XAudio を使わないと常に -1（プリセットの表は、XAudio 側にある）。
// ------------------------------------------------------------------------------------------------
int Set3DReverbParamSoundMem(const SOUND3D_REVERB_PARAM* Param, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    data->PresetReverbParam = -1;
    data->ReverbParam = *Param;
    return 0;
}

int Set3DPresetReverbParamSoundMem(int PresetNo, int SoundHandle)
{
    if (Sound_IsInitialized() == 0) return -1;
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;
    if (PresetNo < 0 || PresetNo >= DX_REVERB_PRESET_NUM) return -1;

    data->PresetReverbParam = PresetNo;
    return 0;
}

int Get3DPresetReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int PresetNo)
{
    (void)ParamBuffer;
    if (Sound_IsInitialized() == 0) return -1;
    if (PresetNo < 0 || PresetNo >= DX_REVERB_PRESET_NUM) return -1;

    return -1;  // XAudio を使わない方式では、取得できない（本家と同じ）
}

// 全ての 3D サウンドに設定する。PlaySoundOnly が 0 以外なら、再生中のものだけ
static void Sound3D_ForEach(int PlaySoundOnly, void (*Function)(SoundHandleData*, const void*), const void* Argument)
{
    std::vector<int> list;
    {
        std::lock_guard<std::mutex> lock(g_3DSoundListMutex);
        list = g_3DSoundList;
    }
    for (size_t n = 0; n < list.size(); n++)
    {
        SoundHandleData* data = Sound_Check(list[n]);
        if (data == nullptr) continue;

        if (PlaySoundOnly != FALSE)
        {
            int playing = 0;
            for (int i = 0; i < data->BufferNum; i++)
            {
                if (Sound_IsBufferPlaying(data, i) != 0) { playing = 1; break; }
            }
            if (playing == 0) continue;
        }
        Function(data, Argument);
    }
}

static void Sound3D_SetReverbParamFunction(SoundHandleData* Data, const void* Argument)
{
    Data->PresetReverbParam = -1;
    Data->ReverbParam = *(const SOUND3D_REVERB_PARAM*)Argument;
}

static void Sound3D_SetPresetReverbParamFunction(SoundHandleData* Data, const void* Argument)
{
    Data->PresetReverbParam = *(const int*)Argument;
}

int Set3DReverbParamSoundMemAll(const SOUND3D_REVERB_PARAM* Param, int PlaySoundOnly)
{
    if (Sound_IsInitialized() == 0) return -1;

    Sound3D_ForEach(PlaySoundOnly, Sound3D_SetReverbParamFunction, Param);
    return 0;
}

int Set3DPresetReverbParamSoundMemAll(int PresetNo, int PlaySoundOnly)
{
    if (Sound_IsInitialized() == 0) return -1;
    if (PresetNo < 0 || PresetNo >= DX_REVERB_PRESET_NUM) return -1;

    Sound3D_ForEach(PlaySoundOnly, Sound3D_SetPresetReverbParamFunction, &PresetNo);
    return 0;
}

int Get3DReverbParamSoundMem(SOUND3D_REVERB_PARAM* ParamBuffer, int SoundHandle)
{
    SoundHandleData* data = Sound3D_Check(SoundHandle);
    if (data == nullptr) return -1;

    if (ParamBuffer != nullptr) *ParamBuffer = data->ReverbParam;
    return 0;
}
