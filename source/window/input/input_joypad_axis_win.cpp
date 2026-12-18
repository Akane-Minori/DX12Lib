// ジョイパッドの軸の種類を調べる（Windows）。
// 本家は DirectInput で軸の種類ごとの欄に値を受け取る。GLFW は軸の種類を返さないので、
// DirectInput で種類だけを調べ、GLFW の軸の番号の順に並べる（値は GLFW で読む）。
#include "input_internal.h"

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

namespace
{
    struct AxisList
    {
        int Kinds[INPUT_JOYPAD_AXIS_MAX];
        int Num;
        // 数が多すぎて入らなかった
        int IsOver;
    };

    struct SearchData
    {
        IDirectInput8W* DirectInput;
        // GLFW の名前（UTF-8）
        const char*     Name;
        // GLFW の GUID
        const char*     Guid;
        AxisList        Found;
        // 一致した装置の数
        int             FoundNum;
        // 調べられないか、構成の違う装置が一致した
        int             IsFailed;
    };
}

static BOOL CALLBACK AxisObjectCallback(const DIDEVICEOBJECTINSTANCEW* Object, void* User)
{
    AxisList* List = (AxisList*)User;

    int Kind;
    if      (IsEqualGUID(Object->guidType, GUID_XAxis))  Kind = INPUT_JOYPAD_AXIS_X;
    else if (IsEqualGUID(Object->guidType, GUID_YAxis))  Kind = INPUT_JOYPAD_AXIS_Y;
    else if (IsEqualGUID(Object->guidType, GUID_ZAxis))  Kind = INPUT_JOYPAD_AXIS_Z;
    else if (IsEqualGUID(Object->guidType, GUID_RxAxis)) Kind = INPUT_JOYPAD_AXIS_RX;
    else if (IsEqualGUID(Object->guidType, GUID_RyAxis)) Kind = INPUT_JOYPAD_AXIS_RY;
    else if (IsEqualGUID(Object->guidType, GUID_RzAxis)) Kind = INPUT_JOYPAD_AXIS_RZ;
    else if (IsEqualGUID(Object->guidType, GUID_Slider)) Kind = INPUT_JOYPAD_AXIS_SLIDER;
    // GLFW も、他の種類の軸は数えない
    else return DIENUM_CONTINUE;

    if (List->Num >= INPUT_JOYPAD_AXIS_MAX)
    {
        List->IsOver = 1;
        return DIENUM_STOP;
    }
    List->Kinds[List->Num] = Kind;
    List->Num++;
    return DIENUM_CONTINUE;
}

// 装置が、GLFW のパッドと同じ名前と GUID かを調べる
static int IsSameDevice(const DIDEVICEINSTANCEW* Instance, const char* Name, const char* Guid)
{
    char InstanceName[256];
    if (!WideCharToMultiByte(CP_UTF8, 0, Instance->tszInstanceName, -1,
                             InstanceName, (int)sizeof(InstanceName), nullptr, nullptr)) return 0;
    if (std::strcmp(InstanceName, Name) != 0) return 0;

    // 製品の ID がある装置は、GLFW と同じ形の GUID を作って比べる
    if (std::memcmp(&Instance->guidProduct.Data4[2], "PIDVID", 6) == 0)
    {
        // 下位がベンダ ID、上位が製品 ID
        const unsigned long Id = Instance->guidProduct.Data1;
        char ProductGuid[33];
        std::snprintf(ProductGuid, sizeof(ProductGuid), "03000000%02x%02x0000%02x%02x000000000000",
                      (unsigned int)(Id & 0xff), (unsigned int)((Id >> 8) & 0xff),
                      (unsigned int)((Id >> 16) & 0xff), (unsigned int)((Id >> 24) & 0xff));
        return std::strcmp(ProductGuid, Guid) == 0 ? 1 : 0;
    }

    // 無い装置の GUID は名前から作られるので、名前が同じなら、先頭の種類だけを確かめる
    return std::strncmp(Guid, "05000000", 8) == 0 ? 1 : 0;
}

static BOOL CALLBACK AxisDeviceCallback(const DIDEVICEINSTANCEW* Instance, void* User)
{
    SearchData* Search = (SearchData*)User;
    if (!IsSameDevice(Instance, Search->Name, Search->Guid)) return DIENUM_CONTINUE;

    IDirectInputDevice8W* Device = nullptr;
    if (FAILED(Search->DirectInput->CreateDevice(Instance->guidInstance, &Device, nullptr)))
    {
        Search->IsFailed = 1;
        return DIENUM_STOP;
    }

    AxisList List = {};
    const HRESULT Result = Device->EnumObjects(AxisObjectCallback, &List, DIDFT_AXIS);
    Device->Release();
    if (FAILED(Result) || List.IsOver)
    {
        Search->IsFailed = 1;
        return DIENUM_STOP;
    }

    // GLFW と同じく、軸（X、Y、Z、Rx、Ry、Rz の順）の後に、スライダーを並べる
    std::sort(List.Kinds, List.Kinds + List.Num);

    if (Search->FoundNum == 0)
    {
        Search->Found = List;
    }
    else if (List.Num != Search->Found.Num ||
             std::memcmp(List.Kinds, Search->Found.Kinds, sizeof(int) * List.Num) != 0)
    {
        // どれが GLFW のパッドか分からないので、使わない
        Search->IsFailed = 1;
        return DIENUM_STOP;
    }
    Search->FoundNum++;
    return DIENUM_CONTINUE;
}

int Input_FindJoypadAxisKinds(const char* Name, const char* Guid, int* Kinds, int MaxNum)
{
    if (Name == nullptr || Guid == nullptr || Kinds == nullptr) return 0;

    SearchData Search = {};
    Search.Name = Name;
    Search.Guid = Guid;
    if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W,
                                  (void**)&Search.DirectInput, nullptr))) return 0;

    // 本家と同じく、接続されているゲーム用の装置を列挙する
    const HRESULT Result = Search.DirectInput->EnumDevices(DI8DEVCLASS_GAMECTRL, AxisDeviceCallback,
                                                           &Search, DIEDFL_ATTACHEDONLY);
    Search.DirectInput->Release();
    if (FAILED(Result) || Search.IsFailed || Search.FoundNum == 0 || Search.Found.Num > MaxNum) return 0;

    for (int i = 0; i < Search.Found.Num; i++) Kinds[i] = Search.Found.Kinds[i];
    return Search.Found.Num;
}

#else

// Windows 以外は、対応するときに決める
int Input_FindJoypadAxisKinds(const char* /*Name*/, const char* /*Guid*/, int* /*Kinds*/, int /*MaxNum*/)
{
    return 0;
}

#endif

// ------------------------------------------------------------------------------------------------
// XInput のパッドの振動（DLL は、使うときに読み込む）
// ------------------------------------------------------------------------------------------------
#ifdef _WIN32

void Input_SetXInputVibration(int Order, unsigned short LeftMotorSpeed, unsigned short RightMotorSpeed)
{
    struct Vibration { WORD Left; WORD Right; };
    struct State { DWORD PacketNumber; BYTE Gamepad[12]; };
    typedef DWORD (WINAPI *GetStateFunc)(DWORD, State*);
    typedef DWORD (WINAPI *SetStateFunc)(DWORD, Vibration*);

    static GetStateFunc GetState = nullptr;
    static SetStateFunc SetState = nullptr;
    static int IsLoaded = 0;
    if (!IsLoaded)
    {
        IsLoaded = 1;
        HMODULE Dll = LoadLibraryW(L"xinput1_4.dll");
        if (Dll == nullptr) Dll = LoadLibraryW(L"xinput1_3.dll");
        if (Dll == nullptr) Dll = LoadLibraryW(L"xinput9_1_0.dll");
        if (Dll != nullptr)
        {
            GetState = reinterpret_cast<GetStateFunc>(GetProcAddress(Dll, "XInputGetState"));
            SetState = reinterpret_cast<SetStateFunc>(GetProcAddress(Dll, "XInputSetState"));
        }
    }
    if (GetState == nullptr || SetState == nullptr) return;

    // 接続されている装置を番号順に数えて、Order 番目に送る
    int Count = 0;
    for (DWORD Index = 0; Index < 4; Index++)
    {
        State Current;
        if (GetState(Index, &Current) != ERROR_SUCCESS) continue;
        if (Count++ != Order) continue;
        Vibration Value = { LeftMotorSpeed, RightMotorSpeed };
        SetState(Index, &Value);
        return;
    }
}

#else

void Input_SetXInputVibration(int, unsigned short, unsigned short)
{
}

#endif

