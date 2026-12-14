// ================================================================================================
// DX12Lib の確認用プログラム。
//   1. 単体テスト（ハンドル管理、非同期、時間・乱数、文字コード、ログ、入力）
//   2. 描画と入力の目視確認
// ================================================================================================

// ---- 1. 単体テスト（ここから）-------------------------------------------------------------------
#include "system/handle/async_load_internal.h"
#include "system/handle/async_loader_internal.h"
#include "system/handle/handle_internal.h"
#include "system/handle/handle.h"
#include "system/clock.h"
#include "system/random.h"
#include "system/charcode/charcode.h"
#include "system/log/log.h"
#include "window/input/input.h"
#include "window/input/input_internal.h"
#include "graphic/text/text_internal.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <string>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

// ------------------------------------------------------------------------------------------------
// 簡易テスト用のマクロと補助関数
// ------------------------------------------------------------------------------------------------
static int g_failCount = 0;

#define CHECK(condition)                                                        \
    do                                                                          \
    {                                                                           \
        if (!(condition))                                                       \
        {                                                                       \
            std::printf("  FAIL: %s (line %d)\n", #condition, __LINE__);        \
            ++g_failCount;                                                      \
        }                                                                       \
    } while (0)

// 条件が成り立つまで待つ（最大2秒）。成り立てば true
template <typename Predicate>
static bool WaitUntil(Predicate predicate)
{
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!predicate())
    {
        if (std::chrono::steady_clock::now() > limit)
        {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

// ================================================================================================
// 休止できるスレッド（async_load）のテスト
// ================================================================================================

// Start のあと、スレッドは休止していて、関数はまだ実行されていない
static void TestStartsSuspended()
{
    std::printf("TestStartsSuspended\n");
    std::atomic<bool> ran(false);
    SuspendableThread thread;
    CHECK(SuspendableThread_IsValid(&thread) == 0);
    CHECK(SuspendableThread_Start(&thread, [&] { ran = true; }) == 0);
    CHECK(SuspendableThread_IsValid(&thread) == 1);
    CHECK(SuspendableThread_IsSuspended(&thread) == 1);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(!ran);

    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return ran.load(); }));
    SuspendableThread_Join(&thread);
    CHECK(SuspendableThread_IsValid(&thread) == 0);
}

// 休止していなければ Resume は 0。続けて2回 Resume しても、2回目は 0
static void TestResumeReturnValue()
{
    std::printf("TestResumeReturnValue\n");
    std::atomic<bool> release(false);
    SuspendableThread thread;
    CHECK(SuspendableThread_Start(&thread, [&] { WaitUntil([&] { return release.load(); }); }) == 0);

    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(SuspendableThread_Resume(&thread) == 0);
    CHECK(SuspendableThread_IsSuspended(&thread) == 0);
    release = true;
    SuspendableThread_Join(&thread);
}

// 関数の途中での自己休止と再開
static void TestSelfSuspendInFunction()
{
    std::printf("TestSelfSuspendInFunction\n");
    std::atomic<int> step(0);
    SuspendableThread thread;
    CHECK(SuspendableThread_Start(&thread, [&]
    {
        step = 1;
        SuspendableThread_Suspend(&thread);
        step = 2;
    }) == 0);

    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return step.load() == 1 && SuspendableThread_IsSuspended(&thread) == 1; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(step == 1);

    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return step.load() == 2; }));
    SuspendableThread_Join(&thread);
}

// 休止と再開を何度も繰り返しても、取りこぼしがない
static void TestRepeatedSuspendResume()
{
    std::printf("TestRepeatedSuspendResume\n");
    const int kRepeat = 2000;
    std::atomic<int> count(0);
    SuspendableThread thread;
    CHECK(SuspendableThread_Start(&thread, [&]
    {
        for (int i = 0; i < kRepeat; ++i)
        {
            ++count;
            SuspendableThread_Suspend(&thread);
        }
    }) == 0);

    CHECK(SuspendableThread_Resume(&thread) == 1);
    for (int i = 1; i < kRepeat; ++i)
    {
        // スレッドが次の休止に入るのを待ってから再開する（本家の SuspendFlag 方式と同じ使い方）
        CHECK(WaitUntil([&] { return SuspendableThread_IsSuspended(&thread) == 1; }));
        CHECK(SuspendableThread_Resume(&thread) == 1);
    }
    CHECK(WaitUntil([&] { return count.load() == kRepeat && SuspendableThread_IsSuspended(&thread) == 1; }));
    CHECK(SuspendableThread_Resume(&thread) == 1);
    SuspendableThread_Join(&thread);
    CHECK(count == kRepeat);
}

// 二重の Start は失敗する。空の関数も失敗する
static void TestStartTwice()
{
    std::printf("TestStartTwice\n");
    SuspendableThread thread;
    CHECK(SuspendableThread_Start(&thread, std::function<void()>()) == -1);
    CHECK(SuspendableThread_IsValid(&thread) == 0);
    CHECK(SuspendableThread_Start(&thread, [] {}) == 0);
    CHECK(SuspendableThread_Start(&thread, [] {}) == -1);
    CHECK(SuspendableThread_Resume(&thread) == 1);
    SuspendableThread_Join(&thread);
}

// スレッドIDが、関数の中で見える自分のIDと一致する
static void TestThreadId()
{
    std::printf("TestThreadId\n");
    std::atomic<bool> done(false);
    std::thread::id seenId;
    SuspendableThread thread;
    CHECK(SuspendableThread_GetId(&thread) == std::thread::id());
    CHECK(SuspendableThread_Start(&thread, [&]
    {
        seenId = std::this_thread::get_id();
        done = true;
    }) == 0);
    CHECK(SuspendableThread_GetId(&thread) != std::thread::id());
    CHECK(SuspendableThread_GetId(&thread) != std::this_thread::get_id());
    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return done.load(); }));
    CHECK(seenId == SuspendableThread_GetId(&thread));
    SuspendableThread_Join(&thread);
}

// 終了済みのスレッドの Resume は 0。Join のあとで作り直せる
static void TestResumeAfterExitAndRestart()
{
    std::printf("TestResumeAfterExitAndRestart\n");
    std::atomic<int> runCount(0);
    SuspendableThread thread;
    CHECK(SuspendableThread_Start(&thread, [&] { ++runCount; }) == 0);
    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return runCount.load() == 1; }));
    CHECK(SuspendableThread_Resume(&thread) == 0);
    SuspendableThread_SetPriority(&thread, SUSPENDABLE_THREAD_PRIORITY_BELOW_NORMAL);
    SuspendableThread_Join(&thread);

    CHECK(SuspendableThread_Start(&thread, [&] { ++runCount; }) == 0);
    CHECK(SuspendableThread_Resume(&thread) == 1);
    CHECK(WaitUntil([&] { return runCount.load() == 2; }));
    SuspendableThread_Join(&thread);
}

// ================================================================================================
// ハンドル管理（handle）のテスト
// ================================================================================================

// ------------------------------------------------------------------------------------------------
// テスト用のハンドルの種類
// ------------------------------------------------------------------------------------------------
struct TestHandle
{
    HandleInfo Info;    // 先頭に共通ヘッダを置く
    int Value;
};

static const int kType = 3;
static int g_termResult = 0;
static int g_initCalls = 0;
static int g_termCalls = 0;
static int g_dumpCalls = 0;
static HandleTable* g_reenterTable = nullptr;
static int g_reenterFound = 0;
static int g_termOrder[16];             // TestTerm が呼ばれたハンドルの順
static int g_termSleepMs = 0;           // TestTerm の中で眠る時間

static void ResetCounters()
{
    for (int i = 0; i < 16; i++)
    {
        g_termOrder[i] = 0;
    }
    g_termSleepMs = 0;
    g_termResult = 0;
    g_initCalls = 0;
    g_termCalls = 0;
    g_dumpCalls = 0;
    g_reenterTable = nullptr;
    g_reenterFound = 0;
}

static int TestInit(HandleInfo* Info)
{
    ++g_initCalls;
    ((TestHandle*)Info)->Value = 42;
    return 0;
}

static int TestTerm(HandleInfo* Info)
{
    if (g_termCalls < 16)
    {
        g_termOrder[g_termCalls] = Info->Handle;
    }
    ++g_termCalls;
    if (g_termSleepMs > 0)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(g_termSleepMs));
    }
    // ロック中に、同じテーブルの関数を呼び返しても止まらない（再帰ロック）
    if (g_reenterTable != nullptr)
    {
        g_reenterFound = HandleTable_Find(g_reenterTable, Info->Handle) == Info ? 1 : 0;
    }
    return g_termResult;
}

static int TestDump(HandleInfo*)
{
    ++g_dumpCalls;
    return 0;
}

static int KeepOdd(HandleInfo* Info)
{
    return (((TestHandle*)Info)->Value % 2) != 0 ? 1 : 0;
}

static void InitTable(HandleTable* Table, int MaxNum)
{
    CHECK(HandleTable_Initialize(Table, kType, sizeof(TestHandle), MaxNum, TestInit, TestTerm, TestDump, "Test") == 0);
}

// ------------------------------------------------------------------------------------------------
// テスト本体
// ------------------------------------------------------------------------------------------------

// ハンドル値のビット構成
static void TestHandleValue()
{
    std::printf("TestHandleValue\n");
    const int handle = HandleValue_Make(5, 1234, 77);
    CHECK(HandleValue_GetType(handle) == 5);
    CHECK(HandleValue_GetIndex(handle) == 1234);
    CHECK(HandleValue_GetCheckID(handle) == 77);
    CHECK(HandleValue_HasError(handle) == 0);
    CHECK(HandleValue_HasError((int)0x80000000u) == 1);
    // 最大値でも他のビットにはみ出さない
    const int maxHandle = HandleValue_Make(31, 0x3ffff, 255);
    CHECK(HandleValue_GetType(maxHandle) == 31);
    CHECK(HandleValue_GetIndex(maxHandle) == 0x3ffff);
    CHECK(HandleValue_GetCheckID(maxHandle) == 255);
    CHECK(HandleValue_HasError(maxHandle) == 0);
}

// 初期化と引数の検査
static void TestInitialize()
{
    std::printf("TestInitialize\n");
    ResetCounters();
    HandleTable table;
    CHECK(HandleTable_Add(&table, 0, -1) == -1);                // 未初期化
    CHECK(HandleTable_Sub(&table, 0, 0, 0) == -1);
    CHECK(HandleTable_Find(&table, 0) == nullptr);
    CHECK(HandleTable_Terminate(&table) == -1);
    CHECK(HandleTable_Dump(&table) == -1);

    // 引数が不正
    CHECK(HandleTable_Initialize(&table, -1, sizeof(TestHandle), 4, nullptr, nullptr, nullptr, "x") == -1);
    CHECK(HandleTable_Initialize(&table, 32, sizeof(TestHandle), 4, nullptr, nullptr, nullptr, "x") == -1);
    CHECK(HandleTable_Initialize(&table, kType, sizeof(HandleInfo) - 1, 4, nullptr, nullptr, nullptr, "x") == -1);
    CHECK(HandleTable_Initialize(&table, kType, sizeof(TestHandle), 0, nullptr, nullptr, nullptr, "x") == -1);
    CHECK(HandleTable_Initialize(&table, kType, sizeof(TestHandle), HANDLEVALUE_INDEX_MAX + 1, nullptr, nullptr, nullptr, "x") == -1);
    CHECK(table.InitializeFlag == 0);

    InitTable(&table, 4);
    CHECK(table.InitializeFlag == 1);
    CHECK(HandleTable_GetMaxNum(&table) == 4);
    CHECK(HandleTable_GetNum(&table) == 0);
    CHECK(table.HandleTypeMask == (kType << 26));
    CHECK(table.Name[0] == 'T' && table.Name[4] == '\0');
    CHECK(HandleTable_Initialize(&table, kType, sizeof(TestHandle), 4, nullptr, nullptr, nullptr, "x") == -1);   // 二重初期化
    CHECK(HandleTable_Terminate(&table) == 0);
    CHECK(table.InitializeFlag == 0);
}

// 作成の基本
static void TestAddBasic()
{
    std::printf("TestAddBasic\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(handle >= 0);
    CHECK(HandleValue_GetType(handle) == kType);
    CHECK(HandleValue_GetIndex(handle) == 0);
    CHECK(HandleValue_GetCheckID(handle) == 1);                 // NextID は 0 から始まり、使う前に +1 される
    CHECK(HandleTable_GetNum(&table) == 1);
    CHECK(g_initCalls == 1);

    TestHandle* data = (TestHandle*)HandleTable_Find(&table, handle);
    CHECK(data != nullptr);
    if (data != nullptr)
    {
        CHECK(data->Info.Handle == handle);
        CHECK(data->Info.AllocSize == sizeof(TestHandle));
        CHECK(data->Info.DeleteFlag == nullptr);
        CHECK(data->Info.ASyncLoadCount == 0);
        CHECK(data->Info.DeleteRequestFlag == 0);
        CHECK(data->Value == 42);                               // 初期化関数で設定された値
    }
    CHECK(table.AreaMin == 0 && table.AreaMax == 0);

    // 非同期スレッドから作ると、非同期カウントが 1 で、ジョブ番号が -1 で始まる
    const int asyncHandle = HandleTable_Add(&table, 1, -1);
    HandleInfo* asyncInfo = HandleTable_Find(&table, asyncHandle);
    CHECK(asyncInfo != nullptr);
    if (asyncInfo != nullptr)
    {
        CHECK(asyncInfo->ASyncLoadCount == 1);
        CHECK(asyncInfo->ASyncDataNumber == -1);

        // 非同期読み込みが完了した状態にしてから終了する
        // （読み込み中のハンドルの削除は、完了を待つ。ここでは誰も完了させないので、待ち続けてしまう）
        asyncInfo->ASyncLoadCount = 0;
    }

    HandleTable_Terminate(&table);
}

// 空き枠の選び方
static void TestSlotSelection()
{
    std::printf("TestSlotSelection\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 5);

    // 1個もなければ 0、その後は使用範囲の1つ後ろ
    int h[5];
    for (int i = 0; i < 5; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
        CHECK(h[i] >= 0 && HandleValue_GetIndex(h[i]) == i);
    }
    CHECK(HandleTable_Add(&table, 0, -1) == -1);                // 満杯

    // 末尾を消すと、そこが再利用される
    CHECK(HandleTable_Sub(&table, h[4], 0, 0) == 0);
    CHECK(table.AreaMax == 3);
    const int again = HandleTable_Add(&table, 0, -1);
    CHECK(HandleValue_GetIndex(again) == 4);

    // 0, 1, 2 を消すと AreaMin = 3。使用範囲の1つ後ろが埋まっているので、1つ前（添字0は対象外）が使われる
    CHECK(HandleTable_Sub(&table, h[0], 0, 0) == 0);
    CHECK(HandleTable_Sub(&table, h[1], 0, 0) == 0);
    CHECK(HandleTable_Sub(&table, h[2], 0, 0) == 0);
    CHECK(table.AreaMin == 3 && table.AreaMax == 4);
    CHECK(HandleValue_GetIndex(HandleTable_Add(&table, 0, -1)) == 2);
    CHECK(HandleValue_GetIndex(HandleTable_Add(&table, 0, -1)) == 1);
    // AreaMin - 1 が 0 になると「> 0」を満たさないので、先頭からの線形探索で添字 0 が使われる
    CHECK(HandleValue_GetIndex(HandleTable_Add(&table, 0, -1)) == 0);
    CHECK(HandleTable_GetNum(&table) == 5);

    HandleTable_Terminate(&table);
}

// ハンドル値を指定して作る
static void TestAddWithSpecifiedHandle()
{
    std::printf("TestAddWithSpecifiedHandle\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 5);

    // 削除した枠は、同じハンドル値で作り直せる
    const int first = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Sub(&table, first, 0, 0) == 0);
    CHECK(HandleTable_Find(&table, first) == nullptr);
    CHECK(HandleTable_Add(&table, 0, first) == first);
    CHECK(HandleTable_Find(&table, first) != nullptr);

    // 指定した枠が使用中なら、別の枠を使うが、照合IDは指定したものを引き継ぐ
    const int occupied = HandleTable_Add(&table, 0, first);
    CHECK(occupied >= 0 && occupied != first);
    CHECK(HandleValue_GetIndex(occupied) == 1);
    CHECK(HandleValue_GetCheckID(occupied) == HandleValue_GetCheckID(first));

    // 添字が最大数以上の指定でも、範囲外を触らずに普通に作られる（本家にはない検査）
    const int outOfRange = HandleTable_Add(&table, 0, HandleValue_Make(kType, 1000, 9));
    CHECK(outOfRange >= 0);
    CHECK(HandleValue_GetIndex(outOfRange) == 2);
    CHECK(HandleValue_GetCheckID(outOfRange) == 9);

    HandleTable_Terminate(&table);
}

// 照合IDの巡回（0〜254。255 は使われない）。全部消しても NextID は保持される
static void TestCheckIdWrap()
{
    std::printf("TestCheckIdWrap\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 4);

    for (int k = 0; k < 600; k++)
    {
        const int handle = HandleTable_Add(&table, 0, -1);
        const int id = HandleValue_GetCheckID(handle);
        CHECK(id == (k + 1) % 255);
        CHECK(id != 255);
        CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);
    }

    // 後始末して初期化し直しても、NextID は続きから
    const int before = table.NextID;
    CHECK(HandleTable_Terminate(&table) == 0);
    InitTable(&table, 4);
    CHECK(table.NextID == before);
    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(HandleValue_GetCheckID(handle) == (before + 1) % 255);
    HandleTable_Terminate(&table);
}

// 有効判定
static void TestFind()
{
    std::printf("TestFind\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 4);

    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Find(&table, handle) != nullptr);

    // エラービット
    CHECK(HandleTable_Find(&table, (int)((unsigned int)handle | HANDLEVALUE_ERROR_MASK)) == nullptr);
    // 種類が違う
    CHECK(HandleTable_Find(&table, (handle & ~HANDLEVALUE_TYPE_MASK) | (kType + 1) << HANDLEVALUE_TYPE_ADDRESS) == nullptr);
    // 添字が最大数以上
    CHECK(HandleTable_Find(&table, HandleValue_Make(kType, 4, HandleValue_GetCheckID(handle))) == nullptr);
    CHECK(HandleTable_Find(&table, HandleValue_Make(kType, 0x3ffff, HandleValue_GetCheckID(handle))) == nullptr);
    // 空の枠
    CHECK(HandleTable_Find(&table, HandleValue_Make(kType, 1, HandleValue_GetCheckID(handle))) == nullptr);
    // 照合IDが違う
    CHECK(HandleTable_Find(&table, HandleValue_Make(kType, 0, HandleValue_GetCheckID(handle) + 1)) == nullptr);
    CHECK(HandleTable_Find(&table, -1) == nullptr);

    // 使い回された添字の古いハンドルは無効になる
    CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);
    const int newer = HandleTable_Add(&table, 0, -1);
    CHECK(HandleValue_GetIndex(newer) == HandleValue_GetIndex(handle));
    CHECK(HandleTable_Find(&table, handle) == nullptr);
    CHECK(HandleTable_Find(&table, newer) != nullptr);

    HandleTable_Terminate(&table);
}

// 削除の基本
static void TestSubBasic()
{
    std::printf("TestSubBasic\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 4);

    int deleteFlag = 0;
    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_SetDeleteFlag(&table, handle, &deleteFlag) == 0);
    CHECK(HandleTable_SetDeleteFlag(&table, handle + 1, &deleteFlag) == -1);   // 無効なハンドル

    CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);
    CHECK(deleteFlag == -1);
    CHECK(g_termCalls == 1);
    CHECK(HandleTable_GetNum(&table) == 0);
    CHECK(HandleTable_Find(&table, handle) == nullptr);
    CHECK(HandleTable_Sub(&table, handle, 0, 0) == -1);         // 二重削除
    CHECK(g_termCalls == 1);

    HandleTable_Terminate(&table);
}

// 後始末関数が 1 を返すと、削除がキャンセルされる
static void TestTerminateFunctionCancel()
{
    std::printf("TestTerminateFunctionCancel\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 4);

    int deleteFlag = 0;
    const int handle = HandleTable_Add(&table, 0, -1);
    HandleTable_SetDeleteFlag(&table, handle, &deleteFlag);

    g_termResult = 1;
    CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);          // エラーではない
    CHECK(g_termCalls == 1);
    CHECK(deleteFlag == 0);                                     // 削除フラグは書かれない
    CHECK(HandleTable_GetNum(&table) == 1);
    CHECK(HandleTable_Find(&table, handle) != nullptr);

    g_termResult = 0;
    CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);
    CHECK(deleteFlag == -1);
    CHECK(HandleTable_GetNum(&table) == 0);

    HandleTable_Terminate(&table);
}

// 後始末関数の中から、同じテーブルの関数を呼んでも止まらない
static void TestRecursiveLock()
{
    std::printf("TestRecursiveLock\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 4);
    g_reenterTable = &table;

    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Sub(&table, handle, 0, 0) == 0);
    CHECK(g_reenterFound == 1);                                 // 削除の途中でも、まだ有効だった

    HandleTable_Terminate(&table);
}

// 使用範囲（AreaMin / AreaMax）の更新
static void TestAreaUpdate()
{
    std::printf("TestAreaUpdate\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 10);

    int h[5];
    for (int i = 0; i < 5; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
    }
    CHECK(table.AreaMin == 0 && table.AreaMax == 4);

    HandleTable_Sub(&table, h[4], 0, 0);
    CHECK(table.AreaMin == 0 && table.AreaMax == 3);
    HandleTable_Sub(&table, h[0], 0, 0);
    CHECK(table.AreaMin == 1 && table.AreaMax == 3);
    HandleTable_Sub(&table, h[2], 0, 0);                        // 真ん中は変わらない
    CHECK(table.AreaMin == 1 && table.AreaMax == 3);
    HandleTable_Sub(&table, h[3], 0, 0);                        // 空いた枠を飛ばして縮む
    CHECK(table.AreaMin == 1 && table.AreaMax == 1);
    HandleTable_Sub(&table, h[1], 0, 0);                        // 0個になったら 0, 0
    CHECK(table.Num == 0 && table.AreaMin == 0 && table.AreaMax == 0);

    HandleTable_Terminate(&table);
}

// 全ハンドルの削除
static void TestSubAll()
{
    std::printf("TestSubAll\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int flags[5] = {};
    for (int i = 0; i < 5; i++)
    {
        const int handle = HandleTable_Add(&table, 0, -1);
        ((TestHandle*)HandleTable_Find(&table, handle))->Value = i;
        HandleTable_SetDeleteFlag(&table, handle, &flags[i]);
    }

    // 残す指定の関数がある場合は、Value が奇数のものが残る
    CHECK(HandleTable_SubAll(&table, KeepOdd) == 0);
    CHECK(HandleTable_GetNum(&table) == 2);
    CHECK(flags[0] == -1 && flags[1] == 0 && flags[2] == -1 && flags[3] == 0 && flags[4] == -1);
    CHECK(g_termCalls == 3);

    // 関数なしなら全部消える
    CHECK(HandleTable_SubAll(&table, nullptr) == 0);
    CHECK(HandleTable_GetNum(&table) == 0);
    CHECK(flags[1] == -1 && flags[3] == -1);

    HandleTable_Terminate(&table);
}

// 後始末で、残っているハンドルがすべて削除される
static void TestTerminateDeletesAll()
{
    std::printf("TestTerminateDeletesAll\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int flags[3] = {};
    for (int i = 0; i < 3; i++)
    {
        HandleTable_SetDeleteFlag(&table, HandleTable_Add(&table, 0, -1), &flags[i]);
    }
    CHECK(HandleTable_Terminate(&table) == 0);
    CHECK(flags[0] == -1 && flags[1] == -1 && flags[2] == -1);
    CHECK(g_termCalls == 3);
    CHECK(table.InitializeFlag == 0 && table.Handle == nullptr && table.Num == 0);
    CHECK(HandleTable_Add(&table, 0, -1) == -1);
}

// 削除リクエストへの登録
static void TestDeleteRequestQueue()
{
    std::printf("TestDeleteRequestQueue\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int h[4];
    for (int i = 0; i < 4; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
    }

    // 非同期実行希望、非同期スレッドからの呼び出し、どちらでも登録するだけ
    CHECK(HandleTable_Sub(&table, h[0], 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, h[1], 0, 1) == 0);
    CHECK(HandleTable_Sub(&table, h[2], 1, 1) == 0);
    CHECK(table.DeleteRequestHandleNum == 3);
    CHECK(HandleTable_GetNum(&table) == 4);                     // まだ削除されていない
    CHECK(g_termCalls == 0);
    CHECK(HandleTable_Find(&table, h[0]) != nullptr);
    CHECK(HandleTable_Find(&table, h[0])->DeleteRequestFlag == 1);
    CHECK(HandleTable_Find(&table, h[3])->DeleteRequestFlag == 0);

    // 登録済みのものは、どの方法でも -1
    CHECK(HandleTable_Sub(&table, h[0], 0, 0) == -1);
    CHECK(HandleTable_Sub(&table, h[0], 1, 0) == -1);
    CHECK(table.DeleteRequestHandleNum == 3);

    // 最も古いものから新しいものへたどれる（登録順 h[0], h[1], h[2]）
    HandleInfo* oldest = table.DeleteRequestOldest;
    CHECK(oldest == HandleTable_Find(&table, h[0]));
    CHECK(oldest->DeleteRequestNewer == HandleTable_Find(&table, h[1]));
    CHECK(oldest->DeleteRequestNewer->DeleteRequestNewer == HandleTable_Find(&table, h[2]));
    CHECK(table.DeleteRequestNewest == HandleTable_Find(&table, h[2]));
    CHECK(table.DeleteRequestNewest->DeleteRequestNewer == nullptr);
    CHECK(oldest->DeleteRequestOlder == nullptr);

    // 全削除（Terminate）は、登録済みのものも含めて削除し、リストも空になる
    CHECK(HandleTable_Terminate(&table) == 0);
    CHECK(table.DeleteRequestHandleNum == 0);
    CHECK(table.DeleteRequestNewest == nullptr && table.DeleteRequestOldest == nullptr);
}

// データのサイズ変更
// 削除リクエストの処理：古い順、非同期読み込み中は飛ばす、残り数を返す
static void TestProcessDeleteRequestsOrder()
{
    std::printf("TestProcessDeleteRequestsOrder\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int h[4];
    for (int i = 0; i < 4; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
    }

    // 登録順は h[2], h[0], h[3]（h[1] は登録しない）
    CHECK(HandleTable_Sub(&table, h[2], 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, h[0], 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, h[3], 1, 0) == 0);

    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
    CHECK(g_termCalls == 3);
    CHECK(g_termOrder[0] == h[2] && g_termOrder[1] == h[0] && g_termOrder[2] == h[3]);   // 古い順
    CHECK(HandleTable_GetNum(&table) == 1);
    CHECK(HandleTable_Find(&table, h[1]) != nullptr);                                  // 未登録のものは残る
    CHECK(table.DeleteRequestHandleNum == 0);
    CHECK(table.DeleteRequestNewest == nullptr && table.DeleteRequestOldest == nullptr);

    // 空のとき
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
    CHECK(g_termCalls == 3);

    HandleTable_Terminate(&table);
}

// 非同期読み込み中のハンドルは飛ばして、その次に古いものを削除する
static void TestProcessDeleteRequestsSkipsAsync()
{
    std::printf("TestProcessDeleteRequestsSkipsAsync\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    const int a = HandleTable_Add(&table, 0, -1);   // 最も古く登録（非同期読み込み中にする）
    const int b = HandleTable_Add(&table, 0, -1);
    const int c = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Sub(&table, a, 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, b, 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, c, 1, 0) == 0);
    HandleTable_Find(&table, a)->ASyncLoadCount = 1;

    // a は飛ばされ、b と c が古い順に削除される。残りは a の1個
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 1);
    CHECK(g_termCalls == 2);
    CHECK(g_termOrder[0] == b && g_termOrder[1] == c);
    CHECK(HandleTable_Find(&table, a) != nullptr);
    CHECK(HandleTable_Find(&table, a)->DeleteRequestFlag == 1);

    // 全部が非同期読み込み中なら、何も削除せず残り数を返す
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 1);
    CHECK(g_termCalls == 2);

    // 読み込みが終われば、次の呼び出しで削除される
    HandleTable_Find(&table, a)->ASyncLoadCount = 0;
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
    CHECK(g_termCalls == 3);
    CHECK(HandleTable_Find(&table, a) == nullptr);

    HandleTable_Terminate(&table);
}

// TerminateFunction が 1 を返したハンドルは、削除されずにリストから外れる（無限ループにならない）
static void TestProcessDeleteRequestsTerminateCancel()
{
    std::printf("TestProcessDeleteRequestsTerminateCancel\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    const int a = HandleTable_Add(&table, 0, -1);
    const int b = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Sub(&table, a, 1, 0) == 0);
    CHECK(HandleTable_Sub(&table, b, 1, 0) == 0);

    g_termResult = 1;
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
    CHECK(g_termCalls == 2);                                    // 各1回ずつ
    CHECK(HandleTable_GetNum(&table) == 2);                     // 削除されていない
    CHECK(HandleTable_Find(&table, a)->DeleteRequestFlag == 0); // リストからは外れている
    CHECK(HandleTable_Find(&table, b)->DeleteRequestFlag == 0);

    g_termResult = 0;
    HandleTable_Terminate(&table);
}

// 開始から 2ms 以上経つと、その種類の処理を打ち切る
static void TestProcessDeleteRequestsTimeLimit()
{
    std::printf("TestProcessDeleteRequestsTimeLimit\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int h[3];
    for (int i = 0; i < 3; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
        CHECK(HandleTable_Sub(&table, h[i], 1, 0) == 0);
    }

    // 1個の削除に 3ms かかる → 1個削除した時点で 2ms を超えるので、残りは次回に持ち越す
    g_termSleepMs = 3;
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 2);
    CHECK(g_termCalls == 1);
    CHECK(g_termOrder[0] == h[0]);

    // 開始時刻が十分古ければ、1個削除した直後に打ち切られる（最低1個は必ず処理する）
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now() - std::chrono::seconds(1)) == 1);
    CHECK(g_termCalls == 2);
    CHECK(g_termOrder[1] == h[1]);

    // 眠らなければ、残りを一度に処理できる
    g_termSleepMs = 0;
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
    CHECK(g_termCalls == 3);
    CHECK(g_termOrder[2] == h[2]);

    HandleTable_Terminate(&table);
}

// 未初期化のテーブル
static void TestProcessDeleteRequestsUninitialized()
{
    std::printf("TestProcessDeleteRequestsUninitialized\n");
    HandleTable table;
    CHECK(HandleTable_ProcessDeleteRequests(&table, std::chrono::steady_clock::now()) == 0);
}

static void TestRealloc()
{
    std::printf("TestRealloc\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    const int handle = HandleTable_Add(&table, 0, -1);
    CHECK(HandleTable_Realloc(&table, handle, sizeof(TestHandle)) == 0);        // 同じサイズ
    CHECK(HandleTable_Realloc(&table, handle, sizeof(HandleInfo) - 1) == -1);   // 共通ヘッダが切れる
    CHECK(HandleTable_Realloc(&table, handle + 1, 4096) == -1);                 // 無効なハンドル

    const size_t sizes[] = { 4096, 65536, 1 << 20, 3 << 20, sizeof(TestHandle) + 16, sizeof(TestHandle) };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        CHECK(HandleTable_Realloc(&table, handle, sizes[i]) == 0);
        TestHandle* data = (TestHandle*)HandleTable_Find(&table, handle);
        CHECK(data != nullptr);
        if (data != nullptr)
        {
            CHECK(data->Value == 42);                           // 中身が保たれる
            CHECK(data->Info.AllocSize == sizes[i]);
            CHECK(data->Info.Handle == handle);
        }
    }

    HandleTable_Terminate(&table);
}

// アドレスが変わっても、削除リクエストリストが壊れない
static void TestReallocKeepsDeleteRequestList()
{
    std::printf("TestReallocKeepsDeleteRequestList\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    int h[3];
    for (int i = 0; i < 3; i++)
    {
        h[i] = HandleTable_Add(&table, 0, -1);
        HandleTable_Sub(&table, h[i], 1, 0);
    }

    const size_t sizes[] = { 1 << 16, 1 << 20, 4 << 20, 1 << 10, 8 << 20 };
    for (size_t round = 0; round < sizeof(sizes) / sizeof(sizes[0]); round++)
    {
        for (int i = 0; i < 3; i++)
        {
            CHECK(HandleTable_Realloc(&table, h[i], sizes[round] + (size_t)i * 64) == 0);

            // 古い方からたどった順番と、新しい方からたどった順番が、一致している
            HandleInfo* a = table.DeleteRequestOldest;
            CHECK(a == HandleTable_Find(&table, h[0]));
            CHECK(a->DeleteRequestNewer == HandleTable_Find(&table, h[1]));
            CHECK(a->DeleteRequestNewer->DeleteRequestNewer == HandleTable_Find(&table, h[2]));
            HandleInfo* b = table.DeleteRequestNewest;
            CHECK(b == HandleTable_Find(&table, h[2]));
            CHECK(b->DeleteRequestOlder == HandleTable_Find(&table, h[1]));
            CHECK(b->DeleteRequestOlder->DeleteRequestOlder == HandleTable_Find(&table, h[0]));
        }
    }

    HandleTable_Terminate(&table);
}

// ダンプと数の取得
static void TestDumpAndCounts()
{
    std::printf("TestDumpAndCounts\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 8);

    CHECK(HandleTable_Dump(&table) == 0);
    CHECK(g_dumpCalls == 0);
    for (int i = 0; i < 3; i++)
    {
        HandleTable_Add(&table, 0, -1);
    }
    CHECK(HandleTable_Dump(&table) == 0);
    CHECK(g_dumpCalls == 3);
    CHECK(HandleTable_GetNum(&table) == 3);
    CHECK(HandleTable_GetMaxNum(&table) == 8);

    HandleTable_Terminate(&table);
}

// 複数のスレッドから同時に作成・削除しても壊れない
static void TestConcurrentAddSub()
{
    std::printf("TestConcurrentAddSub\n");
    ResetCounters();
    HandleTable table;
    InitTable(&table, 64);

    std::atomic<int> errors(0);
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; t++)
    {
        threads.push_back(std::thread([&table, &errors]
        {
            for (int i = 0; i < 2000; i++)
            {
                const int handle = HandleTable_Add(&table, 0, -1);
                if (handle < 0 || HandleTable_Find(&table, handle) == nullptr)
                {
                    ++errors;
                    continue;
                }
                if (HandleTable_Sub(&table, handle, 0, 0) != 0)
                {
                    ++errors;
                }
            }
        }));
    }
    for (size_t i = 0; i < threads.size(); i++)
    {
        threads[i].join();
    }

    CHECK(errors == 0);
    CHECK(HandleTable_GetNum(&table) == 0);
    CHECK(table.AreaMin == 0 && table.AreaMax == 0);

    HandleTable_Terminate(&table);
}

// ================================================================================================
// 全種類のハンドル管理と、公開API（handle.h）のテスト
// ================================================================================================

// 全種類のテーブルのうち、指定の種類を、テスト用の関数で初期化する
static HandleTable* InitGlobalTable(int HandleType, int MaxNum)
{
    HandleTable* table = HandleManager_GetTable(HandleType);
    CHECK(table != nullptr);
    CHECK(HandleTable_Initialize(table, HandleType, sizeof(TestHandle), MaxNum, TestInit, TestTerm, TestDump, "Global") == 0);
    return table;
}

// 種類の範囲外は、どの公開API・GetTable でもエラーになる
static void TestPublicApiOutOfRange()
{
    std::printf("TestPublicApiOutOfRange\n");
    CHECK(HandleManager_GetTable(-1) == nullptr);
    CHECK(HandleManager_GetTable(HANDLEVALUE_TYPE_MAX) == nullptr);
    CHECK(HandleManager_GetTable(0) != nullptr);
    CHECK(HandleManager_GetTable(HANDLEVALUE_TYPE_MAX - 1) != nullptr);
    CHECK(HandleManager_GetTable(1) != HandleManager_GetTable(2));

    CHECK(GetHandleNum(-1) == -1);
    CHECK(GetHandleNum(HANDLEVALUE_TYPE_MAX) == -1);
    CHECK(GetMaxHandleNum(-1) == -1);
    CHECK(GetMaxHandleNum(HANDLEVALUE_TYPE_MAX) == -1);
    CHECK(DumpHandleInfo(-1) == -1);
    CHECK(DumpHandleInfo(HANDLEVALUE_TYPE_MAX) == -1);
}

// 数・最大数・ダンプ。未初期化の種類は、数も最大数も 0、ダンプは -1
static void TestPublicApiCounts()
{
    std::printf("TestPublicApiCounts\n");
    ResetCounters();

    CHECK(GetHandleNum(5) == 0);
    CHECK(GetMaxHandleNum(5) == 0);
    CHECK(DumpHandleInfo(5) == -1);

    HandleTable* table = InitGlobalTable(5, 16);
    CHECK(GetMaxHandleNum(5) == 16);
    CHECK(GetHandleNum(5) == 0);
    CHECK(DumpHandleInfo(5) == 0);
    CHECK(g_dumpCalls == 0);

    const int a = HandleTable_Add(table, 0, -1);
    const int b = HandleTable_Add(table, 0, -1);
    CHECK(HandleValue_GetType(a) == 5 && HandleValue_GetType(b) == 5);
    CHECK(GetHandleNum(5) == 2);
    CHECK(GetHandleNum(6) == 0);            // 他の種類には影響しない
    CHECK(DumpHandleInfo(5) == 0);
    CHECK(g_dumpCalls == 2);

    HandleTable_Terminate(table);
    CHECK(GetHandleNum(5) == 0);
    CHECK(DumpHandleInfo(5) == -1);
}

// SetDeleteHandleFlag：登録でき、削除で -1 が書かれる。無効なハンドルは -1
static void TestSetDeleteHandleFlag()
{
    std::printf("TestSetDeleteHandleFlag\n");
    ResetCounters();
    HandleTable* table = InitGlobalTable(3, 8);

    const int handle = HandleTable_Add(table, 0, -1);
    int flag = 0;
    CHECK(SetDeleteHandleFlag(handle, &flag) == 0);
    CHECK(flag == 0);

    // 未初期化の種類、範囲外の添字、エラービット、種類が違うもの
    CHECK(SetDeleteHandleFlag(HandleValue_Make(4, 0, 0), &flag) == -1);
    CHECK(SetDeleteHandleFlag(handle + 1, &flag) == -1);
    CHECK(SetDeleteHandleFlag((int)(handle | 0x80000000u), &flag) == -1);
    CHECK(SetDeleteHandleFlag(-1, &flag) == -1);

    CHECK(HandleTable_Sub(table, handle, 0, 0) == 0);
    CHECK(flag == -1);
    // 削除済みのハンドルは無効
    CHECK(SetDeleteHandleFlag(handle, &flag) == -1);

    HandleTable_Terminate(table);
}

// DeleteRequestHandleDelete：メインスレッドの記録前、または別スレッドからは -1
static void TestDeleteRequestHandleDeleteMainThreadOnly()
{
    std::printf("TestDeleteRequestHandleDeleteMainThreadOnly\n");
    CHECK(HandleManager_IsMainThread() == 0);
    CHECK(DeleteRequestHandleDelete(0) == -1);
    CHECK(DeleteRequestHandleDelete(1) == -1);

    HandleManager_SetMainThread();
    CHECK(HandleManager_IsMainThread() == 1);
    CHECK(DeleteRequestHandleDelete(0) == 0);

    int otherResult = 1;
    int otherIsMain = 1;
    std::thread other([&] {
        otherIsMain = HandleManager_IsMainThread();
        otherResult = DeleteRequestHandleDelete(0);
    });
    other.join();
    CHECK(otherIsMain == 0);
    CHECK(otherResult == -1);
}

// 複数の種類にまたがる削除リクエストが、1回の呼び出しで処理される
static void TestDeleteRequestHandleDeleteAcrossTypes()
{
    std::printf("TestDeleteRequestHandleDeleteAcrossTypes\n");
    ResetCounters();
    HandleManager_SetMainThread();
    HandleTable* t1 = InitGlobalTable(1, 8);
    HandleTable* t2 = InitGlobalTable(2, 8);
    HandleTable* t31 = InitGlobalTable(31, 8);

    const int a = HandleTable_Add(t1, 0, -1);
    const int b = HandleTable_Add(t2, 0, -1);
    const int c = HandleTable_Add(t31, 0, -1);
    const int keep = HandleTable_Add(t2, 0, -1);        // 削除リクエストを出さないもの
    CHECK(HandleTable_Sub(t1, a, 1, 0) == 0);
    CHECK(HandleTable_Sub(t2, b, 1, 0) == 0);
    CHECK(HandleTable_Sub(t31, c, 1, 0) == 0);
    CHECK(GetHandleNum(1) == 1 && GetHandleNum(2) == 2 && GetHandleNum(31) == 1);

    CHECK(DeleteRequestHandleDelete(0) == 0);
    CHECK(g_termCalls == 3);
    CHECK(GetHandleNum(1) == 0);
    CHECK(GetHandleNum(2) == 1);
    CHECK(GetHandleNum(31) == 0);
    CHECK(HandleTable_Find(t2, keep) != nullptr);

    HandleTable_Terminate(t1);
    HandleTable_Terminate(t2);
    HandleTable_Terminate(t31);
}

// AllDelete が 0 のときは、非同期読み込み中のハンドルを待たずに戻る
static void TestDeleteRequestHandleDeleteNoWait()
{
    std::printf("TestDeleteRequestHandleDeleteNoWait\n");
    ResetCounters();
    HandleManager_SetMainThread();
    HandleTable* table = InitGlobalTable(7, 8);

    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(HandleTable_Sub(table, handle, 1, 0) == 0);
    HandleTable_Find(table, handle)->ASyncLoadCount = 1;

    CHECK(DeleteRequestHandleDelete(0) == 0);
    CHECK(GetHandleNum(7) == 1);
    CHECK(g_termCalls == 0);

    HandleTable_Find(table, handle)->ASyncLoadCount = 0;
    CHECK(DeleteRequestHandleDelete(0) == 0);
    CHECK(GetHandleNum(7) == 0);

    HandleTable_Terminate(table);
}

// AllDelete が 0 以外のときは、非同期読み込みが終わるのを待って、全て削除する
static void TestDeleteRequestHandleDeleteAllWaits()
{
    std::printf("TestDeleteRequestHandleDeleteAllWaits\n");
    ResetCounters();
    HandleManager_SetMainThread();
    HandleTable* t1 = InitGlobalTable(8, 8);
    HandleTable* t2 = InitGlobalTable(9, 8);

    const int a = HandleTable_Add(t1, 0, -1);
    const int b = HandleTable_Add(t2, 0, -1);
    CHECK(HandleTable_Sub(t1, a, 1, 0) == 0);
    CHECK(HandleTable_Sub(t2, b, 1, 0) == 0);
    HandleTable_Find(t1, a)->ASyncLoadCount = 1;

    // 別スレッドが、30ms 後に非同期読み込みを終わらせる
    std::atomic<bool> finished(false);
    std::thread worker([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        std::lock_guard<std::recursive_mutex> lock(t1->CriticalSection);
        HandleTable_Find(t1, a)->ASyncLoadCount = 0;
        finished = true;
    });

    const auto start = std::chrono::steady_clock::now();
    CHECK(DeleteRequestHandleDelete(1) == 0);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    worker.join();

    CHECK(finished.load());
    CHECK(elapsed >= 25);                   // 終わるまで待った
    CHECK(GetHandleNum(8) == 0);
    CHECK(GetHandleNum(9) == 0);
    CHECK(g_termCalls == 2);

    HandleTable_Terminate(t1);
    HandleTable_Terminate(t2);
}

// 全部削除でも、2ms の打ち切りで1回では終わらない量（遅い終了関数）を、最後まで削除する
static void TestDeleteRequestHandleDeleteAllManySlow()
{
    std::printf("TestDeleteRequestHandleDeleteAllManySlow\n");
    ResetCounters();
    HandleManager_SetMainThread();
    HandleTable* table = InitGlobalTable(10, 16);

    g_termSleepMs = 3;                      // 1個削除するたびに 2ms を超える
    for (int i = 0; i < 6; i++)
    {
        const int handle = HandleTable_Add(table, 0, -1);
        CHECK(HandleTable_Sub(table, handle, 1, 0) == 0);
    }

    // AllDelete が 0 なら、1回では終わらない（1種類につき、2ms を超えた時点で打ち切り）
    CHECK(DeleteRequestHandleDelete(0) == 0);
    CHECK(GetHandleNum(10) > 0);

    // AllDelete が 0 以外なら、最後まで削除する
    CHECK(DeleteRequestHandleDelete(1) == 0);
    CHECK(GetHandleNum(10) == 0);
    CHECK(g_termCalls == 6);

    HandleTable_Terminate(table);
}

// ================================================================================================
// 非同期ローダーのテスト
// ================================================================================================

// 条件が成り立つまで、毎フレームの処理（メインスレッドへの依頼の処理）を回しながら待つ。時間切れで false
static bool WaitFrames(const std::function<bool()>& Condition, int TimeoutMs = 10000)
{
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    while (!Condition())
    {
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() > TimeoutMs)
        {
            return false;
        }
    }
    return true;
}

// 開くまでジョブを止めておくための門
static void WaitGate(const std::atomic<bool>& Gate)
{
    while (!Gate.load())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

static void LoaderBegin(int MaxResume = 0, int ProcessorNum = 8)
{
    CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == 0);
    if (MaxResume != 0)
    {
        SetASyncLoadThreadNum(MaxResume);
    }
    CHECK(AsyncLoader_Setup(ProcessorNum) == 0);
}

static void LoaderEnd()
{
    CHECK(AsyncLoader_Close() == 0);
    CHECK(AsyncLoader_Terminate() == 0);
}

// 初期化と終了：順序の誤り、メインスレッド以外
static void TestAsyncLoaderInitialize()
{
    std::printf("TestAsyncLoaderInitialize\n");

    // 初期化前
    CHECK(AsyncLoader_Terminate() == -1);
    CHECK(AsyncLoader_Setup(8) == -1);
    CHECK(AsyncLoader_Close() == -1);
    CHECK(AsyncLoader_AddJob([] {}) == -1);
    CHECK(AsyncLoader_ProcessMainThreadRequests() == -1);
    CHECK(AsyncLoader_MainThreadProcessJob(0) == -1);
    CHECK(AsyncLoader_AddMainThreadRequest([] { return 0; }) == -1);

    CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == 0);
    CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == -1);       // 初期化済み
    CHECK(GetASyncLoadNum() == 0);
    CHECK(AsyncLoader_IsMainThread() == 1);
    CHECK(AsyncLoader_AddJob(std::function<void()>()) == -1);               // 関数が空

    // メインスレッド以外
    int isMain = 1;
    int process = 0;
    int close = 0;
    int processJob = 0;
    std::thread other([&] {
        isMain = AsyncLoader_IsMainThread();
        process = AsyncLoader_ProcessMainThreadRequests();
        close = AsyncLoader_Close();
        processJob = AsyncLoader_MainThreadProcessJob(0);
    });
    other.join();
    CHECK(isMain == 0);
    CHECK(process == -1);
    CHECK(close == -1);
    CHECK(processJob == -1);

    CHECK(AsyncLoader_Terminate() == 0);

    // 終了後に、もう一度初期化できる
    CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == 0);
    CHECK(AsyncLoader_Terminate() == 0);
}

// Setup：33 本が休止した状態で作られる。同時に動かす数の既定値と丸め
static void TestAsyncLoaderSetup()
{
    std::printf("TestAsyncLoaderSetup\n");

    struct Case { int Preset; int ProcessorNum; int Expected; };
    const Case cases[] = {
        {   0,  8,  7 },    // 既定：論理プロセッサ数 - 1
        {   0,  1,  1 },    // 0 になる場合は 1
        {   0,  0,  1 },
        {   0, -3,  1 },
        { 100,  8, 32 },    // Setup 前の設定も、1〜32 に丸める（D5）
        {   5,  8,  5 },
        {  -2,  8,  1 },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == 0);
        if (cases[i].Preset != 0)
        {
            SetASyncLoadThreadNum(cases[i].Preset);
        }
        CHECK(AsyncLoader_Setup(cases[i].ProcessorNum) == 0);
        CHECK(AsyncLoader_GetWorkerNum() == 32);
        CHECK(AsyncLoader_GetMaxResumeNum() == cases[i].Expected);
        CHECK(AsyncLoader_GetResumeNum() == 0);
        CHECK(AsyncLoader_GetSuspendedWorkerNum() == 33);                   // 通常 32 + 専用 1
        CHECK(AsyncLoader_Setup(8) == -1);                                   // 作成済み
        CHECK(AsyncLoader_Terminate() == -1);                                // ワーカーが残っている

        // Setup 後の設定は、すぐ反映され、1〜32 に丸められる
        SetASyncLoadThreadNum(100);
        CHECK(AsyncLoader_GetMaxResumeNum() == 32);
        SetASyncLoadThreadNum(0);
        CHECK(AsyncLoader_GetMaxResumeNum() == 1);
        SetASyncLoadThreadNum(3);
        CHECK(AsyncLoader_GetMaxResumeNum() == 3);

        LoaderEnd();
        CHECK(AsyncLoader_GetWorkerNum() == 0);
    }
}

// ジョブがワーカー上で実行され、実行後に表から消える。ジョブIDは登録順に増える
static void TestAsyncLoaderRunsJobs()
{
    std::printf("TestAsyncLoaderRunsJobs\n");
    LoaderBegin();

    const std::thread::id mainId = std::this_thread::get_id();
    std::atomic<int> count(0);
    std::atomic<int> onMain(0);
    int lastId = -1;
    bool idsIncrease = true;
    for (int i = 0; i < 20; i++)
    {
        const int id = AsyncLoader_AddJob([&] {
            if (std::this_thread::get_id() == mainId) onMain++;
            count++;
        });
        if (id < 0 || id <= lastId) idsIncrease = false;
        lastId = id;
    }
    CHECK(idsIncrease);
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
    CHECK(count.load() == 20);
    CHECK(onMain.load() == 0);

    LoaderEnd();
}

// 古い順（ジョブID順）に実行される
static void TestAsyncLoaderOrder()
{
    std::printf("TestAsyncLoaderOrder\n");
    LoaderBegin(1);                                  // 同時に 1 本だけ動かす

    std::mutex mutex;
    std::vector<int> order;
    for (int i = 0; i < 8; i++)
    {
        AsyncLoader_AddJob([&, i] {
            std::lock_guard<std::mutex> lock(mutex);
            order.push_back(i);
        });
    }
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));

    CHECK(order.size() == 8);
    bool inOrder = (order.size() == 8);
    for (size_t i = 0; inOrder && i < order.size(); i++)
    {
        if (order[i] != (int)i) inOrder = false;
    }
    CHECK(inOrder);

    LoaderEnd();
}

// 同時に動かすワーカー数が、上限を超えない
static void TestAsyncLoaderMaxResume()
{
    std::printf("TestAsyncLoaderMaxResume\n");
    LoaderBegin(3);

    std::atomic<bool> gate(false);
    std::atomic<int> active(0);
    std::atomic<int> maxActive(0);
    std::atomic<int> done(0);
    for (int i = 0; i < 10; i++)
    {
        AsyncLoader_AddJob([&] {
            const int now = ++active;
            int prev = maxActive.load();
            while (now > prev && !maxActive.compare_exchange_weak(prev, now)) {}
            WaitGate(gate);
            --active;
            ++done;
        });
    }

    CHECK(WaitFrames([&] { return active.load() == 3; }));
    // 4 本目が動かないことを、少し回して確認する
    for (int i = 0; i < 30; i++)
    {
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(maxActive.load() == 3);
    CHECK(AsyncLoader_GetResumeNum() == 3);

    gate = true;
    CHECK(WaitFrames([&] { return done.load() == 10 && GetASyncLoadNum() == 0; }));
    CHECK(maxActive.load() == 3);

    LoaderEnd();
}

// ジョブが満杯（32768 件）のとき、AddJob は -1 を返す（D1）
static void TestAsyncLoaderJobFull()
{
    std::printf("TestAsyncLoaderJobFull\n");
    LoaderBegin(1);

    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    std::atomic<int> ran(0);
    bool allAdded = true;
    int lastId = -1;

    // 1 本目を実行中にして、ワーカーを塞ぐ
    AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); });
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    for (int i = 1; i < ASYNCLOAD_JOB_MAXNUM; i++)
    {
        lastId = AsyncLoader_AddJob([&] { ran++; });
        if (lastId < 0) allAdded = false;
    }
    CHECK(allAdded);
    CHECK(GetASyncLoadNum() == ASYNCLOAD_JOB_MAXNUM);
    CHECK(AsyncLoader_AddJob([] {}) == -1);
    CHECK(GetASyncLoadNum() == ASYNCLOAD_JOB_MAXNUM);

    // 1 つ取り消せば、また積める
    CHECK(AsyncLoader_DeleteJob(lastId, 0) == 0);
    CHECK(AsyncLoader_AddJob([&] { ran++; }) >= 0);

    gate = true;
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }, 30000));
    CHECK(ran.load() == ASYNCLOAD_JOB_MAXNUM - 1);

    LoaderEnd();
}

// 取り消し：0（未実行）／-1（存在しない）／-2（実行中）
static void TestAsyncLoaderDeleteJob()
{
    std::printf("TestAsyncLoaderDeleteJob\n");
    LoaderBegin(1);

    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    std::atomic<int> finishedA(0);
    std::atomic<int> ranB(0);
    std::atomic<int> ranC(0);

    const int idA = AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); finishedA = 1; });
    CHECK(WaitFrames([&] { return started.load() == 1; }));
    const int idB = AsyncLoader_AddJob([&] { ranB = 1; });
    const int idC = AsyncLoader_AddJob([&] { ranC = 1; });
    CHECK(GetASyncLoadNum() == 3);

    CHECK(AsyncLoader_DeleteJob(idB, 0) == 0);          // 未実行：取り消せる
    CHECK(AsyncLoader_DeleteJob(idB, 0) == -1);         // 既に無い
    CHECK(AsyncLoader_DeleteJob(idA, 1) == -2);         // メインスレッドから、実行中：取り消せない
    CHECK(GetASyncLoadNum() == 2);

    // メインスレッド以外からの取り消しなら、実行中でも表から外せる（関数は最後まで実行される）
    CHECK(AsyncLoader_DeleteJob(idA, 0) == 0);
    CHECK(GetASyncLoadNum() == 1);
    CHECK(AsyncLoader_DeleteJob(idA, 0) == -1);
    CHECK(finishedA.load() == 0);

    gate = true;
    CHECK(WaitFrames([&] { return finishedA.load() == 1 && ranC.load() == 1 && GetASyncLoadNum() == 0; }));
    CHECK(ranB.load() == 0);
    CHECK(AsyncLoader_DeleteJob(idC, 0) == -1);         // 完了済み
    CHECK(AsyncLoader_DeleteJob(999999, 0) == -1);
    CHECK(AsyncLoader_DeleteJob(-1, 0) == -1);

    LoaderEnd();
}

// ワーカーからメインスレッドへの依頼：メインスレッドで実行され、結果が返る
static void TestAsyncLoaderMainThreadRequest()
{
    std::printf("TestAsyncLoaderMainThreadRequest\n");
    LoaderBegin();

    const std::thread::id mainId = std::this_thread::get_id();
    CHECK(AsyncLoader_AddMainThreadRequest([] { return 1; }) == -1);       // ワーカー以外からは -1

    std::atomic<int> result(-1);
    std::atomic<int> ranOnMain(0);
    std::atomic<int> finished(0);
    AsyncLoader_AddJob([&] {
        const int r = AsyncLoader_AddMainThreadRequest([&] {
            ranOnMain = (std::this_thread::get_id() == mainId) ? 1 : 0;
            return 42;
        });
        result = r;
        finished = 1;
    });

    // メインスレッドが処理するまで、依頼を出したワーカーは眠っている
    for (int i = 0; i < 50 && AsyncLoader_GetMainThreadRequestNum() == 0; i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    CHECK(AsyncLoader_GetMainThreadRequestNum() == 1);
    CHECK(finished.load() == 0);

    CHECK(WaitFrames([&] { return finished.load() == 1 && GetASyncLoadNum() == 0; }));
    CHECK(result.load() == 42);
    CHECK(ranOnMain.load() == 1);
    CHECK(AsyncLoader_GetMainThreadRequestNum() == 0);

    LoaderEnd();
}

// 依頼の処理は 2ms で打ち切り、残りは次回へ持ち越す
static void TestAsyncLoaderRequestTimeLimit()
{
    std::printf("TestAsyncLoaderRequestTimeLimit\n");
    LoaderBegin(8);

    std::atomic<int> executed(0);
    std::atomic<int> finished(0);
    for (int i = 0; i < 3; i++)
    {
        AsyncLoader_AddJob([&] {
            AsyncLoader_AddMainThreadRequest([&] {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                executed++;
                return 0;
            });
            finished++;
        });
    }

    // 3 本とも依頼を出すまで待つ（その間、メインスレッドは処理しない）
    for (int i = 0; i < 5000 && AsyncLoader_GetMainThreadRequestNum() < 3; i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(AsyncLoader_GetMainThreadRequestNum() == 3);

    CHECK(AsyncLoader_ProcessMainThreadRequests() == 0);
    CHECK(executed.load() == 1);                         // 1 つ目で 2ms を超えるので、残りは持ち越し
    CHECK(AsyncLoader_GetMainThreadRequestNum() == 2);

    CHECK(WaitFrames([&] { return finished.load() == 3 && GetASyncLoadNum() == 0; }));
    CHECK(executed.load() == 3);

    LoaderEnd();
}

// 今すぐ処理（未実行のジョブ）：専用ワーカーで実行され、通常ワーカーの上限とは別
static void TestAsyncLoaderMainThreadProcessJob()
{
    std::printf("TestAsyncLoaderMainThreadProcessJob\n");
    LoaderBegin(1);

    const std::thread::id mainId = std::this_thread::get_id();
    CHECK(AsyncLoader_MainThreadProcessJob(12345) == -1);                   // 存在しないジョブ

    // 通常ワーカーを、実行中のジョブで塞ぐ
    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); });
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    // 未実行のジョブ B：専用ワーカーで実行される。B はメインスレッドへの依頼も出す
    std::atomic<int> bOnMain(-1);
    std::atomic<int> bRequestResult(-1);
    std::atomic<int> bDone(0);
    const int idB = AsyncLoader_AddJob([&] {
        bOnMain = (std::this_thread::get_id() == mainId) ? 1 : 0;
        bRequestResult = AsyncLoader_AddMainThreadRequest([] { return 7; });
        bDone = 1;
    });
    CHECK(idB >= 0);
    CHECK(AsyncLoader_MainThreadProcessJob(idB) == 0);
    CHECK(bDone.load() == 1);
    CHECK(bOnMain.load() == 0);
    CHECK(bRequestResult.load() == 7);
    CHECK(GetASyncLoadNum() == 1);                                       // 塞いでいるジョブだけが残る
    CHECK(AsyncLoader_MainThreadProcessJob(idB) == -1);                     // 既に無い

    // 専用ワーカーは、続けて使える
    std::atomic<int> b2Done(0);
    const int idB2 = AsyncLoader_AddJob([&] { b2Done = 1; });
    CHECK(AsyncLoader_MainThreadProcessJob(idB2) == 0);
    CHECK(b2Done.load() == 1);

    gate = true;
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
    LoaderEnd();
}

// 今すぐ処理（実行中のジョブ）：完了を待つ
static void TestAsyncLoaderMainThreadProcessRunningJob()
{
    std::printf("TestAsyncLoaderMainThreadProcessRunningJob\n");
    LoaderBegin();

    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    std::atomic<int> done(0);
    const int id = AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); done = 1; });
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        gate = true;
    });
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    CHECK(AsyncLoader_MainThreadProcessJob(id) == 0);
    const long long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    opener.join();

    CHECK(elapsed >= 25);
    CHECK(done.load() == 1);
    CHECK(GetASyncLoadNum() == 0);

    LoaderEnd();
}

// Setup 前でも、ジョブは積める。「今すぐ処理」は専用ワーカーが無いので -1。Terminate で破棄される
static void TestAsyncLoaderWithoutSetup()
{
    std::printf("TestAsyncLoaderWithoutSetup\n");
    CHECK(AsyncLoader_Initialize(std::this_thread::get_id()) == 0);

    std::atomic<int> ran(0);
    const int id = AsyncLoader_AddJob([&] { ran = 1; });
    CHECK(id >= 0);
    CHECK(GetASyncLoadNum() == 1);
    CHECK(AsyncLoader_MainThreadProcessJob(id) == -1);
    CHECK(AsyncLoader_Close() == 0);
    CHECK(AsyncLoader_Terminate() == 0);
    CHECK(ran.load() == 0);
}

// Close → Terminate → Initialize → Setup を繰り返せる
static void TestAsyncLoaderRestart()
{
    std::printf("TestAsyncLoaderRestart\n");
    for (int round = 0; round < 3; round++)
    {
        LoaderBegin();
        std::atomic<int> count(0);
        for (int i = 0; i < 5; i++)
        {
            AsyncLoader_AddJob([&] { count++; });
        }
        CHECK(WaitFrames([&] { return count.load() == 5 && GetASyncLoadNum() == 0; }));
        LoaderEnd();
    }
}

// 処理の途中で Close しても、止まらずに終わる（実行中の依頼は Close が処理する）
static void TestAsyncLoaderCloseWhileBusy()
{
    std::printf("TestAsyncLoaderCloseWhileBusy\n");
    LoaderBegin();

    for (int i = 0; i < 6; i++)
    {
        AsyncLoader_AddJob([] {
            for (int k = 0; k < 3; k++)
            {
                AsyncLoader_AddMainThreadRequest([] {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    return 0;
                });
            }
        });
    }
    LoaderEnd();
}

// ================================================================================================
// 非同期読み込みのカウントと、待ち処理のテスト
// ================================================================================================

static std::atomic<int> g_callbackCalls(0);
static std::atomic<int> g_callbackHandle(0);
static std::atomic<void*> g_callbackData(nullptr);

static void TestFinishCallback(int Handle, void* Data)
{
    g_callbackCalls++;
    g_callbackHandle = Handle;
    g_callbackData = Data;
}

static void ResetCallbackCounters()
{
    g_callbackCalls = 0;
    g_callbackHandle = 0;
    g_callbackData = nullptr;
}

// Inc / Dec / Set / Get：カウント、ジョブ番号、完了コールバック。0 を下回るチェックはしない
static void TestAsyncCountIncDec()
{
    std::printf("TestAsyncCountIncDec\n");
    HandleManager_SetMainThread();
    ResetCounters();
    ResetCallbackCounters();
    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);
    HandleInfo* info = HandleTable_Find(table, handle);

    // 無効なハンドル（範囲外の値、未初期化の種類、古いID）は、どれも -1
    const int uninit = HandleValue_Make(12, 0, 0);
    CHECK(IncASyncLoadCount(-1, 0) == -1);
    CHECK(IncASyncLoadCount(uninit, 0) == -1);
    CHECK(IncASyncLoadCount(handle + 1, 0) == -1);
    CHECK(DecASyncLoadCount(uninit) == -1);
    CHECK(DecASyncLoadCount(handle + 1) == -1);
    CHECK(SetASyncDataNumber(uninit, 0) == -1);
    CHECK(GetASyncLoadFinishDeleteFlag(uninit) == -1);
    CHECK(GetASyncLoadFinishDeleteFlag(-1) == -1);

    // Inc：数を増やし、ジョブ番号を保存する
    CHECK(IncASyncLoadCount(handle, 5) == 0);
    CHECK(info->ASyncLoadCount == 1 && info->ASyncDataNumber == 5);
    CHECK(IncASyncLoadCount(handle, 6) == 0);
    CHECK(info->ASyncLoadCount == 2 && info->ASyncDataNumber == 6);
    CHECK(SetASyncDataNumber(handle, 9) == 0);
    CHECK(info->ASyncLoadCount == 2 && info->ASyncDataNumber == 9);

    // 読み込み中は、コールバックを登録するだけ（呼ばない）
    int data = 0;
    CHECK(SetASyncLoadFinishCallback(handle, TestFinishCallback, &data) == 0);
    CHECK(g_callbackCalls.load() == 0);
    CHECK(SetASyncLoadFinishCallback(handle, nullptr, &data) == -1);

    // Dec：0 になったときに、コールバックを 1 回だけ呼ぶ
    CHECK(DecASyncLoadCount(handle) == 0);
    CHECK(info->ASyncLoadCount == 1);
    CHECK(g_callbackCalls.load() == 0);
    CHECK(DecASyncLoadCount(handle) == 0);
    CHECK(info->ASyncLoadCount == 0);
    CHECK(g_callbackCalls.load() == 1);
    CHECK(g_callbackHandle.load() == handle);
    CHECK(g_callbackData.load() == &data);

    // 0 を下回っても、チェックはしない（本家と同じ）。コールバックも呼ばない
    CHECK(DecASyncLoadCount(handle) == 0);
    CHECK(info->ASyncLoadCount == -1);
    CHECK(g_callbackCalls.load() == 1);

    // 既に完了している（カウントが 0）ハンドルへの登録は、その場で呼ぶ
    const int handle2 = HandleTable_Add(table, 0, -1);
    int data2 = 0;
    CHECK(SetASyncLoadFinishCallback(handle2, TestFinishCallback, &data2) == 0);
    CHECK(g_callbackCalls.load() == 2);
    CHECK(g_callbackHandle.load() == handle2);
    CHECK(g_callbackData.load() == &data2);
    CHECK(SetASyncLoadFinishCallback(uninit, TestFinishCallback, &data2) == -1);
    CHECK(g_callbackCalls.load() == 2);

    HandleTable_Terminate(table);
}

// 完了後に削除する指定：読み込み中は印を立て、Dec で 0 になったら削除リクエストに積む。完了済みならその場で削除
static void TestAsyncFinishDelete()
{
    std::printf("TestAsyncFinishDelete\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);

    CHECK(SetASyncLoadFinishDeleteFlag(-1) == -1);
    CHECK(SetASyncLoadFinishDeleteFlag(HandleValue_Make(12, 0, 0)) == -1);

    // 読み込み中
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(GetASyncLoadFinishDeleteFlag(handle) == 0);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    CHECK(SetASyncLoadFinishDeleteFlag(handle) == 0);
    CHECK(GetASyncLoadFinishDeleteFlag(handle) == 1);
    CHECK(HandleTable_Find(table, handle) != nullptr);                  // まだ削除されない
    CHECK(g_termCalls == 0);

    CHECK(DecASyncLoadCount(handle) == 0);                              // 完了：削除リクエストに積まれる
    HandleInfo* info = HandleTable_Find(table, handle);
    CHECK(info != nullptr && info->DeleteRequestFlag == 1);
    CHECK(g_termCalls == 0);

    CHECK(DeleteRequestHandleDelete(0) == 0);                           // 次の処理で削除される
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);

    // 完了済み：その場で削除する
    const int handle2 = HandleTable_Add(table, 0, -1);
    CHECK(SetASyncLoadFinishDeleteFlag(handle2) == 0);
    CHECK(HandleTable_Find(table, handle2) == nullptr);
    CHECK(g_termCalls == 2);

    HandleTable_Terminate(table);
}

// CheckHandleASyncLoad / GetHandleASyncLoadResult
static void TestAsyncCheckAndResult()
{
    std::printf("TestAsyncCheckAndResult\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);
    const int uninit = HandleValue_Make(12, 0, 0);

    CHECK(CheckHandleASyncLoad(handle) == 0);
    CHECK(CheckHandleASyncLoad(uninit) == -1);
    CHECK(CheckHandleASyncLoad(handle + 1) == -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    CHECK(CheckHandleASyncLoad(handle) == 1);
    CHECK(DecASyncLoadCount(handle) == 0);
    CHECK(CheckHandleASyncLoad(handle) == 0);

    HandleTable_Find(table, handle)->ASyncLoadResult = 123;
    CHECK(GetHandleASyncLoadResult(handle) == 123);
    CHECK(GetHandleASyncLoadResult(uninit) == -1);
    CHECK(GetHandleASyncLoadResult(handle + 1) == -1);

    HandleTable_Terminate(table);
}

// 有効判定（待つ版）：非同期読み込み中でなければ、待たない版と同じ
static void TestHandleCheckNoAsync()
{
    std::printf("TestHandleCheckNoAsync\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* uninitTable = HandleManager_GetTable(13);
    CHECK(HandleTable_Check(uninitTable, HandleValue_Make(13, 0, 0)) == nullptr);       // 未初期化

    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(HandleTable_Check(table, handle) == HandleTable_Find(table, handle));
    CHECK(HandleTable_Check(table, handle) != nullptr);
    CHECK(HandleTable_Check(table, -1) == nullptr);                                      // エラービット
    CHECK(HandleTable_Check(table, handle + 1) == nullptr);                              // 空の枠
    CHECK(HandleTable_Check(table, HandleValue_Make(10, 0, HandleValue_GetCheckID(handle))) == nullptr);   // 種類が違う
    CHECK(HandleTable_Check(table, HandleValue_Make(11, 0, (HandleValue_GetCheckID(handle) + 1) & 0xFF)) == nullptr);   // IDが違う
    CHECK(HandleTable_Check(table, HandleValue_Make(11, 8, 0)) == nullptr);              // 添字が範囲外

    HandleTable_Terminate(table);
}

// 有効判定（待つ版）：カウントが 2 以上、またはジョブ番号が無いときは、完了まで待つ
static void TestHandleCheckWaits()
{
    std::printf("TestHandleCheckWaits\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);

    struct Variant { int IncCount; int DataNumber; };
    const Variant variants[] = { { 2, 3 }, { 1, -1 } };
    for (size_t v = 0; v < sizeof(variants) / sizeof(variants[0]); v++)
    {
        const int handle = HandleTable_Add(table, 0, -1);
        for (int i = 0; i < variants[v].IncCount; i++)
        {
            CHECK(IncASyncLoadCount(handle, variants[v].DataNumber) == 0);
        }

        // 別のスレッドが、30ms 後に完了させる（ロックを手放して待たないと、ここで止まる）
        const int count = variants[v].IncCount;
        std::thread worker([handle, count] {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            for (int i = 0; i < count; i++)
            {
                DecASyncLoadCount(handle);
            }
        });

        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        HandleInfo* info = HandleTable_Check(table, handle);
        const long long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        worker.join();

        CHECK(info != nullptr);
        CHECK(info != nullptr && info->ASyncLoadCount == 0);
        CHECK(elapsed >= 25);
    }

    HandleTable_Terminate(table);
}

// 有効判定（待つ版）：メインスレッド以外では待てないので、読み込み中のハンドルは無効になる
static void TestHandleCheckFromOtherThread()
{
    std::printf("TestHandleCheckFromOtherThread\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);

    HandleInfo* result = HandleTable_Find(table, handle);       // nullptr 以外で初期化しておく
    std::thread other([&] { result = HandleTable_Check(table, handle); });
    other.join();
    CHECK(result == nullptr);

    CHECK(DecASyncLoadCount(handle) == 0);
    HandleTable_Terminate(table);
}

// 有効判定（待つ版）：ジョブ番号があり、カウントが 1 なら、ジョブをメインスレッドで今すぐ処理する
static void TestHandleCheckProcessesJobNow()
{
    std::printf("TestHandleCheckProcessesJobNow\n");
    HandleManager_SetMainThread();
    ResetCounters();
    LoaderBegin(1);
    HandleTable* table = InitGlobalTable(11, 8);

    // 通常ワーカーを塞いで、ジョブが自分では動かない状態にする
    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); });
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    // ローダーの手順：Inc → AddJob → ジョブ番号の設定
    std::atomic<int> ran(0);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    const int jobId = AsyncLoader_AddJob([&] { ran = 1; DecASyncLoadCount(handle); });
    CHECK(jobId >= 0);
    CHECK(SetASyncDataNumber(handle, jobId) == 0);

    HandleInfo* info = HandleTable_Check(table, handle);
    CHECK(info != nullptr);
    CHECK(ran.load() == 1);                                     // その場で処理された
    CHECK(info != nullptr && info->ASyncLoadCount == 0);

    // ジョブが存在しない場合は、処理に失敗して、読み込み中のままなので無効
    const int handle2 = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle2, 99999) == 0);
    CHECK(HandleTable_Check(table, handle2) == nullptr);
    CHECK(DecASyncLoadCount(handle2) == 0);

    gate = true;
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
    HandleTable_Terminate(table);
    LoaderEnd();
}

// 有効判定（待つ版）：待っている間にハンドルが消えたら無効
static void TestHandleCheckVanishedWhileWaiting()
{
    std::printf("TestHandleCheckVanishedWhileWaiting\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    CHECK(IncASyncLoadCount(handle, -1) == 0);

    // 完了と削除を、ロックを持ったまま一度に行う（待つ側には、途中の状態が見えない）
    std::thread worker([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        std::lock_guard<std::recursive_mutex> lock(table->CriticalSection);
        DecASyncLoadCount(handle);
        DecASyncLoadCount(handle);
        HandleTable_Sub(table, handle, 0, 0);
    });
    CHECK(HandleTable_Check(table, handle) == nullptr);
    worker.join();
    CHECK(g_termCalls == 1);

    HandleTable_Terminate(table);
}

// WaitASyncLoad / WaitHandleASyncLoad
static void TestWaitASyncLoad()
{
    std::printf("TestWaitASyncLoad\n");
    HandleManager_SetMainThread();
    ResetCounters();
    HandleTable* table = InitGlobalTable(11, 8);
    const int handle = HandleTable_Add(table, 0, -1);

    CHECK(WaitASyncLoad(-1) == -1);
    CHECK(WaitASyncLoad(HandleValue_Make(12, 0, 0)) == -1);              // 未初期化の種類
    CHECK(WaitASyncLoad(handle + 1) == -1);                              // 無効
    CHECK(WaitASyncLoad(handle) == 0);                                   // 完了済みなら、すぐ戻る
    CHECK(WaitHandleASyncLoad(handle) == 0);

    // メインスレッド以外からは -1
    int otherResult = 0;
    std::thread other([&] { otherResult = WaitASyncLoad(handle); });
    other.join();
    CHECK(otherResult == -1);

    // 読み込み中：別のスレッドが完了させるまで待つ
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    std::thread worker([handle] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        DecASyncLoadCount(handle);
    });
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    CHECK(WaitHandleASyncLoad(handle) == 0);
    const long long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    worker.join();
    CHECK(elapsed >= 25);
    CHECK(CheckHandleASyncLoad(handle) == 0);

    HandleTable_Terminate(table);
}

// 削除（SubBase）：未実行のジョブは取り消して、ジョブは動かさずに削除する
static void TestSubBaseCancelsQueuedJob()
{
    std::printf("TestSubBaseCancelsQueuedJob\n");
    HandleManager_SetMainThread();
    ResetCounters();
    LoaderBegin(1);
    HandleTable* table = InitGlobalTable(11, 8);

    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    AsyncLoader_AddJob([&] { started = 1; WaitGate(gate); });
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    std::atomic<int> ran(0);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    const int jobId = AsyncLoader_AddJob([&] { ran = 1; DecASyncLoadCount(handle); });
    CHECK(SetASyncDataNumber(handle, jobId) == 0);
    CHECK(GetASyncLoadNum() == 2);

    CHECK(HandleTable_Sub(table, handle, 0, 0) == 0);
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);
    CHECK(GetASyncLoadNum() == 1);                           // ジョブは取り消された

    gate = true;
    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
    CHECK(ran.load() == 0);

    HandleTable_Terminate(table);
    LoaderEnd();
}

// 削除（SubBase）：実行中のジョブは取り消せないので、完了を待ってから削除する
static void TestSubBaseWaitsRunningJob()
{
    std::printf("TestSubBaseWaitsRunningJob\n");
    HandleManager_SetMainThread();
    ResetCounters();
    LoaderBegin();
    HandleTable* table = InitGlobalTable(11, 8);

    std::atomic<bool> gate(false);
    std::atomic<int> started(0);
    std::atomic<int> finished(0);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    const int jobId = AsyncLoader_AddJob([&] {
        started = 1;
        WaitGate(gate);
        DecASyncLoadCount(handle);                              // 削除側が、ロックを手放していないと止まる
        finished = 1;
    });
    CHECK(SetASyncDataNumber(handle, jobId) == 0);
    CHECK(WaitFrames([&] { return started.load() == 1; }));

    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        gate = true;
    });
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    CHECK(HandleTable_Sub(table, handle, 0, 0) == 0);
    const long long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    opener.join();

    CHECK(elapsed >= 25);
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);

    CHECK(WaitFrames([&] { return finished.load() == 1 && GetASyncLoadNum() == 0; }));
    HandleTable_Terminate(table);
    LoaderEnd();
}

// 削除（SubBase）：ジョブ番号が無い（< 0）ときは、完了を待つ。ジョブが既に無い（-1）ときは、待たずに削除する
static void TestSubBaseNoJobNumber()
{
    std::printf("TestSubBaseNoJobNumber\n");
    HandleManager_SetMainThread();
    ResetCounters();
    LoaderBegin();
    HandleTable* table = InitGlobalTable(11, 8);

    // ジョブ番号が無い：別のスレッドが完了させるまで待つ
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    std::thread worker([handle] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        DecASyncLoadCount(handle);
    });
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    CHECK(HandleTable_Sub(table, handle, 0, 0) == 0);
    const long long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    worker.join();
    CHECK(elapsed >= 25);
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);

    // 存在しないジョブ番号：取り消し結果が -1 なので、待たずに削除に進む
    const int handle2 = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle2, 99999) == 0);
    CHECK(HandleTable_Sub(table, handle2, 0, 0) == 0);
    CHECK(HandleTable_Find(table, handle2) == nullptr);
    CHECK(g_termCalls == 2);

    HandleTable_Terminate(table);
    LoaderEnd();
}

// WaitHandleASyncLoadAll：全てのジョブが終わるまで待つ。待つ間に、ワーカーからの依頼と削除リクエストを処理する
static void TestWaitHandleASyncLoadAll()
{
    std::printf("TestWaitHandleASyncLoadAll\n");
    HandleManager_SetMainThread();
    ResetCounters();
    CHECK(WaitHandleASyncLoadAll() == 0);                       // ローダーが無くても、すぐ戻る

    LoaderBegin();
    HandleTable* table = InitGlobalTable(11, 8);
    const int pending = HandleTable_Add(table, 0, -1);
    CHECK(HandleTable_Sub(table, pending, 1, 0) == 0);          // 削除リクエストに積んでおく

    std::atomic<bool> gate(false);
    std::atomic<int> requested(0);
    for (int i = 0; i < 4; i++)
    {
        AsyncLoader_AddJob([&] {
            WaitGate(gate);
            AsyncLoader_AddMainThreadRequest([&] { requested++; return 0; });
        });
    }
    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        gate = true;
    });

    CHECK(WaitHandleASyncLoadAll() == 0);
    opener.join();

    CHECK(GetASyncLoadNum() == 0);
    CHECK(requested.load() == 4);
    CHECK(HandleTable_Find(table, pending) == nullptr);        // 削除リクエストも処理された
    CHECK(g_termCalls == 1);

    HandleTable_Terminate(table);
    LoaderEnd();
}

// 結合：ローダーの手順（Inc → AddJob → ジョブ番号の設定）で、作成から完了後の削除まで一通り通す
static void TestAsyncLoadEndToEnd()
{
    std::printf("TestAsyncLoadEndToEnd\n");
    HandleManager_SetMainThread();
    ResetCounters();
    ResetCallbackCounters();
    LoaderBegin();
    HandleTable* table = InitGlobalTable(11, 8);

    std::atomic<bool> gate(false);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    const int jobId = AsyncLoader_AddJob([&] {
        WaitGate(gate);
        HandleInfo* info = HandleTable_Find(table, handle);
        if (info != nullptr)
        {
            info->ASyncLoadResult = 77;
        }
        DecASyncLoadCount(handle);
    });
    CHECK(jobId >= 0);
    CHECK(SetASyncDataNumber(handle, jobId) == 0);

    // 読み込み中に、コールバックと完了後削除を登録する
    int data = 0;
    CHECK(CheckHandleASyncLoad(handle) == 1);
    CHECK(SetASyncLoadFinishCallback(handle, TestFinishCallback, &data) == 0);
    CHECK(SetASyncLoadFinishDeleteFlag(handle) == 0);
    CHECK(HandleTable_Find(table, handle) != nullptr);

    gate = true;
    CHECK(WaitFrames([&] { return g_callbackCalls.load() == 1 && GetASyncLoadNum() == 0; }));
    CHECK(g_callbackHandle.load() == handle);
    CHECK(g_callbackData.load() == &data);

    // 完了後に削除する指定により、削除リクエストに積まれている
    HandleInfo* info = HandleTable_Find(table, handle);
    CHECK(info != nullptr && info->DeleteRequestFlag == 1);
    CHECK(GetHandleASyncLoadResult(handle) == 77);
    CHECK(CheckHandleASyncLoad(handle) == 0);

    CHECK(DeleteRequestHandleDelete(0) == 0);
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);

    HandleTable_Terminate(table);
    LoaderEnd();
}

// ================================================================================================
// メッセージ処理関数の差し込みと、全部削除での依頼処理のテスト
// ================================================================================================

static std::atomic<int> g_messageCalls(0);
static std::atomic<int> g_messageResult(0);
static std::atomic<bool>* g_messageOpenGate = nullptr;     // これが指す門を、g_messageOpenAt 回目の呼び出しで開く
static int g_messageOpenAt = 0;

static int TestMessageFunction()
{
    const int n = ++g_messageCalls;
    if (g_messageOpenGate != nullptr && n >= g_messageOpenAt)
    {
        *g_messageOpenGate = true;
    }
    return g_messageResult.load();
}

static void ResetMessageFunctionState(int Result)
{
    g_messageCalls = 0;
    g_messageResult = Result;
    g_messageOpenGate = nullptr;
    g_messageOpenAt = 0;
}

// WaitHandleASyncLoadAll：メッセージ処理関数が 0 の間は待ち、負を返したら待つのをやめる
static void TestMessageFunctionInWaitAll()
{
    std::printf("TestMessageFunctionInWaitAll\n");
    HandleManager_SetMainThread();

    // 0 を返す間は、全て終わるまで待つ
    {
        LoaderBegin();
        std::atomic<bool> gate(false);
        for (int i = 0; i < 2; i++)
        {
            AsyncLoader_AddJob([&] { WaitGate(gate); });
        }
        ResetMessageFunctionState(0);
        g_messageOpenGate = &gate;
        g_messageOpenAt = 3;                                // 3 回目の呼び出しで、ジョブを終わらせる
        AsyncLoader_SetMessageFunction(TestMessageFunction);

        CHECK(WaitHandleASyncLoadAll() == 0);
        CHECK(g_messageCalls.load() >= 3);
        CHECK(GetASyncLoadNum() == 0);
        LoaderEnd();
    }

    // 負を返したら、ジョブが終わっていなくても、待つのをやめる
    {
        LoaderBegin();
        std::atomic<bool> gate(false);
        for (int i = 0; i < 2; i++)
        {
            AsyncLoader_AddJob([&] { WaitGate(gate); });
        }
        ResetMessageFunctionState(-1);
        AsyncLoader_SetMessageFunction(TestMessageFunction);

        CHECK(WaitHandleASyncLoadAll() == 0);
        CHECK(g_messageCalls.load() == 1);
        CHECK(GetASyncLoadNum() == 2);

        // 関数を解除すれば、普通に待てる
        AsyncLoader_SetMessageFunction(nullptr);
        gate = true;
        CHECK(WaitHandleASyncLoadAll() == 0);
        CHECK(GetASyncLoadNum() == 0);
        CHECK(g_messageCalls.load() == 1);
        LoaderEnd();
    }
}

// MainThreadProcessJob：未実行のジョブの待ちの間、メッセージ処理関数を呼ぶ。0 以外を返したら、待つのをやめる
static void TestMessageFunctionInProcessJob()
{
    std::printf("TestMessageFunctionInProcessJob\n");
    HandleManager_SetMainThread();

    // 0 を返す間は、ジョブが終わるまで待つ
    {
        LoaderBegin(1);
        std::atomic<bool> blockerGate(false);
        std::atomic<int> started(0);
        AsyncLoader_AddJob([&] { started = 1; WaitGate(blockerGate); });         // 通常ワーカーを塞ぐ
        CHECK(WaitFrames([&] { return started.load() == 1; }));

        std::atomic<bool> gate(false);
        std::atomic<int> done(0);
        const int id = AsyncLoader_AddJob([&] { WaitGate(gate); done = 1; });
        ResetMessageFunctionState(0);
        g_messageOpenGate = &gate;
        g_messageOpenAt = 3;
        AsyncLoader_SetMessageFunction(TestMessageFunction);

        CHECK(AsyncLoader_MainThreadProcessJob(id) == 0);
        CHECK(g_messageCalls.load() >= 3);
        CHECK(done.load() == 1);

        AsyncLoader_SetMessageFunction(nullptr);
        blockerGate = true;
        CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
        LoaderEnd();
    }

    // 負を返したら、ジョブが終わっていなくても、0 を返して戻る（ジョブは動き続ける）
    {
        LoaderBegin(1);
        std::atomic<bool> blockerGate(false);
        std::atomic<int> started(0);
        AsyncLoader_AddJob([&] { started = 1; WaitGate(blockerGate); });
        CHECK(WaitFrames([&] { return started.load() == 1; }));

        std::atomic<bool> gate(false);
        std::atomic<int> done(0);
        const int id = AsyncLoader_AddJob([&] { WaitGate(gate); done = 1; });
        ResetMessageFunctionState(-1);
        AsyncLoader_SetMessageFunction(TestMessageFunction);

        CHECK(AsyncLoader_MainThreadProcessJob(id) == 0);
        CHECK(g_messageCalls.load() >= 1);
        CHECK(done.load() == 0);                            // まだ終わっていない

        AsyncLoader_SetMessageFunction(nullptr);
        gate = true;
        blockerGate = true;
        CHECK(WaitFrames([&] { return done.load() == 1 && GetASyncLoadNum() == 0; }));
        LoaderEnd();
    }
}

// 関数は Terminate で解除される。未登録のときは、0 を返して何もしない
static void TestMessageFunctionReset()
{
    std::printf("TestMessageFunctionReset\n");
    ResetMessageFunctionState(-1);
    CHECK(AsyncLoader_ProcessMessage() == 0);               // 未登録（未初期化）
    CHECK(g_messageCalls.load() == 0);

    LoaderBegin();
    CHECK(AsyncLoader_ProcessMessage() == 0);               // 未登録
    AsyncLoader_SetMessageFunction(TestMessageFunction);
    CHECK(AsyncLoader_ProcessMessage() == -1);              // 登録した関数の戻り値が返る
    CHECK(g_messageCalls.load() == 1);
    LoaderEnd();

    CHECK(AsyncLoader_ProcessMessage() == 0);               // Terminate で解除されている
    CHECK(g_messageCalls.load() == 1);
}

// DeleteRequestHandleDelete(全部削除)：ワーカーがメインスレッドへ依頼を出していても、止まらずに削除できる
static void TestDeleteRequestHandleDeleteAllProcessesRequests()
{
    std::printf("TestDeleteRequestHandleDeleteAllProcessesRequests\n");
    HandleManager_SetMainThread();
    ResetCounters();
    LoaderBegin();
    HandleTable* table = InitGlobalTable(11, 8);

    std::atomic<int> gotResult(-1);
    const int handle = HandleTable_Add(table, 0, -1);
    CHECK(IncASyncLoadCount(handle, -1) == 0);
    const int jobId = AsyncLoader_AddJob([&] {
        gotResult = AsyncLoader_AddMainThreadRequest([] { return 5; });
        DecASyncLoadCount(handle);
    });
    CHECK(SetASyncDataNumber(handle, jobId) == 0);
    CHECK(HandleTable_Sub(table, handle, 1, 0) == 0);       // 削除リクエストに積む（読み込み中なので、まだ削除されない）

    // 依頼を処理しないと、ジョブが終わらず、ここで止まってしまう
    CHECK(DeleteRequestHandleDelete(1) == 0);
    CHECK(gotResult.load() == 5);
    CHECK(HandleTable_Find(table, handle) == nullptr);
    CHECK(g_termCalls == 1);

    CHECK(WaitFrames([&] { return GetASyncLoadNum() == 0; }));
    HandleTable_Terminate(table);
    LoaderEnd();
}

// ================================================================================================
// 乱数と時間のテスト
// ================================================================================================

// 同じ初期値からは、同じ列が出る。初期値が違えば、列も違う
static void TestRandSameSeed()
{
    std::printf("TestRandSameSeed\n");
    int first[16];
    CHECK(SRand(1234) == 0);
    for (int i = 0; i < 16; i++) first[i] = GetRand(1000);

    SRand(1234);
    bool same = true;
    for (int i = 0; i < 16; i++)
    {
        if (GetRand(1000) != first[i]) same = false;
    }
    CHECK(same);

    SRand(4321);
    bool different = false;
    for (int i = 0; i < 16; i++)
    {
        if (GetRand(1000) != first[i]) different = true;
    }
    CHECK(different);
}

// 値は 0 〜 RandMax に収まり、両端も出る
static void TestRandRange()
{
    std::printf("TestRandRange\n");
    SRand(1);
    bool hitMin = false;
    bool hitMax = false;
    bool outOfRange = false;
    for (int i = 0; i < 20000; i++)
    {
        const int value = GetRand(9);
        if (value < 0 || value > 9) outOfRange = true;
        if (value == 0) hitMin = true;
        if (value == 9) hitMax = true;
    }
    CHECK(!outOfRange);
    CHECK(hitMin);
    CHECK(hitMax);

    // RandMax が 0 のときは、常に 0
    bool allZero = true;
    for (int i = 0; i < 100; i++)
    {
        if (GetRand(0) != 0) allZero = false;
    }
    CHECK(allZero);

    // 大きな値でも範囲に収まる
    bool bigOutOfRange = false;
    for (int i = 0; i < 1000; i++)
    {
        const int value = GetRand(0x7ffffffe);
        if (value < 0) bigOutOfRange = true;
    }
    CHECK(!bigOutOfRange);
}

// GetNowCount は進み、ミリ秒の単位になっている
static void TestNowCount()
{
    std::printf("TestNowCount\n");
    const int before = GetNowCount();
    CHECK(before >= 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const int after = GetNowCount();
    CHECK(after >= 0);

    // 一周する場合があるので、31 ビットに収めて差を取る
    const int elapsed = (after - before) & 0x7fffffff;
    CHECK(elapsed >= 45);
    CHECK(elapsed < 1000);
}

// GetNowHiPerformanceCount は戻らず、マイクロ秒の単位になっている
static void TestNowHiPerformanceCount()
{
    std::printf("TestNowHiPerformanceCount\n");
    long long previous = GetNowHiPerformanceCount();
    bool wentBack = false;
    for (int i = 0; i < 1000; i++)
    {
        const long long now = GetNowHiPerformanceCount();
        if (now < previous) wentBack = true;
        previous = now;
    }
    CHECK(!wentBack);

    const long long before = GetNowHiPerformanceCount();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const long long elapsed = GetNowHiPerformanceCount() - before;
    CHECK(elapsed >= 18000);
    CHECK(elapsed < 1000000);
}

// GetDateTime は、妥当な範囲の値を返す
static void TestGetDateTime()
{
    std::printf("TestGetDateTime\n");
    DATEDATA date = {};
    CHECK(GetDateTime(&date) == 0);
    CHECK(date.Year >= 2020 && date.Year <= 2200);
    CHECK(date.Mon >= 1 && date.Mon <= 12);
    CHECK(date.Day >= 1 && date.Day <= 31);
    CHECK(date.Hour >= 0 && date.Hour <= 23);
    CHECK(date.Min >= 0 && date.Min <= 59);
    CHECK(date.Sec >= 0 && date.Sec <= 60);     // うるう秒で 60 になることがある

    CHECK(GetDateTime(nullptr) == -1);
}

// ================================================================================================
// 文字コード（system/charcode）
// 日本語の文字列は、ソースの文字コードに左右されないよう、バイト列で書く
//   あ = UTF-8: E3 81 82 / Shift-JIS: 82 A0 / UTF-16LE: 42 30
// ================================================================================================

// バイト列が一致しているか
static bool BytesEqual(const void* actual, const void* expected, size_t bytes)
{
    return std::memcmp(actual, expected, bytes) == 0;
}

static void TestGetCharBytes()
{
    std::printf("TestGetCharBytes\n");

    // ASCII は、どの形式でも 1
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF8, "A") == 1);
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_SHIFTJIS, "A") == 1);

    // Shift-JIS
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_SHIFTJIS, "\x82\xA0") == 2);

    // UTF-8（2、3、4 バイト）
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF8, "\xC3\xA9") == 2);
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF8, "\xE3\x81\x82") == 3);
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF8, "\xF0\x9F\x98\x80") == 4);

    // UTF-16LE（ふつうの文字と、サロゲートペア）
    const unsigned char a16[] = { 0x41, 0x00 };
    const unsigned char pair16[] = { 0x3D, 0xD8, 0x00, 0xDE };     // U+1F600
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF16LE, a16) == 2);
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF16LE, pair16) == 4);

    // UTF-32LE
    const unsigned char a32[] = { 0x41, 0x00, 0x00, 0x00 };
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF32LE, a32) == 4);

    // 対応していない形式と NULL
    CHECK(GetCharBytes(1, "A") == -1);
    CHECK(GetCharBytes(DX_CHARCODEFORMAT_UTF8, nullptr) == -1);
}

static void TestUseCharCodeFormat()
{
    std::printf("TestUseCharCodeFormat\n");

    // 既定値
    CHECK(GetUseCharCodeFormat() == DX_CHARCODEFORMAT_UTF8);
    CHECK(Get_wchar_t_CharCodeFormat() ==
        (sizeof(wchar_t) > 2 ? DX_CHARCODEFORMAT_UTF32LE : DX_CHARCODEFORMAT_UTF16LE));

    // 設定すると、取得できる値が変わる。wchar_t の形式は変わらない
    const int wcharFormat = Get_wchar_t_CharCodeFormat();
    CHECK(SetUseCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS) == 0);
    CHECK(GetUseCharCodeFormat() == DX_CHARCODEFORMAT_SHIFTJIS);
    CHECK(Get_wchar_t_CharCodeFormat() == wcharFormat);

    // 元に戻す
    CHECK(SetUseCharCodeFormat(DX_CHARCODEFORMAT_UTF8) == 0);
    CHECK(GetUseCharCodeFormat() == DX_CHARCODEFORMAT_UTF8);
}

static void TestConvertStringCharCodeFormat()
{
    std::printf("TestConvertStringCharCodeFormat\n");

    unsigned char buf[64] = {};

    // UTF-8 -> UTF-16LE（戻り値は、ヌル文字 2 バイトを含む）
    std::memset(buf, 0xCC, sizeof(buf));
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "\xE3\x81\x82", DX_CHARCODEFORMAT_UTF16LE, buf) == 4);
    const unsigned char expectA16[] = { 0x42, 0x30, 0x00, 0x00 };
    CHECK(BytesEqual(buf, expectA16, 4));

    // UTF-8 -> UTF-16LE -> UTF-8 で元に戻る（サロゲートペアを含む）
    const char original[] = "A\xE3\x81\x82\xF0\x9F\x98\x80";
    unsigned char utf16[64] = {};
    char back[64] = {};
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, original, DX_CHARCODEFORMAT_UTF16LE, utf16) == 10);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE, utf16, DX_CHARCODEFORMAT_UTF8, back) == (int)sizeof(original));
    CHECK(std::strcmp(back, original) == 0);

    // Shift-JIS <-> UTF-8
    const char sjis[] = "\x82\xA0\x82\xA2";
    const char utf8[] = "\xE3\x81\x82\xE3\x81\x84";
    char out[64] = {};
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_SHIFTJIS, sjis, DX_CHARCODEFORMAT_UTF8, out) == 7);
    CHECK(std::strcmp(out, utf8) == 0);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, utf8, DX_CHARCODEFORMAT_SHIFTJIS, out) == 5);
    CHECK(std::strcmp(out, sjis) == 0);

    // 同じ形式どうしは、そのままコピー（戻り値はヌル文字を含む）
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "abc", DX_CHARCODEFORMAT_UTF8, out) == 4);
    CHECK(std::strcmp(out, "abc") == 0);
    const unsigned char ab16[] = { 'a', 0, 'b', 0, 0, 0 };
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF16LE, ab16, DX_CHARCODEFORMAT_UTF16LE, buf) == 6);
    CHECK(BytesEqual(buf, ab16, 6));

    // 空文字列は、ヌル文字の分だけ
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "", DX_CHARCODEFORMAT_UTF8, out) == 1);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "", DX_CHARCODEFORMAT_UTF16LE, buf) == 2);

    // Dest が NULL なら、サイズだけを返す
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "\xE3\x81\x82", DX_CHARCODEFORMAT_UTF16LE, nullptr) == 4);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "\xE3\x81\x82", DX_CHARCODEFORMAT_UTF8, nullptr) == 4);

    // 対応していない形式は -1
    CHECK(ConvertStringCharCodeFormat(1, "A", DX_CHARCODEFORMAT_UTF8, out) == -1);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "A", 1, out) == -1);

    // 変換できない文字は '?' になり、途中で止まらない
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "\xE3\x81\x82\xF0\x9F\x98\x80X", DX_CHARCODEFORMAT_SHIFTJIS, out) == 5);
    const char expectQ[] = "\x82\xA0?X";
    CHECK(std::strcmp(out, expectQ) == 0);
    CHECK(ConvertStringCharCodeFormat(DX_CHARCODEFORMAT_UTF8, "A\xC3\xA9" "B", DX_CHARCODEFORMAT_ASCII, out) == 4);
    CHECK(std::strcmp(out, "A?B") == 0);
}

static void TestConvStringBuffer()
{
    std::printf("TestConvStringBuffer\n");

    char out[64] = {};
    unsigned char buf[64] = {};

    // バッファが足りないときは、文字の途中で切れないように詰めて、ヌル文字を付ける
    std::memset(out, 0xCC, sizeof(out));
    CHECK(ConvString("\xE3\x81\x82\xE3\x81\x84", -1, DX_CHARCODEFORMAT_UTF8, out, 5, DX_CHARCODEFORMAT_UTF8) == 4);
    CHECK(BytesEqual(out, "\xE3\x81\x82\x00", 4));

    // 形式が違う場合も同じ
    std::memset(buf, 0xCC, sizeof(buf));
    CHECK(ConvString("AB", -1, DX_CHARCODEFORMAT_UTF8, (char*)buf, 5, DX_CHARCODEFORMAT_UTF16LE) == 4);
    const unsigned char expectA[] = { 0x41, 0x00, 0x00, 0x00 };
    CHECK(BytesEqual(buf, expectA, 4));

    // サロゲートペアの途中では切らない
    CHECK(ConvString("\xF0\x9F\x98\x80", -1, DX_CHARCODEFORMAT_UTF8, (char*)buf, 4, DX_CHARCODEFORMAT_UTF16LE) == 2);
    CHECK(buf[0] == 0 && buf[1] == 0);

    // ヌル文字も入らないバッファは 0
    CHECK(ConvString("A", -1, DX_CHARCODEFORMAT_UTF8, (char*)buf, 1, DX_CHARCODEFORMAT_UTF16LE) == 0);

    // SrcStrLength で、変換する長さを決められる
    CHECK(ConvString("ABCD", 2, DX_CHARCODEFORMAT_UTF8, (char*)buf, BUFFERBYTES_CANCEL, DX_CHARCODEFORMAT_UTF16LE) == 6);
}

// ================================================================================================
// ログ（system/log）
// 出力は、カレントディレクトリの log_test*.txt に書いて読み戻す。終わったら消す
// ================================================================================================
static const char* const kLogFile = "log_test.txt";
static const char* const kLogDir = "log_test_dir";
static const std::string kBom = "\xEF\xBB\xBF";

static bool FileExists(const std::string& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    return file.is_open();
}

static std::string ReadAll(const std::string& path)
{
    std::ifstream file(path.c_str(), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

static bool EndsWith(const std::string& text, const std::string& tail)
{
    return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

// ログの状態を、初期状態に戻す（ファイルは消し、タイムスタンプはなしにする）
static void ResetLog()
{
    LogFileTerminate();
    SetOutApplicationLogValidFlag(1);
    SetOutApplicationSystemLogValidFlag(1);
    SetUseDateNameLogFile(0);
    SetApplicationLogSaveDirectory("");
    SetApplicationLogFileName(kLogFile);
    SetUseTimeStampFlag(0);
    std::remove(kLogFile);
}

// テストの後始末（設定を既定値に戻し、ファイルを消す）
static void CleanupLog()
{
    LogFileTerminate();
    SetOutApplicationLogValidFlag(1);
    SetOutApplicationSystemLogValidFlag(1);
    SetUseDateNameLogFile(0);
    SetApplicationLogSaveDirectory("");
    SetApplicationLogFileName("");
    SetUseTimeStampFlag(1);
    std::remove(kLogFile);
}

static void TestLogReturnValues()
{
    std::printf("TestLogReturnValues\n");
    ResetLog();

    CHECK(LogFileAdd("a\n") == 0);
    CHECK(LogFileFmtAdd("%d", 1) == 0);
    CHECK(ReadAll(kLogFile) == kBom + "a\r\n1\r\n");

    // NULL は -1
    CHECK(LogFileAdd(nullptr) == -1);
    CHECK(LogFileAddWithStrLen(nullptr, 1) == -1);
    CHECK(LogFileFmtAdd(nullptr) == -1);
    CHECK(AppLogAdd(nullptr) == -1);

    CleanupLog();
}

static void TestLogFileCreate()
{
    std::printf("TestLogFileCreate\n");
    ResetLog();

    // 最初の書き込みまでは、ファイルがない
    CHECK(!FileExists(kLogFile));

    // 最初の書き込みで作られ、先頭が BOM
    CHECK(LogFileAdd("one\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "one\r\n");

    // 追記される
    CHECK(LogFileAdd("two\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "one\r\ntwo\r\n");

    // 終了して再び書くと、ファイルが作り直される
    CHECK(LogFileTerminate() == 0);
    CHECK(LogFileAdd("three\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "three\r\n");

    CleanupLog();
}

static void TestLogTimeStampAndTab()
{
    std::printf("TestLogTimeStampAndTab\n");
    ResetLog();

    // タイムスタンプ（行頭に「数字:」）
    SetUseTimeStampFlag(1);
    CHECK(LogFileAdd("x\n") == 0);
    std::string text = ReadAll(kLogFile);
    const size_t colon = text.find(':');
    CHECK(colon != std::string::npos && colon > 3);
    bool allDigits = colon != std::string::npos && colon > 3;
    for (size_t i = 3; allDigits && i < colon; i++)
    {
        allDigits = text[i] >= '0' && text[i] <= '9';
    }
    CHECK(allDigits);
    CHECK(EndsWith(text, ":x\r\n"));

    // 付けない設定
    CHECK(SetUseTimeStampFlag(0) == 0);
    CHECK(LogFileAdd("y\n") == 0);
    CHECK(EndsWith(ReadAll(kLogFile), ":x\r\ny\r\n"));

    // タブ（0 より下には減らない）
    ResetLog();
    LogFileAdd("a\n");              // 最初の書き込みでタブの数は 0 になるので、先に書いておく
    CHECK(LogFileTabAdd() == 0);
    CHECK(LogFileTabAdd() == 0);
    LogFileAdd("b\n");
    CHECK(LogFileTabSub() == 0);
    LogFileAdd("c\n");
    LogFileTabSub();
    LogFileTabSub();                // 0 の状態から減らしても、0 のまま
    LogFileAdd("d\n");
    CHECK(ReadAll(kLogFile) == kBom + "a\r\n\t\tb\r\n\tc\r\nd\r\n");

    CleanupLog();
}

static void TestLogNewline()
{
    std::printf("TestLogNewline\n");
    ResetLog();

    // \n は \r\n になる。元から \r\n ならそのまま
    LogFileAdd("a\nb\r\nc\n");
    CHECK(ReadAll(kLogFile) == kBom + "a\r\nb\r\nc\r\n");

    // 改行なしで終わった出力の続きには、タブを付けない
    ResetLog();
    LogFileAdd("x\n");
    LogFileTabAdd();
    LogFileAdd("p");
    LogFileAdd("q\n");
    LogFileAdd("r\n");
    CHECK(ReadAll(kLogFile) == kBom + "x\r\n\tpq\r\n\tr\r\n");

    CleanupLog();
}

static void TestLogStrLen()
{
    std::printf("TestLogStrLen\n");
    ResetLog();

    // 指定した長さぶんだけ書く
    CHECK(LogFileAddWithStrLen("abcdef\n", 3) == 0);
    CHECK(LogFileAdd("\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "abc\r\n");

    // 実際の文字列より長い長さを渡しても、文字列の終わりまで
    CHECK(LogFileAddWithStrLen("ab\n", 100) == 0);
    CHECK(ReadAll(kLogFile) == kBom + "abc\r\nab\r\n");

    CleanupLog();
}

static void TestLogFormat()
{
    std::printf("TestLogFormat\n");
    ResetLog();

    // 書式を展開し、末尾に改行が付く
    CHECK(LogFileFmtAdd("%s=%d", "v", 42) == 0);

    // 長い文字列でも切れない
    const std::string longText(3000, 'x');
    CHECK(LogFileFmtAdd("%s", longText.c_str()) == 0);

    // AppLogAdd は、書式付きで書く（改行は付かず、戻り値は -1）
    CHECK(AppLogAdd("n=%d\n", 7) == -1);
    CHECK(AppLogAdd("m=%d", 8) == -1);
    CHECK(LogFileAdd("\n") == 0);

    CHECK(ReadAll(kLogFile) == kBom + "v=42\r\n" + longText + "\r\n" + "n=7\r\nm=8\r\n");

    CleanupLog();
}

static void TestLogFlags()
{
    std::printf("TestLogFlags\n");

    // ログ出力をしない設定では、ファイルを作らない
    ResetLog();
    CHECK(SetOutApplicationLogValidFlag(0) == 0);
    CHECK(LogFileAdd("a\n") == 0);
    CHECK(!FileExists(kLogFile));
    CHECK(SetOutApplicationLogValidFlag(1) == 0);

    // ライブラリ内部のログだけが出なくなる
    ResetLog();
    CHECK(SetOutApplicationSystemLogValidFlag(0) == 0);
    CHECK(LogFileAdd_Internal(1, "sys\n") == 0);
    CHECK(!FileExists(kLogFile));
    CHECK(LogFileAdd("app\n") == 0);
    CHECK(LogFileAdd_Internal(0, "app2\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "app\r\napp2\r\n");
    CHECK(SetOutApplicationSystemLogValidFlag(1) == 0);
    CHECK(LogFileAdd_Internal(1, "sys\n") == 0);
    CHECK(ReadAll(kLogFile) == kBom + "app\r\napp2\r\nsys\r\n");

    CleanupLog();
}

// Log年_月_日_時_分_秒.txt の名前を作る
static std::string MakeDateLogName(const DATEDATA& date)
{
    char name[128];
    std::snprintf(name, sizeof(name), "Log%d_%d_%d_%d_%d_%d.txt", date.Year, date.Mon, date.Day, date.Hour, date.Min, date.Sec);
    return name;
}

static void TestLogFileNames()
{
    std::printf("TestLogFileNames\n");

    // 日付つきのファイル名（書き込みの前後の時刻で作った名前の、どちらかになる）
    ResetLog();
    SetApplicationLogFileName("");
    CHECK(SetUseDateNameLogFile(1) == 0);
    DATEDATA before;
    DATEDATA after;
    GetDateTime(&before);
    CHECK(LogFileAdd("a\n") == 0);
    GetDateTime(&after);
    const std::string nameBefore = MakeDateLogName(before);
    const std::string nameAfter = MakeDateLogName(after);
    CHECK(FileExists(nameBefore) || FileExists(nameAfter));
    if (FileExists(nameBefore)) CHECK(ReadAll(nameBefore) == kBom + "a\r\n");
    else if (FileExists(nameAfter)) CHECK(ReadAll(nameAfter) == kBom + "a\r\n");
    std::remove(nameBefore.c_str());
    std::remove(nameAfter.c_str());

    // 名前を指定する（ユーザー指定は、日付つきより優先される）
    ResetLog();
    SetUseDateNameLogFile(1);
    CHECK(SetApplicationLogFileName("log_test_b.txt") == 0);
    CHECK(LogFileAdd("b\n") == 0);
    CHECK(ReadAll("log_test_b.txt") == kBom + "b\r\n");
    std::remove("log_test_b.txt");

    // 長さ指定版
    ResetLog();
    CHECK(SetApplicationLogFileNameWithStrLen("log_test_c.txtZZZ", 14) == 0);
    CHECK(LogFileAdd("c\n") == 0);
    CHECK(ReadAll("log_test_c.txt") == kBom + "c\r\n");
    std::remove("log_test_c.txt");

    // NULL は -1
    CHECK(SetApplicationLogFileName(nullptr) == -1);
    CHECK(SetApplicationLogFileNameWithStrLen(nullptr, 3) == -1);

    CleanupLog();
}

static void TestLogSaveDirectory()
{
    std::printf("TestLogSaveDirectory\n");

#ifdef _WIN32
    _mkdir(kLogDir);
#else
    mkdir(kLogDir, 0755);
#endif
    const std::string path = std::string(kLogDir) + "/" + kLogFile;

    // 保存先を変える
    ResetLog();
    CHECK(SetApplicationLogSaveDirectory(kLogDir) == 0);
    CHECK(LogFileAdd("a\n") == 0);
    CHECK(ReadAll(path) == kBom + "a\r\n");
    CHECK(!FileExists(kLogFile));

    // 末尾に区切りがあっても同じ（ファイルは作り直される）
    ResetLog();
    CHECK(SetApplicationLogSaveDirectory((std::string(kLogDir) + "/").c_str()) == 0);
    CHECK(LogFileAdd("b\n") == 0);
    CHECK(ReadAll(path) == kBom + "b\r\n");

    // NULL は -1
    CHECK(SetApplicationLogSaveDirectory(nullptr) == -1);

    CleanupLog();
    std::remove(path.c_str());
#ifdef _WIN32
    _rmdir(kLogDir);
#else
    rmdir(kLogDir);
#endif
}

static void TestLogThreads()
{
    std::printf("TestLogThreads\n");
    ResetLog();

    // 複数スレッドから同時に書いても、1行ずつ壊れずに入る
    const int threadCount = 4;
    const int lineCount = 200;
    std::vector<std::thread> threads;
    for (int t = 0; t < threadCount; t++)
    {
        threads.emplace_back([t, lineCount]() {
            for (int i = 0; i < lineCount; i++)
            {
                LogFileFmtAdd("thread %d line %d", t, i);
            }
        });
    }
    for (std::thread& thread : threads)
    {
        thread.join();
    }

    const std::string text = ReadAll(kLogFile);
    CHECK(text.compare(0, 3, kBom) == 0);

    std::vector<int> seen(threadCount * lineCount, 0);
    int lines = 0;
    int broken = 0;
    size_t pos = 3;
    while (pos < text.size())
    {
        const size_t end = text.find("\r\n", pos);
        if (end == std::string::npos)
        {
            broken++;
            break;
        }
        const std::string line = text.substr(pos, end - pos);
        int t = -1;
        int i = -1;
        char tail = 0;
        if (std::sscanf(line.c_str(), "thread %d line %d%c", &t, &i, &tail) == 2 &&
            t >= 0 && t < threadCount && i >= 0 && i < lineCount)
        {
            seen[t * lineCount + i]++;
        }
        else
        {
            broken++;
        }
        lines++;
        pos = end + 2;
    }
    CHECK(lines == threadCount * lineCount);
    CHECK(broken == 0);
    bool allOnce = true;
    for (int count : seen)
    {
        allOnce = allOnce && count == 1;
    }
    CHECK(allOnce);

    CleanupLog();
}

// ================================================================================================
// 入力（キーボード・マウス）。GLFW の代わりに、偽のバックエンドを使う
// ================================================================================================
static int g_fakeKeys[256];
static int g_fakeButtons = 0;
static int g_fakeX = 0, g_fakeY = 0;
static int g_fakeInClient = 1;
static int g_fakeVisible = -1;

static int  FakeGetKeyState(int Dik) { return g_fakeKeys[Dik]; }
static int  FakeGetMouseButtons(void) { return g_fakeButtons; }
static void FakeGetCursorPos(int* X, int* Y) { *X = g_fakeX; *Y = g_fakeY; }
static void FakeSetCursorPos(int X, int Y) { g_fakeX = X; g_fakeY = Y; }
static void FakeSetCursorVisible(int V) { g_fakeVisible = V; }
static int  FakeIsMouseInClient(void) { return g_fakeInClient; }

static void InputTestBegin()
{
    std::memset(g_fakeKeys, 0, sizeof(g_fakeKeys));
    g_fakeButtons = 0; g_fakeX = 0; g_fakeY = 0; g_fakeInClient = 1; g_fakeVisible = -1;
    InputBackend b;
    b.GetKeyState = FakeGetKeyState;
    b.GetMouseButtons = FakeGetMouseButtons;
    b.GetCursorPos = FakeGetCursorPos;
    b.SetCursorPos = FakeSetCursorPos;
    b.SetCursorVisible = FakeSetCursorVisible;
    b.IsMouseInClient = FakeIsMouseInClient;
    Input_SetBackend(&b);
    Input_Reset();
}

static void InputTestEnd()
{
    Input_SetBackend(nullptr);
    Input_Reset();
}

static void TestInputKeyboard()
{
    std::printf("TestInputKeyboard\n");
    InputTestBegin();

    CHECK(CheckHitKey(KEY_INPUT_A) == 0);
    g_fakeKeys[KEY_INPUT_A] = 1;
    g_fakeKeys[KEY_INPUT_RCONTROL] = 1;     // 0x9D（拡張キー）
    CHECK(CheckHitKey(KEY_INPUT_A) == 1);
    CHECK(CheckHitKey(KEY_INPUT_RCONTROL) == 1);
    CHECK(CheckHitKey(KEY_INPUT_B) == 0);
    CHECK(CheckHitKey(-1) == 0);            // 範囲外
    CHECK(CheckHitKey(256) == 0);

    char state[256];
    std::memset(state, 7, sizeof(state));
    CHECK(GetHitKeyStateAll(state) == 0);
    CHECK(state[KEY_INPUT_A] == 1);
    CHECK(state[KEY_INPUT_RCONTROL] == 1);
    CHECK(state[KEY_INPUT_B] == 0);
    CHECK(state[0] == 0 && state[255] == 0);
    CHECK(GetHitKeyStateAll(nullptr) == -1);

    // バックエンドがないときは、すべて「押されていない」
    Input_SetBackend(nullptr);
    CHECK(CheckHitKey(KEY_INPUT_A) == 0);
    CHECK(CheckHitKeyAll() == 0);
    CHECK(GetHitKeyStateAll(state) == 0 && state[KEY_INPUT_A] == 0);

    InputTestEnd();
}

static void TestInputCheckHitKeyAll()
{
    std::printf("TestInputCheckHitKeyAll\n");
    InputTestBegin();

    CHECK(CheckHitKeyAll() == 0);
    CHECK(CheckHitKeyAll(DX_CHECKINPUT_KEY) == 0);

    // 最も小さいキーコードが返る
    g_fakeKeys[KEY_INPUT_Z] = 1;            // 0x2C
    g_fakeKeys[KEY_INPUT_A] = 1;            // 0x1E
    CHECK(CheckHitKeyAll() == KEY_INPUT_A);

    // 漢字・CapsLock・カナは数えない
    std::memset(g_fakeKeys, 0, sizeof(g_fakeKeys));
    g_fakeKeys[KEY_INPUT_KANJI] = 1;
    g_fakeKeys[KEY_INPUT_CAPSLOCK] = 1;
    g_fakeKeys[KEY_INPUT_KANA] = 1;
    CHECK(CheckHitKeyAll() == 0);
    CHECK(CheckHitKey(KEY_INPUT_KANJI) == 1);   // CheckHitKey のほうは普通に1

    // マウス：-1 が返る。ウィンドウ外・種類の指定で外れると 0
    std::memset(g_fakeKeys, 0, sizeof(g_fakeKeys));
    g_fakeButtons = MOUSE_INPUT_LEFT;
    CHECK(CheckHitKeyAll() == -1);
    CHECK(CheckHitKeyAll(DX_CHECKINPUT_MOUSE) == -1);
    CHECK(CheckHitKeyAll(DX_CHECKINPUT_KEY) == 0);
    g_fakeInClient = 0;
    CHECK(CheckHitKeyAll() == 0);
    g_fakeInClient = 1;

    // キーとマウスが両方あれば、キーのコードが先
    g_fakeKeys[KEY_INPUT_SPACE] = 1;
    CHECK(CheckHitKeyAll() == KEY_INPUT_SPACE);
    CHECK(CheckHitKeyAll(DX_CHECKINPUT_MOUSE) == -1);

    // 括弧の修正の確認（DX_CHECKINPUT_ALL は 7）
    CHECK(DX_CHECKINPUT_ALL == 7);

    InputTestEnd();
}

static void TestInputMouseBasics()
{
    std::printf("TestInputMouseBasics\n");
    InputTestBegin();

    int x = -1, y = -1;
    g_fakeX = 12; g_fakeY = 34;
    CHECK(GetMousePoint(&x, &y) == 0);
    CHECK(x == 12 && y == 34);
    CHECK(GetMousePoint(&x, nullptr) == 0);     // NULL を渡しても落ちない
    CHECK(GetMousePoint(nullptr, &y) == 0);
    CHECK(SetMousePoint(100, 200) == 0);
    GetMousePoint(&x, &y);
    CHECK(x == 100 && y == 200);

    CHECK(GetMouseInput() == 0);
    g_fakeButtons = MOUSE_INPUT_LEFT | MOUSE_INPUT_MIDDLE | MOUSE_INPUT_5;
    CHECK(GetMouseInput() == (MOUSE_INPUT_LEFT | MOUSE_INPUT_MIDDLE | MOUSE_INPUT_5));

    CHECK(SetMouseDispFlag(0) == 0);
    CHECK(g_fakeVisible == 0);
    CHECK(SetMouseDispFlag(-1) == 0);           // -1：変更せず現状を反映
    CHECK(g_fakeVisible == 0);
    CHECK(SetMouseDispFlag(1) == 0);
    CHECK(g_fakeVisible == 1);

    // バックエンドがないとき
    Input_SetBackend(nullptr);
    CHECK(GetMousePoint(&x, &y) == 0 && x == 0 && y == 0);
    CHECK(GetMouseInput() == 0);
    CHECK(SetMousePoint(1, 2) == 0);
    CHECK(SetMouseDispFlag(0) == 0);

    InputTestEnd();
}

static void TestInputMouseLog()
{
    std::printf("TestInputMouseLog\n");
    InputTestBegin();
    int b, cx, cy, t;

    // 空
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // 押す→離す（ボタンの現在の状態は離されたまま。押した時点の履歴が、先に取り出せる）
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 1, 10, 20);
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 0, 11, 21);
    g_fakeButtons = 0;
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t, 0) == 0);     // 削除しない
    CHECK(b == MOUSE_INPUT_LEFT && cx == 10 && cy == 20 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);        // 同じ値が取れる。今度は削除
    CHECK(cx == 10 && cy == 20 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == 11 && cy == 21 && t == MOUSE_INPUT_LOG_UP);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // NULL を渡しても落ちない
    Input_OnMouseButton(MOUSE_INPUT_RIGHT, 1, 1, 1);
    g_fakeButtons = MOUSE_INPUT_RIGHT;
    CHECK(GetMouseInputLog2(nullptr, nullptr, nullptr, nullptr) == 0);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // 左・右・中以外のボタンは、履歴に入らない
    InputTestBegin();
    Input_OnMouseButton(MOUSE_INPUT_4, 1, 5, 5);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // 最大64件。あふれた分は捨てる
    InputTestBegin();
    for (int i = 0; i < 70; i++) Input_OnMouseButton(MOUSE_INPUT_LEFT, (i % 2) == 0, i, i);
    int count = 0;
    while (GetMouseInputLog2(&b, &cx, &cy, &t) == 0)
    {
        CHECK(cx == count);                 // 古い順に出る
        count++;
        if (count > 100) break;
    }
    CHECK(count == 64);

    InputTestEnd();
}

static void TestInputMouseLogDummy()
{
    std::printf("TestInputMouseLogDummy\n");
    InputTestBegin();
    int b, cx, cy, t;

    // 押す→押す：間に、座標 -100 の「離した」ダミーが入る
    g_fakeButtons = MOUSE_INPUT_LEFT;
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 1, 10, 20);
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 1, 30, 40);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == 10 && cy == 20 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == -100 && cy == -100 && t == MOUSE_INPUT_LOG_UP);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == 30 && cy == 40 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // 離す→離す：間に「押した」ダミーが入る
    InputTestBegin();
    Input_OnMouseButton(MOUSE_INPUT_RIGHT, 0, 1, 2);
    Input_OnMouseButton(MOUSE_INPUT_RIGHT, 0, 3, 4);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(b == MOUSE_INPUT_RIGHT && t == MOUSE_INPUT_LOG_UP && cx == 1);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == -100 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == 3 && t == MOUSE_INPUT_LOG_UP);

    // 本家の癖：ダミーが残っているとき、同じ種類の次のイベントは、ログに入らない
    // 上の続き。ログは空で、直近は「離した」。ここに「離した」ダミー付きの並びを作り直す
    InputTestBegin();
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 0, 1, 1);     // UP
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 0, 2, 2);     // UP → ダミーDOWN + UP
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 1, 3, 3);     // DOWN：ダミーDOWN があるので、数は増えない
    g_fakeButtons = MOUSE_INPUT_LEFT;                   // 直近が DOWN なので、押された状態にして、補完を起こさない
    int count = 0;
    while (GetMouseInputLog2(&b, &cx, &cy, &t) == 0) { count++; if (count > 10) break; }
    CHECK(count == 3);

    // ボタンが別なら、ダミーは影響しない
    InputTestBegin();
    Input_OnMouseButton(MOUSE_INPUT_LEFT, 1, 1, 1);
    Input_OnMouseButton(MOUSE_INPUT_RIGHT, 1, 2, 2);
    g_fakeButtons = MOUSE_INPUT_LEFT | MOUSE_INPUT_RIGHT;
    count = 0;
    while (GetMouseInputLog2(&b, &cx, &cy, &t) == 0) { count++; if (count > 10) break; }
    CHECK(count == 2);

    InputTestEnd();
}

static void TestInputMouseLogSupplement()
{
    std::printf("TestInputMouseLogSupplement\n");
    InputTestBegin();
    int b, cx, cy, t;

    // イベントがなくても、呼び出し時の状態から補う
    g_fakeButtons = MOUSE_INPUT_LEFT;
    g_fakeX = 50; g_fakeY = 60;
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(b == MOUSE_INPUT_LEFT && cx == 50 && cy == 60 && t == MOUSE_INPUT_LOG_DOWN);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);       // 押されたままなので、増えない

    g_fakeButtons = 0;
    g_fakeX = 70; g_fakeY = 80;
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(cx == 70 && cy == 80 && t == MOUSE_INPUT_LOG_UP);
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == -1);

    // 中ボタン
    g_fakeButtons = MOUSE_INPUT_MIDDLE;
    CHECK(GetMouseInputLog2(&b, &cx, &cy, &t) == 0);
    CHECK(b == MOUSE_INPUT_MIDDLE && t == MOUSE_INPUT_LOG_DOWN);

    InputTestEnd();
}

static void TestInputMouseWheel()
{
    std::printf("TestInputMouseWheel\n");
    InputTestBegin();

    CHECK(GetMouseWheelRotVol() == 0);

    Input_OnScroll(1.0);
    Input_OnScroll(1.0);
    CHECK(GetMouseWheelRotVol(0) == 2);         // リセットしない
    CHECK(GetMouseWheelRotVol(0) == 2);
    CHECK(GetMouseWheelRotVol(1) == 2);         // リセットする
    CHECK(GetMouseWheelRotVol(1) == 0);

    // 小数は貯めて、1を超えた分だけ返す
    Input_OnScroll(0.5);
    CHECK(GetMouseWheelRotVol() == 0);
    Input_OnScroll(0.5);
    CHECK(GetMouseWheelRotVol() == 1);
    CHECK(GetMouseWheelRotVol() == 0);

    // 負の値は、0 に向かって切り捨てる
    Input_OnScroll(-1.5);
    CHECK(GetMouseWheelRotVol() == -1);
    Input_OnScroll(-0.5);
    CHECK(GetMouseWheelRotVol() == -1);

    // Input_Reset で戻る
    Input_OnScroll(3.0);
    Input_Reset();
    CHECK(GetMouseWheelRotVol() == 0);

    InputTestEnd();
}

// ------------------------------------------------------------------------------------------------
// フォント( 設定、ハンドルの作成・削除・情報 )
// ------------------------------------------------------------------------------------------------
struct FontTestState
{
    char Name[256];
    int Size, Thick, Type, CharSet, Edge, Italic;
};

static int FontTestGetState(int FontHandle, FontTestState* State)
{
    return GetFontStateToHandle(State->Name, &State->Size, &State->Thick, FontHandle, &State->Type, &State->CharSet, &State->Edge, &State->Italic);
}

// 前のテストの状態( 設定も )を消して、初期化し直す
static void FontTestBegin()
{
    GraphicText_End();
    CHECK(GraphicText_Init() == 0);
}

static void TestFontDefaults()
{
    std::printf("TestFontDefaults\n");
    FontTestBegin();

    // 初期化のときに、既定のフォントが1つ作られる
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == 1);

    FontTestState s;
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Name[0] != '\0');   // 作成後に、実際のフォント名に書き換わる
    CHECK(s.Size == 16);
    CHECK(s.Thick == 6);
    CHECK(s.Type == DX_FONTTYPE_NORMAL);
    CHECK(s.CharSet == DX_CHARSET_UTF8);
    CHECK(s.Edge == 0);     // 縁なしのフォントは 0
    CHECK(s.Italic == 0);

    // 使わない項目は NULL でよい
    CHECK(GetFontStateToHandle(nullptr, nullptr, nullptr, DX_DEFAULT_FONT_HANDLE) == 0);
    // 無効なハンドル
    CHECK(GetFontStateToHandle(nullptr, nullptr, nullptr, -1) == -1);
    CHECK(GetFontStateToHandle(nullptr, nullptr, nullptr, 12345) == -1);

    GraphicText_End();
}

static void TestFontSettings()
{
    std::printf("TestFontSettings\n");
    FontTestBegin();
    FontTestState s;

    // サイズ・太さ。-1 で既定の値に戻る
    CHECK(SetFontSize(32) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Size == 32);
    CHECK(SetFontSize(-1) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Size == 16);
    CHECK(SetFontThickness(9) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Thick == 9);
    CHECK(SetFontThickness(-1) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Thick == 6);

    // タイプ。縁つきのときは、縁の太さが既定の 1 になる。-1 で既定の値に戻る
    CHECK(ChangeFontType(DX_FONTTYPE_ANTIALIASING_EDGE) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Type == DX_FONTTYPE_ANTIALIASING_EDGE);
    CHECK(s.Edge == 1);
    CHECK(ChangeFontType(-1) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Type == DX_FONTTYPE_NORMAL);
    CHECK(s.Edge == 0);

    // フォント名と文字セット
    CHECK(ChangeFont("MS Gothic", DX_CHARSET_SHFTJIS) == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(std::strcmp(s.Name, "MS Gothic") == 0);
    CHECK(s.CharSet == DX_CHARSET_SHFTJIS);
    CHECK(ChangeFont("Arial") == 0);    // 文字セットを省略( -1 )すると、既定の文字セット
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(std::strcmp(s.Name, "Arial") == 0);
    CHECK(s.CharSet == DX_CHARSET_UTF8);
    // 空の名前は「名前を比べない」扱いなので、今のフォントのまま( 本家の RefreshDefaultFont と同じ )
    CHECK(ChangeFont("") == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(std::strcmp(s.Name, "Arial") == 0);

    // 設定を何度変えても、既定のフォントは1つだけ
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == 1);

    // SetFontCacheUsePremulAlphaFlag は、0 以外を 1 として覚える
    CHECK(GraphicText_GetUsePremulAlphaFlag() == 0);
    CHECK(SetFontCacheUsePremulAlphaFlag(5) == 0);
    CHECK(GraphicText_GetUsePremulAlphaFlag() == 1);
    CHECK(SetFontCacheUsePremulAlphaFlag(0) == 0);
    CHECK(GraphicText_GetUsePremulAlphaFlag() == 0);

    GraphicText_End();
}

static void TestFontSettingsBeforeInit()
{
    std::printf("TestFontSettingsBeforeInit\n");
    GraphicText_End();

    // 初期化前に決めた設定は、覚えておいて、初期化のときに使う
    CHECK(SetFontSize(24) == 0);
    CHECK(SetFontThickness(3) == 0);
    CHECK(ChangeFontType(DX_FONTTYPE_ANTIALIASING) == 0);
    CHECK(ChangeFont("Arial", DX_CHARSET_UTF8) == 0);
    // 初期化前は、フォントの作成や情報の取得はできない
    CHECK(CreateFontToHandle("x", 10, 1) == -1);
    CHECK(GetFontStateToHandle(nullptr, nullptr, nullptr, DX_DEFAULT_FONT_HANDLE) == -1);
    CHECK(InitFontToHandle() == -1);

    CHECK(GraphicText_Init() == 0);
    FontTestState s;
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Size == 24);
    CHECK(s.Thick == 3);
    CHECK(s.Type == DX_FONTTYPE_ANTIALIASING);
    CHECK(std::strcmp(s.Name, "Arial") == 0);

    // 終了すると、設定は初期値に戻る
    GraphicText_End();
    CHECK(GraphicText_Init() == 0);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Size == 16);
    CHECK(s.Thick == 6);
    CHECK(s.Type == DX_FONTTYPE_NORMAL);
    CHECK(s.Name[0] != '\0');   // 作成後に、実際のフォント名に書き換わる

    GraphicText_End();
}

static void TestFontCreateDelete()
{
    std::printf("TestFontCreateDelete\n");
    FontTestBegin();
    FontTestState s;

    // 全部指定して作る
    const int h1 = CreateFontToHandle("Test", 20, 3, DX_FONTTYPE_EDGE, DX_CHARSET_UTF8, 2, 1);
    CHECK(h1 > 0);
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == 2);
    CHECK(FontTestGetState(h1, &s) == 0);
    CHECK(std::strcmp(s.Name, "Test") == 0);
    CHECK(s.Size == 20);
    CHECK(s.Thick == 3);
    CHECK(s.Type == DX_FONTTYPE_EDGE);
    CHECK(s.CharSet == DX_CHARSET_UTF8);
    CHECK(s.Edge == 2);
    CHECK(s.Italic == 1);

    // 省略( -1 )したものは、既定の値。縁なしのタイプでは、縁の太さは 0
    const int h2 = CreateFontToHandle("A", -1, -1);
    CHECK(h2 > 0 && h2 != h1);
    CHECK(FontTestGetState(h2, &s) == 0);
    CHECK(s.Size == 16 && s.Thick == 6 && s.Type == DX_FONTTYPE_NORMAL);
    CHECK(s.CharSet == DX_CHARSET_DEFAULT && s.Edge == 0 && s.Italic == 0);   // 存在しない名前で文字セットを省略 → DX_CHARSET_DEFAULT
    const int h3 = CreateFontToHandle("B", 10, 5, DX_FONTTYPE_NORMAL, -1, 5);
    CHECK(FontTestGetState(h3, &s) == 0);
    CHECK(s.Edge == 0);     // 縁なしのタイプに、縁の太さを指定しても 0
    const int h4 = CreateFontToHandle(nullptr, 10, 5, DX_FONTTYPE_EDGE);
    CHECK(FontTestGetState(h4, &s) == 0);
    CHECK(s.Name[0] != '\0');   // 名前なしでも、作成後に、実際のフォント名に書き換わる
    CHECK(s.Edge == 1);     // 縁つきで、縁の太さを省略すると 1

    // 文字セット：範囲外は既定、DX_CHARSET_DEFAULT( 0 )はそのまま
    const int h5 = CreateFontToHandle("C", 10, 5, -1, 99);
    CHECK(FontTestGetState(h5, &s) == 0);
    CHECK(s.CharSet == DX_CHARSET_DEFAULT);   // 範囲外は指定なし扱い。存在しない名前なので DX_CHARSET_DEFAULT
    const int h6 = CreateFontToHandle("C", 10, 5, -1, DX_CHARSET_DEFAULT);
    CHECK(FontTestGetState(h6, &s) == 0);
    CHECK(s.CharSet == DX_CHARSET_DEFAULT);

    // イタリックは 8bit で覚える( 本家と同じ )
    const int h7 = CreateFontToHandle("D", 10, 5, -1, -1, -1, 257);
    CHECK(FontTestGetState(h7, &s) == 0);
    CHECK(s.Italic == 1);

    // 削除
    const int before = GetHandleNum(DX_HANDLETYPE_FONT);
    CHECK(DeleteFontToHandle(h1) == 0);
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == before - 1);
    CHECK(DeleteFontToHandle(h1) == -1);            // 2回目は無効
    CHECK(FontTestGetState(h1, &s) == -1);
    CHECK(DeleteFontToHandle(-1) == -1);
    CHECK(DeleteFontToHandle(DX_DEFAULT_FONT_HANDLE) == -1);    // 既定のフォントは、指定できない( 本家と同じ )

    // 最大数
    CHECK(GetMaxHandleNum(DX_HANDLETYPE_FONT) == 256);

    GraphicText_End();
}

static void TestFontInit()
{
    std::printf("TestFontInit\n");
    FontTestBegin();
    FontTestState s;

    CHECK(SetFontSize(30) == 0);
    const int h1 = CreateFontToHandle("X", 12, 1);
    const int h2 = CreateFontToHandle("Y", 14, 2);
    CHECK(h1 > 0 && h2 > 0);
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == 3);

    // 全部削除して、既定のフォントだけが、今の設定で作り直される
    CHECK(InitFontToHandle() == 0);
    CHECK(GetHandleNum(DX_HANDLETYPE_FONT) == 1);
    CHECK(FontTestGetState(h1, &s) == -1);
    CHECK(FontTestGetState(h2, &s) == -1);
    CHECK(FontTestGetState(DX_DEFAULT_FONT_HANDLE, &s) == 0);
    CHECK(s.Size == 30);

    GraphicText_End();
}

// 単体テストをすべて実行する。失敗がなければ 0 を返す
static int RunUnitTests()
{
    // 休止できるスレッド
    TestStartsSuspended();
    TestResumeReturnValue();
    TestSelfSuspendInFunction();
    TestRepeatedSuspendResume();
    TestStartTwice();
    TestThreadId();
    TestResumeAfterExitAndRestart();

    // ハンドル管理
    TestHandleValue();
    TestInitialize();
    TestAddBasic();
    TestSlotSelection();
    TestAddWithSpecifiedHandle();
    TestCheckIdWrap();
    TestFind();
    TestSubBasic();
    TestTerminateFunctionCancel();
    TestRecursiveLock();
    TestAreaUpdate();
    TestSubAll();
    TestTerminateDeletesAll();
    TestDeleteRequestQueue();
    TestProcessDeleteRequestsOrder();
    TestProcessDeleteRequestsSkipsAsync();
    TestProcessDeleteRequestsTerminateCancel();
    TestProcessDeleteRequestsTimeLimit();
    TestProcessDeleteRequestsUninitialized();
    TestRealloc();
    TestReallocKeepsDeleteRequestList();
    TestDumpAndCounts();
    TestConcurrentAddSub();

    // 全種類のハンドル管理と公開API
    TestPublicApiOutOfRange();
    TestPublicApiCounts();
    TestSetDeleteHandleFlag();
    TestDeleteRequestHandleDeleteMainThreadOnly();
    TestDeleteRequestHandleDeleteAcrossTypes();
    TestDeleteRequestHandleDeleteNoWait();
    TestDeleteRequestHandleDeleteAllWaits();
    TestDeleteRequestHandleDeleteAllManySlow();

    // 非同期ローダー
    TestAsyncLoaderInitialize();
    TestAsyncLoaderSetup();
    TestAsyncLoaderRunsJobs();
    TestAsyncLoaderOrder();
    TestAsyncLoaderMaxResume();
    TestAsyncLoaderJobFull();
    TestAsyncLoaderDeleteJob();
    TestAsyncLoaderMainThreadRequest();
    TestAsyncLoaderRequestTimeLimit();
    TestAsyncLoaderMainThreadProcessJob();
    TestAsyncLoaderMainThreadProcessRunningJob();
    TestAsyncLoaderWithoutSetup();
    TestAsyncLoaderRestart();
    TestAsyncLoaderCloseWhileBusy();

    // 非同期読み込みのカウントと、待ち処理
    TestAsyncCountIncDec();
    TestAsyncFinishDelete();
    TestAsyncCheckAndResult();
    TestHandleCheckNoAsync();
    TestHandleCheckWaits();
    TestHandleCheckFromOtherThread();
    TestHandleCheckProcessesJobNow();
    TestHandleCheckVanishedWhileWaiting();
    TestWaitASyncLoad();
    TestSubBaseCancelsQueuedJob();
    TestSubBaseWaitsRunningJob();
    TestSubBaseNoJobNumber();
    TestWaitHandleASyncLoadAll();
    TestAsyncLoadEndToEnd();

    // メッセージ処理関数の差し込みと、全部削除での依頼処理
    TestMessageFunctionInWaitAll();
    TestMessageFunctionInProcessJob();
    TestMessageFunctionReset();
    TestDeleteRequestHandleDeleteAllProcessesRequests();

    // 乱数と時間
    TestRandSameSeed();
    TestRandRange();
    TestNowCount();
    TestNowHiPerformanceCount();
    TestGetDateTime();

    // 文字コード
    TestGetCharBytes();
    TestUseCharCodeFormat();
    TestConvertStringCharCodeFormat();
    TestConvStringBuffer();

    // ログ
    TestLogReturnValues();
    TestLogFileCreate();
    TestLogTimeStampAndTab();
    TestLogNewline();
    TestLogStrLen();
    TestLogFormat();
    TestLogFlags();
    TestLogFileNames();
    TestLogSaveDirectory();
    TestLogThreads();

    // 入力
    TestInputKeyboard();
    TestInputCheckHitKeyAll();
    TestInputMouseBasics();
    TestInputMouseLog();
    TestInputMouseLogDummy();
    TestInputMouseLogSupplement();
    TestInputMouseWheel();

    // フォント
    TestFontDefaults();
    TestFontSettings();
    TestFontSettingsBeforeInit();
    TestFontCreateDelete();
    TestFontInit();

    if (g_failCount == 0)
    {
        std::printf("ALL PASSED\n");
        return 0;
    }
    std::printf("FAILED: %d\n", g_failCount);
    return 1;
}
#undef CHECK
// ---- 単体テスト（ここまで）----------------------------------------------------------------------

// ---- 2. 目視確認 ---------------------------------------------------------------------------------
#include "dx12lib.h"
#include "graphic/draw_setting/draw_setting_internal.h"
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// 起動時に単体テストを実行するか（実行に数秒かかる。不要なら false にする）
static const bool kRunUnitTests = true;

// ---- 画像関係の確認(6キー)用：描画先の4x4の格子点の色を読む ----
// mirrorX / mirrorY が true のときは、格子点の位置を左右・上下に反転して読む( 反転描画の期待値を作るため )
static void Sample4x4(int x0, int y0, int w, int h, bool mirrorX, bool mirrorY, unsigned int out[16])
{
	for (int i = 0; i < 4; i++)
	{
		for (int j = 0; j < 4; j++)
		{
			const int kx = (w - 1) * j / 3;
			const int ky = (h - 1) * i / 3;
			out[i * 4 + j] = (unsigned int)GetPixel(x0 + (mirrorX ? w - 1 - kx : kx), y0 + (mirrorY ? h - 1 - ky : ky));
		}
	}
}

// ---- 文字描画の確認(Wキー)用：範囲の中の、指定の色の画素数と、黒でも指定の色でもない画素数を数える ----
static int CountColorPixels(int x0, int y0, int x1, int y1, unsigned int color, int* others)
{
	int same = 0;
	int other = 0;
	for (int y = y0; y < y1; y++)
	{
		for (int x = x0; x < x1; x++)
		{
			const unsigned int c = (unsigned int)GetPixel(x, y);
			if (c == color) same++;
			else if ((c & 0xFFFFFF) != 0) other++;
		}
	}
	if (others != nullptr) *others = other;
	return same;
}

// 範囲の画素を読む( 左上から、1行ずつ )
static void ReadRegion(int x0, int y0, int w, int h, std::vector<unsigned int>* out)
{
	out->assign((size_t)w * h, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) (*out)[(size_t)y * w + x] = (unsigned int)GetPixel(x0 + x, y0 + y);
}

// 縁つきのフォント( 通常 )の確認：縁なしの A( ref：1 が文字 )の形を、( E, E ) ずらした本体と、ふくらませた縁を、画素ごとに調べる
//   本体は赤、縁は緑。E が 1 のときは 3x3 の全部、2〜4 のときは、本体からの距離が E 以内で、上下左右には必ず届く、5 以上は半径 E の円
static const char* CompareSamples(const unsigned int a[16], const unsigned int b[16])
{
	int different = 0;
	int notBlack = 0;
	for (int i = 0; i < 16; i++)
	{
		if (a[i] != b[i]) different++;
		if (a[i] != 0xff000000u) notBlack++;
	}
	if (different != 0) return "NG (different)";
	if (notBlack < 4) return "NG (all black)";
	return "OK";
}

// ---- マルチサンプルの確認(0キー)用：描画先の size x size の中で、黒でも白でもない色( 縁の中間色 )が何種類あるか数える ----
static int CountIntermediateColors(int size)
{
	unsigned int seen[64];
	int count = 0;
	for (int y = 0; y < size; y++)
	{
		for (int x = 0; x < size; x++)
		{
			const unsigned int color = (unsigned int)GetPixel(x, y);
			if (color == 0xFF000000u || color == 0xFFFFFFFFu) continue;
			bool found = false;
			for (int i = 0; i < count; i++) if (seen[i] == color) found = true;
			if (!found && count < 64) seen[count++] = color;
		}
	}
	return count;
}

// ---- 画像関係の確認(7キー)用：テスト用の最小のPNGを書き出す( 無圧縮。2x1 などの小さい画像用 ) ----
static unsigned int TestPngCrc32(const unsigned char* data, size_t len)
{
	unsigned int crc = 0xffffffffu;
	for (size_t i = 0; i < len; i++)
	{
		crc ^= data[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc ^ 0xffffffffu;
}

static void TestPngPutU32(std::vector<unsigned char>& v, unsigned int x)
{
	v.push_back((unsigned char)(x >> 24)); v.push_back((unsigned char)(x >> 16));
	v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x);
}

static void TestPngPutChunk(std::vector<unsigned char>& out, const char type[4], const std::vector<unsigned char>& data)
{
	TestPngPutU32(out, (unsigned int)data.size());
	const size_t start = out.size();
	out.insert(out.end(), type, type + 4);
	out.insert(out.end(), data.begin(), data.end());
	const unsigned int crc = TestPngCrc32(&out[start], 4 + data.size());
	TestPngPutU32(out, crc);
}

// channels は 3( RGB )か 4( RGBA )。画像全体のサイズは 65535 バイト以下であること
static bool WriteTestPng(const char* path, int w, int h, int channels, const unsigned char* pixels)
{
	std::vector<unsigned char> raw;
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0); // フィルタなし
		raw.insert(raw.end(), pixels + y * w * channels, pixels + (y + 1) * w * channels);
	}
	if (raw.size() > 65535) return false;

	// zlib( 無圧縮ブロック1つ )
	std::vector<unsigned char> z;
	z.push_back(0x78); z.push_back(0x01);
	const unsigned int len = (unsigned int)raw.size();
	z.push_back(1);
	z.push_back((unsigned char)(len & 0xff)); z.push_back((unsigned char)(len >> 8));
	z.push_back((unsigned char)(~len & 0xff)); z.push_back((unsigned char)((~len >> 8) & 0xff));
	z.insert(z.end(), raw.begin(), raw.end());
	unsigned int a = 1, b = 0;
	for (size_t i = 0; i < raw.size(); i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
	TestPngPutU32(z, (b << 16) | a);

	std::vector<unsigned char> ihdr;
	TestPngPutU32(ihdr, (unsigned int)w); TestPngPutU32(ihdr, (unsigned int)h);
	ihdr.push_back(8); ihdr.push_back(channels == 4 ? 6 : 2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);

	std::vector<unsigned char> file = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
	TestPngPutChunk(file, "IHDR", ihdr);
	TestPngPutChunk(file, "IDAT", z);
	TestPngPutChunk(file, "IEND", std::vector<unsigned char>());

	std::ofstream ofs(path, std::ios::binary);
	if (!ofs) return false;
	ofs.write((const char*)file.data(), (std::streamsize)file.size());
	return (bool)ofs;
}

int main()
{
	if (kRunUnitTests)
	{
		// 単体テストは、ライブラリの初期化の前に実行する（ウィンドウや描画を使わないテスト）
		RunUnitTests();
	}

	SetGraphMode(1280, 720, 32);		// 確認用に、ウィンドウを広げる（DX12Lib_Init より前に呼ぶ）

	ChangeWindowMode(TRUE);  // 確認用はウインドウで実行する
	SetAlwaysRunFlag(TRUE);  // コンソールを選んでも止まらないようにする
	if (DX12Lib_Init() != 0)
	{
		MessageBoxW(nullptr, L"初期化に失敗しました", L"DX12Lib", MB_OK | MB_ICONERROR);
		return -1;
	}

	// 既定の描画モードは NEAREST( 本家と同じ )。確認用の画面は、拡大・回転が滑らかに見えるように、BILINEAR にする
	SetDrawMode(DX_DRAWMODE_BILINEAR);

	// 初期化のつなぎの確認：既定のフォントが1つ作られている
	printf("font handles after init = %d (expected 1)\n", GetHandleNum(DX_HANDLETYPE_FONT));

	int t0 = GetNowCount();
	WaitTimer(100);
	printf("WaitTimer(100) = %d ms\n", GetNowCount() - t0);

	int grhandle = LoadGraph("test\\glass_walk1.png");

	int screenHandle = MakeScreen(256, 256, FALSE);


	// ---- 入力の確認用 ----
	// キー：変化をすべて表示。マウス：円が追い、ボタンで色が変わる（左:赤 右:青 中:緑）
	// 1キー：カーソル表示の切り替え  2キー：カーソルを画面中央(640,360)へ  3キー：WaitKeyの確認  4キー：GetPixelの確認  5キー：画像関係の確認  6キー：派生・分割・矩形・回転3の確認  7キー：明るさ・描画モード・透過色の確認  8キー：画面から画像へのコピーの確認  9キー：画面の形式の確認  0キー：マルチサンプルの確認  -キー：自由変形の確認  Qキー：フィルター・ブレンド・ブレンド画像の確認  ESC：終了
	char prevKeys[256];
	char nowKeys[256];
	std::memset(prevKeys, 0, sizeof(prevKeys));
	int prevAny = 0;
	int prevButtons = 0;
	int dispFlag = 1;
	int wheelPos = 0;

	while (ProcessMessage() == 0)
	{

		// ---- 入力の確認 ----
		GetHitKeyStateAll(nowKeys);
		for (int i = 0; i < 256; i++)
		{
			if (nowKeys[i] != prevKeys[i]) printf("key 0x%02X %s\n", i, nowKeys[i] ? "down" : "up");
		}
		const int anyKey = CheckHitKeyAll();
		if (anyKey != prevAny) printf("CheckHitKeyAll = %d\n", anyKey);
		prevAny = anyKey;

		const bool escPressed = nowKeys[KEY_INPUT_ESCAPE] && !prevKeys[KEY_INPUT_ESCAPE];
		if (nowKeys[KEY_INPUT_1] && !prevKeys[KEY_INPUT_1])
		{
			dispFlag = !dispFlag;
			SetMouseDispFlag(dispFlag);
			printf("SetMouseDispFlag(%d)\n", dispFlag);
		}
		if (nowKeys[KEY_INPUT_2] && !prevKeys[KEY_INPUT_2])
		{
			SetMousePoint(640, 360);
			int sx, sy;
			GetMousePoint(&sx, &sy);
			printf("SetMousePoint(640,360) -> GetMousePoint = (%d,%d)\n", sx, sy);
		}
		const bool waitKeyTest = nowKeys[KEY_INPUT_3] && !prevKeys[KEY_INPUT_3];
		const bool pixelTest = nowKeys[KEY_INPUT_4] && !prevKeys[KEY_INPUT_4];
		const bool graphTest = nowKeys[KEY_INPUT_5] && !prevKeys[KEY_INPUT_5];
			const bool graphTest2 = nowKeys[KEY_INPUT_6] && !prevKeys[KEY_INPUT_6];
		const bool graphTest3 = nowKeys[KEY_INPUT_7] && !prevKeys[KEY_INPUT_7];
		const bool graphTest4 = nowKeys[KEY_INPUT_8] && !prevKeys[KEY_INPUT_8];
		const bool graphTest5 = nowKeys[KEY_INPUT_9] && !prevKeys[KEY_INPUT_9];
		const bool graphTest6 = nowKeys[KEY_INPUT_0] && !prevKeys[KEY_INPUT_0];
		const bool graphTest7 = nowKeys[KEY_INPUT_MINUS] && !prevKeys[KEY_INPUT_MINUS];
		const bool graphTest8 = nowKeys[KEY_INPUT_Q] && !prevKeys[KEY_INPUT_Q];
		std::memcpy(prevKeys, nowKeys, sizeof(prevKeys));
		if (escPressed) break;
		if (waitKeyTest)
		{
			printf("WaitKey: release all keys, then press any key...\n");
			const int code = WaitKey();
			printf("WaitKey returned 0x%02X\n", code);
			GetHitKeyStateAll(prevKeys);	// 待っている間の変化を、通常の表示に出さない
			continue;
		}

		int mouseX, mouseY;
		GetMousePoint(&mouseX, &mouseY);
		const int buttons = GetMouseInput();
		if (buttons != prevButtons) printf("GetMouseInput = 0x%02X at (%d,%d)\n", buttons, mouseX, mouseY);
		prevButtons = buttons;

		int logButton, logX, logY, logType;
		while (GetMouseInputLog2(&logButton, &logX, &logY, &logType) == 0)
		{
			printf("log: button=0x%X %s at (%d,%d)\n", logButton, logType == MOUSE_INPUT_LOG_DOWN ? "DOWN" : "UP", logX, logY);
		}
		const int wheel = GetMouseWheelRotVol();
		if (wheel != 0)
		{
			wheelPos += wheel;
			printf("wheel %+d (total %d)\n", wheel, wheelPos);
		}

		// ---- 画像関係の確認：5キーで実行。結果をコンソールに出す。期待値と一致すれば OK ----
		if (graphTest)
		{
			int sx = -1, sy = -1;
			int r = GetGraphSize(screenHandle, &sx, &sy);
			printf("GetGraphSize(screen)   = %d, %dx%d (expected 0, 256x256)\n", r, sx, sy);
			sx = sy = -1;
			r = GetGraphSize(DX_SCREEN_BACK, &sx, &sy);
			printf("GetGraphSize(BACK)     = %d, %dx%d (expected 0, 1280x720)\n", r, sx, sy);
			sx = sy = -1;
			r = GetGraphSize(grhandle, &sx, &sy);
			printf("GetGraphSize(image)    = %d, %dx%d (expected 0, the size of glass_walk1.png)\n", r, sx, sy);
			printf("GetGraphSize(image,NULL,NULL) = %d (expected 0)\n", GetGraphSize(grhandle, nullptr, nullptr));
			printf("GetGraphSize(-1)       = %d (expected -1)\n", GetGraphSize(-1, &sx, &sy));

			// InitGraph：すべての画像を削除する。確認のあと、このあとの描画で使う2つを作り直す
			const int beforeNum = GetHandleNum(DX_HANDLETYPE_GRAPH);
			const int oldImage = grhandle;
			printf("GetHandleNum before    = %d (expected 2)\n", beforeNum);
			printf("InitGraph              = %d (expected 0)\n", InitGraph());
			printf("GetHandleNum after     = %d (expected 0)\n", GetHandleNum(DX_HANDLETYPE_GRAPH));
			printf("GetGraphSize(deleted)  = %d (expected -1)\n", GetGraphSize(oldImage, &sx, &sy));
			printf("DeleteGraph(deleted)   = %d (expected -1)\n", DeleteGraph(oldImage));
			grhandle = LoadGraph("test\\glass_walk1.png");
			screenHandle = MakeScreen(256, 256, FALSE);
			printf("re-created             = %s (expected OK)\n", (grhandle >= 0 && screenHandle >= 0) ? "OK" : "NG");
		}

		// ---- 派生・分割・矩形描画・回転3の確認：6キーで実行。専用の画面(1024x768)に描いて、色を読んで比べる ----
		if (graphTest2)
		{
			// 前のフレームのブレンドモードが残っているので、控えてから NOBLEND にする( 終わりに元に戻す )
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			int sx = -1, sy = -1;
			const int d = DerivationGraph(100, 100, 200, 150, grhandle);
			int r = GetGraphSize(d, &sx, &sy);
			printf("DerivationGraph        = %s, GetGraphSize %d %dx%d (expected valid, 0 200x150)\n", d >= 0 ? "valid" : "-1", r, sx, sy);
			const int dd = DerivationGraph(10, 10, 50, 50, d);
			sx = sy = -1;
			r = GetGraphSize(dd, &sx, &sy);
			printf("DerivationGraph(deriv) = %s, GetGraphSize %d %dx%d (expected valid, 0 50x50)\n", dd >= 0 ? "valid" : "-1", r, sx, sy);
			const int dClip = DerivationGraph(900, 0, 100, 50, grhandle);
			sx = sy = -1;
			r = GetGraphSize(dClip, &sx, &sy);
			printf("DerivationGraph(clip)  = %s, GetGraphSize %d %dx%d (expected valid, 0 12x50)\n", dClip >= 0 ? "valid" : "-1", r, sx, sy);
			printf("DerivationGraph(x<0)   = %d (expected -1)\n", DerivationGraph(-1, 0, 10, 10, grhandle));
			printf("DerivationGraph(x>=w)  = %d (expected -1)\n", DerivationGraph(912, 0, 10, 10, grhandle));
			printf("DerivationGraph(bad)   = %d (expected -1)\n", DerivationGraph(0, 0, 10, 10, -1));

			// 赤一色の10x10の画像( 回転3の確認用 )
			const int solid = MakeScreen(10, 10, FALSE);
			SetBackgroundColor(255, 0, 0);
			SetDrawScreen(solid);
			ClearDrawScreen();
			SetBackgroundColor(0, 0, 0);

			// 基準：元の画像を (0,0) に等倍で描いて、あとで比べる部分の色を読んでおく
			const int ms = MakeScreen(1024, 768, FALSE);
			SetDrawScreen(ms);
			ClearDrawScreen();
			DrawGraph(0, 0, grhandle, FALSE);
			unsigned int refA[16], refB[16], refMirror[16], refClip[16], refTile[16];
			Sample4x4(100, 100, 200, 150, false, false, refA);		// 派生・矩形描画の期待値
			Sample4x4(110, 110, 50, 50, false, false, refB);		// 派生の派生
			Sample4x4(100, 100, 200, 150, true, false, refMirror);	// 左右反転の矩形描画
			Sample4x4(850, 100, 62, 150, false, false, refClip);	// はみ出す矩形描画( 右の 62 列だけ )
			Sample4x4(304, 343, 304, 343, false, false, refTile);	// LoadDivGraph の [4]( 2列目・2行目 )

			// 比べる：専用の画面を消して、それぞれ別の場所に描く
			ClearDrawScreen();
			unsigned int got[16];
			DrawGraph(0, 0, d, FALSE);
			Sample4x4(0, 0, 200, 150, false, false, got);
			printf("derived pixels         = %s\n", CompareSamples(got, refA));
			DrawGraph(300, 0, dd, FALSE);
			Sample4x4(300, 0, 50, 50, false, false, got);
			printf("derived of derived     = %s\n", CompareSamples(got, refB));
			DrawRectGraph(500, 0, 100, 100, 200, 150, grhandle, FALSE);
			Sample4x4(500, 0, 200, 150, false, false, got);
			printf("DrawRectGraph          = %s\n", CompareSamples(got, refA));
			DrawRectGraph(0, 300, 100, 100, 200, 150, grhandle, FALSE, TRUE, FALSE);
			Sample4x4(0, 300, 200, 150, false, false, got);
			printf("DrawRectGraph(reverse) = %s\n", CompareSamples(got, refMirror));
			DrawRectGraph(300, 300, 850, 100, 200, 150, grhandle, FALSE);
			Sample4x4(300, 300, 62, 150, false, false, got);
			printf("DrawRectGraph(clip)    = %s\n", CompareSamples(got, refClip));
			printf("DrawRectGraph(clip out)= %08X (expected FF000000)\n", GetPixel(300 + 62 + 5, 320));
			printf("DrawRectGraph(w=0)     = %d (expected -1)\n", DrawRectGraph(0, 0, 0, 0, 0, 10, grhandle, FALSE));

			// LoadDivGraph：6分割( 3列 x 2行、304x343 )
			int tiles[6] = { 0, 0, 0, 0, 0, 0 };
			r = LoadDivGraph("test\\glass_walk1.png", 6, 3, 2, 304, 343, tiles);
			sx = sy = -1;
			const int r2 = GetGraphSize(tiles[4], &sx, &sy);
			printf("LoadDivGraph           = %d, GetGraphSize %d %dx%d (expected 0, 0 304x343)\n", r, r2, sx, sy);
			DrawGraph(600, 400, tiles[4], FALSE);
			Sample4x4(600, 400, 304, 343, false, false, got);
			printf("LoadDivGraph [4] pixels= %s\n", CompareSamples(got, refTile));
			int bad[7] = { 0, 0, 0, 0, 0, 0, 0 };
			printf("LoadDivGraph(too many) = %d (expected -1)\n", LoadDivGraph("test\\glass_walk1.png", 7, 3, 2, 304, 343, bad));
			printf("LoadDivGraph(AllNum=0) = %d (expected -1)\n", LoadDivGraph("test\\glass_walk1.png", 0, 3, 2, 304, 343, bad));
			printf("LoadDivGraph(no file)  = %d (expected -1)\n", LoadDivGraph("test\\no_such_file.png", 6, 3, 2, 304, 343, bad));
			printf("LoadDivGraph(too big)  = %d, bad[0] = %d (expected -1, -1)\n", LoadDivGraph("test\\glass_walk1.png", 6, 3, 2, 400, 343, bad), bad[0]);

			// DrawRotaGraph3：赤い10x10を、縦横別の拡大率で描く( 画面の左上が (0,0) )
			DrawRotaGraph3(500, 200, 0, 0, 2.0, 0.5, 0.0, solid, FALSE);
			printf("Rota3 (2.0,0.5) in     = %08X (expected FFFF0000, pixel 519,204)\n", GetPixel(519, 204));
			printf("Rota3 (2.0,0.5) out x  = %08X (expected FF000000, pixel 520,200)\n", GetPixel(520, 200));
			printf("Rota3 (2.0,0.5) out y  = %08X (expected FF000000, pixel 500,205)\n", GetPixel(500, 205));
			// 90度回転( 中心 (5,5) )：横 1 倍、縦 2 倍 → 回転後は、横 20、縦 10 の長方形になる
			DrawRotaGraph3(600, 250, 5, 5, 1.0, 2.0, 1.5707963267948966, solid, FALSE);
			printf("Rota3 rotated in       = %08X (expected FFFF0000, pixel 609,254)\n", GetPixel(609, 254));
			printf("Rota3 rotated out x    = %08X (expected FF000000, pixel 611,250)\n", GetPixel(611, 250));
			printf("Rota3 rotated out y    = %08X (expected FF000000, pixel 600,256)\n", GetPixel(600, 256));

			// 後始末：描画先を裏画面に戻して、作ったハンドルを削除する( 派生ハンドルは、元のハンドルより先でも後でもよい )
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(ms);
			DeleteGraph(solid);
			DeleteGraph(d);
			DeleteGraph(dd);
			DeleteGraph(dClip);
			for (int n = 0; n < 6; n++) DeleteGraph(tiles[n]);

			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- 明るさ・描画モード・透過色・乗算済みアルファの確認：7キーで実行。専用の画面(256x256)に描いて、色を読んで比べる ----
		if (graphTest3)
		{
			// 前のフレームのブレンドモードが残っているので、控えてから NOBLEND にする( 終わりに元に戻す )
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			// テスト用の小さい画像を書き出す( 2x1 )
			const unsigned char pngMode[6] = { 255, 0, 0, 0, 0, 255 };            // RGB：赤、青
			const unsigned char pngRgb[6] = { 0, 0, 0, 255, 0, 0 };               // RGB：黒、赤
			const unsigned char pngRgba[8] = { 200, 100, 50, 128, 0, 0, 0, 255 }; // RGBA：( 200,100,50,A=128 )、黒
			const bool written = WriteTestPng("test\\tmp_mode.png", 2, 1, 3, pngMode) &&
				WriteTestPng("test\\tmp_rgb.png", 2, 1, 3, pngRgb) &&
				WriteTestPng("test\\tmp_rgba.png", 2, 1, 4, pngRgba);
			printf("test PNG written       = %s (expected OK)\n", written ? "OK" : "NG");

			// 赤一色の10x10の画像( 明るさの確認用 )
			const int solid = MakeScreen(10, 10, FALSE);
			SetBackgroundColor(255, 0, 0);
			SetDrawScreen(solid);
			ClearDrawScreen();
			SetBackgroundColor(0, 0, 0);

			const int ms = MakeScreen(256, 256, FALSE);
			SetDrawScreen(ms);
			ClearDrawScreen();

			// SetDrawBright：図形と画像の両方に効く
			printf("SetDrawBright          = %d (expected 0)\n", SetDrawBright(128, 255, 0));
			DrawBox(0, 0, 10, 10, 0xffffff, TRUE);
			DrawGraph(20, 0, solid, FALSE);
			SetDrawBright(255, 255, 255);
			DrawGraph(40, 0, solid, FALSE);
			SetDrawBright(300, -5, 128); // 範囲外は丸められて ( 255, 0, 128 )
			DrawBox(60, 0, 70, 10, 0xffffff, TRUE);
			SetDrawBright(255, 255, 255);
			printf("bright box             = %08X (expected FF80FF00)\n", GetPixel(5, 5));
			printf("bright image           = %08X (expected FF800000)\n", GetPixel(25, 5));
			printf("bright reset           = %08X (expected FFFF0000)\n", GetPixel(45, 5));
			printf("bright clamp           = %08X (expected FFFF0080)\n", GetPixel(65, 5));

			// SetDrawMode：赤と青の2x1の画像を8倍に拡大して、境目のピクセルの色を見る
			const int imgMode = LoadGraph("test\\tmp_mode.png");
			SetDrawMode(DX_DRAWMODE_NEAREST);
			DrawExtendGraph(0, 20, 16, 24, imgMode, FALSE);
			printf("NEAREST (7,21)         = %08X (expected FFFF0000)\n", GetPixel(7, 21));
			printf("NEAREST (8,21)         = %08X (expected FF0000FF)\n", GetPixel(8, 21));
			SetDrawMode(DX_DRAWMODE_BILINEAR);
			DrawExtendGraph(0, 30, 16, 34, imgMode, FALSE);
			const unsigned int bi7 = GetPixel(7, 31);
			const unsigned int bi8 = GetPixel(8, 31);
			printf("BILINEAR (7,31) (8,31) = %08X %08X (expected mixed: %s)\n", bi7, bi8,
				(bi7 != 0xFFFF0000u && bi8 != 0xFF0000FFu) ? "OK" : "NG");
			SetDrawMode(DX_DRAWMODE_ANISOTROPIC);
			DrawExtendGraph(0, 40, 16, 44, imgMode, FALSE);
			const unsigned int an7 = GetPixel(7, 41);
			const unsigned int an8 = GetPixel(8, 41);
			printf("ANISOTROPIC (7,41) (8,41) = %08X %08X (expected mixed: %s)\n", an7, an8,
				(an7 != 0xFFFF0000u && an8 != 0xFF0000FFu) ? "OK" : "NG");
			printf("SetDrawMode(5)         = %d (expected -1)\n", SetDrawMode(5));
			SetDrawMode(DX_DRAWMODE_BILINEAR); // 確認用の画面の設定に戻す

			// SetTransColor：背景を緑にして、TransFlag=TRUE で描く
			SetBackgroundColor(0, 255, 0);
			ClearDrawScreen();
			SetBackgroundColor(0, 0, 0);
			const int imgRgb1 = LoadGraph("test\\tmp_rgb.png"); // 透過色は、既定の黒
			DrawGraph(0, 50, imgRgb1, TRUE);
			printf("TransColor black  (0,50) = %08X (expected FF00FF00, black is transparent)\n", GetPixel(0, 50));
			printf("TransColor black  (1,50) = %08X (expected FFFF0000)\n", GetPixel(1, 50));
			printf("SetTransColor          = %d (expected 0)\n", SetTransColor(255, 0, 0));
			const int imgRgb2 = LoadGraph("test\\tmp_rgb.png"); // 透過色は赤
			SetTransColor(0, 0, 0);
			DrawGraph(10, 50, imgRgb2, TRUE);
			printf("TransColor red    (10,50) = %08X (expected FF000000)\n", GetPixel(10, 50));
			printf("TransColor red    (11,50) = %08X (expected FF00FF00, red is transparent)\n", GetPixel(11, 50));

			// アルファのある画像は、透過色の影響を受けない。乗算済みアルファへの変換は、設定したあとに読み込む画像だけに効く
			const int imgA = LoadGraph("test\\tmp_rgba.png");
			DrawGraph(0, 60, imgA, FALSE);
			printf("RGBA, no premul   (0,60) = %08X (expected FFC86432)\n", GetPixel(0, 60));
			DrawGraph(0, 70, imgA, TRUE);
			printf("RGBA, black key   (1,70) = %08X (expected FF000000, not transparent)\n", GetPixel(1, 70));
			printf("SetUsePremulAlphaConvertLoad = %d (expected 0)\n", SetUsePremulAlphaConvertLoad(TRUE));
			const int imgB = LoadGraph("test\\tmp_rgba.png");
			SetUsePremulAlphaConvertLoad(FALSE);
			DrawGraph(10, 60, imgB, FALSE);
			printf("RGBA, premul     (10,60) = %08X (expected FF643219)\n", GetPixel(10, 60));

			// 後始末
			SetDrawScreen(DX_SCREEN_BACK);
			DeleteGraph(ms); DeleteGraph(solid);
			DeleteGraph(imgMode); DeleteGraph(imgRgb1); DeleteGraph(imgRgb2); DeleteGraph(imgA); DeleteGraph(imgB);
			std::remove("test\\tmp_mode.png");
			std::remove("test\\tmp_rgb.png");
			std::remove("test\\tmp_rgba.png");

			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- 画面から画像へのコピーの確認：8キーで実行。MakeGraph、GetDrawScreenGraph、BltDrawValidGraph、作成設定4関数 ----
		if (graphTest4)
		{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			// 作成設定4関数：値を保存するだけ( 戻り値の確認のみ。このあと既定値に戻す )
			printf("SetCreateDrawValidGraphMultiSample = %d (expected 0)\n", SetCreateDrawValidGraphMultiSample(32, 0));
			printf("SetCreateGraphColorBitDepth        = %d (expected 0)\n", SetCreateGraphColorBitDepth(16));
			printf("SetDrawValidFloatTypeGraphCreateFlag = %d (expected 0)\n", SetDrawValidFloatTypeGraphCreateFlag(TRUE));
			printf("SetCreateDrawValidGraphChannelNum  = %d (expected 0)\n", SetCreateDrawValidGraphChannelNum(2));
			SetCreateDrawValidGraphMultiSample(0, 0);
			SetCreateGraphColorBitDepth(0);
			SetDrawValidFloatTypeGraphCreateFlag(FALSE);
			SetCreateDrawValidGraphChannelNum(0);

			// MakeGraph
			printf("MakeGraph(0,10)                    = %d (expected -1)\n", MakeGraph(0, 10));
			const int g1 = MakeGraph(64, 64);
			const int g2 = MakeGraph(32, 64);
			const int g3 = MakeGraph(16, 16);
			int sx = -1, sy = -1;
			GetGraphSize(g1, &sx, &sy);
			printf("MakeGraph(64,64) size             = %s (expected OK)\n", (g1 >= 0 && sx == 64 && sy == 64) ? "OK" : "NG");

			// 元の画面( 64x64 )：左半分が赤、右半分が青
			const int src = MakeScreen(64, 64, FALSE);
			const int dst = MakeScreen(64, 64, FALSE);
			SetDrawScreen(src);
			ClearDrawScreen();
			DrawBox(0, 0, 32, 64, 0xff0000, TRUE);
			DrawBox(32, 0, 64, 64, 0x0000ff, TRUE);

			// GetDrawScreenGraph：全体をコピー( 描いた直後。溜まっている描画も含まれる )
			printf("GetDrawScreenGraph(all)          = %d (expected 0)\n", GetDrawScreenGraph(0, 0, 64, 64, g1));
			// 部分( 右半分 )
			printf("GetDrawScreenGraph(right half)   = %d (expected 0)\n", GetDrawScreenGraph(32, 0, 64, 64, g2));
			// エラー：大きさが違う、領域が画面の外、領域が不正
			printf("GetDrawScreenGraph(size differs) = %d (expected -1)\n", GetDrawScreenGraph(0, 0, 64, 64, g2));
			printf("GetDrawScreenGraph(outside)      = %d (expected -1)\n", GetDrawScreenGraph(60, 0, 76, 16, g3));
			printf("GetDrawScreenGraph(bad handle)   = %d (expected -1)\n", GetDrawScreenGraph(0, 0, 64, 64, -1));

			// 別の画面に、コピーした画像を描いて、色を読む
			SetDrawScreen(dst);
			ClearDrawScreen();
			DrawGraph(0, 0, g1, FALSE);
			printf("copy all   left  (10,10)       = %08X (expected FFFF0000)\n", GetPixel(10, 10));
			printf("copy all   right (50,10)       = %08X (expected FF0000FF)\n", GetPixel(50, 10));
			ClearDrawScreen();
			DrawGraph(0, 0, g2, FALSE);
			printf("copy right half  (10,10)       = %08X (expected FF0000FF)\n", GetPixel(10, 10));

			// BltDrawValidGraph：元の画面の左半分( 赤 )を、g1 の (16,0) へ重ねる
			printf("BltDrawValidGraph                = %d (expected 0)\n", BltDrawValidGraph(src, 0, 0, 32, 64, 16, 0, g1));
			printf("Blt (not a screen)               = %d (expected -1)\n", BltDrawValidGraph(g1, 0, 0, 32, 64, 0, 0, g2));
			printf("Blt (dest overflows)             = %d (expected -1)\n", BltDrawValidGraph(src, 0, 0, 32, 64, 40, 0, g1));
			printf("Blt (same as dest)               = %d (expected -1)\n", BltDrawValidGraph(src, 0, 0, 32, 64, 0, 0, src));
			ClearDrawScreen();
			DrawGraph(0, 0, g1, FALSE);
			printf("blt  x=5  (kept red)           = %08X (expected FFFF0000)\n", GetPixel(5, 10));
			printf("blt  x=40 (overwritten red)    = %08X (expected FFFF0000)\n", GetPixel(40, 10));
			printf("blt  x=60 (kept blue)          = %08X (expected FF0000FF)\n", GetPixel(60, 10));

			// 裏画面からのコピー
			SetDrawScreen(DX_SCREEN_BACK);
			ClearDrawScreen();
			DrawBox(0, 0, 16, 16, 0x00ff00, TRUE);
			printf("GetDrawScreenGraph(back buffer) = %d (expected 0)\n", GetDrawScreenGraph(0, 0, 16, 16, g3));
			SetDrawScreen(dst);
			ClearDrawScreen();
			DrawGraph(0, 0, g3, FALSE);
			printf("copy back buffer (5,5)         = %08X (expected FF00FF00)\n", GetPixel(5, 5));

			DeleteGraph(g1); DeleteGraph(g2); DeleteGraph(g3); DeleteGraph(src); DeleteGraph(dst);
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- 画面の形式の確認：9キーで実行。チャンネル数・float の設定で MakeScreen した画面に描いて、色を読む ----
		if (graphTest5)
		{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			// 画像として貼る元( RGBA8、色は (0,128,255) )
			SetCreateDrawValidGraphChannelNum(0);
			SetDrawValidFloatTypeGraphCreateFlag(FALSE);
			const int imgSrc = MakeScreen(16, 16, FALSE);
			SetBackgroundColor(0, 128, 255);
			SetDrawScreen(imgSrc);
			ClearDrawScreen();
			SetBackgroundColor(0, 0, 0);

			// 形式ごとの画面を作る( 7通り。チャンネル数 3 は RGBA として扱う )
			const char* names[7] = { "R8     ", "RG8    ", "RGBA8  ", "R16F   ", "RG16F  ", "RGBA16F", "ch=3   " };
			const int channels[7] = { 1, 2, 4, 1, 2, 4, 3 };
			const int floats[7] = { FALSE, FALSE, FALSE, TRUE, TRUE, TRUE, FALSE };
			const unsigned int expectBox[7] = { 0xFFFF0000, 0xFFFF8000, 0xFFFF8000, 0xFFFF0000, 0xFFFF8000, 0xFFFF8000, 0xFFFF8000 };
			const unsigned int expectImg[7] = { 0xFF000000, 0xFF008000, 0xFF0080FF, 0xFF000000, 0xFF008000, 0xFF0080FF, 0xFF0080FF };
			int handles[7];
			for (int i = 0; i < 7; i++)
			{
				SetCreateDrawValidGraphChannelNum(channels[i]);
				SetDrawValidFloatTypeGraphCreateFlag(floats[i]);
				handles[i] = MakeScreen(16, 16, FALSE);
			}
			SetCreateDrawValidGraphChannelNum(0);
			SetDrawValidFloatTypeGraphCreateFlag(FALSE);

			for (int i = 0; i < 7; i++)
			{
				SetDrawScreen(handles[i]);
				ClearDrawScreen();
				DrawBox(0, 0, 16, 16, 0xff8000, TRUE);
				printf("%s box   (4,4) = %08X (expected %08X)\n", names[i], GetPixel(4, 4), expectBox[i]);
				DrawGraph(0, 0, imgSrc, FALSE);
				printf("%s image (4,4) = %08X (expected %08X)\n", names[i], GetPixel(4, 4), expectImg[i]);
			}

			// アルファブレンド( 黒の上に、(255,128,0) を 128/255 で重ねる。8bit では 1 の誤差を許す )
			const int blendIndex[2] = { 2, 5 };
			for (int k = 0; k < 2; k++)
			{
				const int i = blendIndex[k];
				SetDrawScreen(handles[i]);
				ClearDrawScreen();
				SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
				DrawBox(0, 0, 16, 16, 0xff8000, TRUE);
				printf("%s alpha (4,4) = %08X (expected FF804000, +-1)\n", names[i], GetPixel(4, 4));
				SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			}

			// 形式が違う画面からのコピーはできない( MakeGraph は RGBA8 )
			const int gImg = MakeGraph(16, 16);
			printf("Blt from R8 screen      = %d (expected -1)\n", BltDrawValidGraph(handles[0], 0, 0, 16, 16, 0, 0, gImg));
			printf("Blt from RGBA16F screen = %d (expected -1)\n", BltDrawValidGraph(handles[5], 0, 0, 16, 16, 0, 0, gImg));
			printf("Blt from RGBA8 screen   = %d (expected 0)\n", BltDrawValidGraph(handles[2], 0, 0, 16, 16, 0, 0, gImg));

			for (int i = 0; i < 7; i++) DeleteGraph(handles[i]);
			DeleteGraph(imgSrc);
			DeleteGraph(gImg);
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- マルチサンプルの確認：0キーで実行。白い三角形を描いて、縁の中間色の種類を数える ----
		if (graphTest6)
		{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			// 設定値ごとの画面( 0:なし、3→2、16→8 に切り下がる )。中間色は、サンプル数 n のとき、最大で n-1 種類
			const int settings[6] = { 0, 2, 3, 4, 8, 16 };
			const int expectMin[6] = { 0, 1, 1, 1, 1, 1 };
			const int expectMax[6] = { 0, 1, 1, 3, 7, 7 };
			int ms[6];
			for (int i = 0; i < 6; i++)
			{
				SetCreateDrawValidGraphMultiSample(settings[i], 0);
				ms[i] = MakeScreen(16, 16, FALSE);
			}
			SetCreateDrawValidGraphMultiSample(0, 0);

			// 作成に失敗していると、以降の結果が当てにならないので、先に確認する
			bool allValid = true;
			for (int i = 0; i < 6; i++) if (ms[i] < 0) allValid = false;
			printf("MakeScreen with MSAA settings = %s (expected OK)\n", allValid ? "OK" : "NG");

			int count4 = 0;
			for (int i = 0; i < 6; i++)
			{
				SetDrawScreen(ms[i]);
				ClearDrawScreen();
				DrawTriangle(1, 1, 15, 5, 5, 15, 0xffffff, TRUE);
				const int count = CountIntermediateColors(16);
				if (settings[i] == 4) count4 = count;
				printf("MSAA setting=%2d  edge colors = %d (expected %d..%d) %s\n", settings[i], count, expectMin[i], expectMax[i],
					(count >= expectMin[i] && count <= expectMax[i]) ? "OK" : "NG");
			}

			// 4 倍の画面を、画像として別の画面( マルチサンプルなし )に貼る：縁の色の種類が同じになる
			const int plain = MakeScreen(16, 16, FALSE);
			SetDrawScreen(plain);
			ClearDrawScreen();
			DrawGraph(0, 0, ms[3], FALSE);
			printf("MSAA 4x as image       = %d (expected %d, same as drawn directly)\n", CountIntermediateColors(16), count4);

			// 4 倍の画面を、MakeGraph の画像へコピーして貼る
			const int gCopy = MakeGraph(16, 16);
			printf("Blt from MSAA 4x       = %d (expected 0)\n", BltDrawValidGraph(ms[3], 0, 0, 16, 16, 0, 0, gCopy));
			ClearDrawScreen();
			DrawGraph(0, 0, gCopy, FALSE);
			printf("MSAA 4x copied         = %d (expected %d)\n", CountIntermediateColors(16), count4);

			// 4 倍の画面に、続けて描く：変換のあとに描いた分も、画像に反映される
			SetDrawScreen(ms[3]);
			ClearDrawScreen();
			DrawBox(0, 0, 16, 16, 0x00ff00, TRUE);
			printf("MSAA 4x box (4,4)      = %08X (expected FF00FF00)\n", GetPixel(4, 4));
			DrawBox(0, 0, 8, 8, 0x0000ff, TRUE);
			printf("MSAA 4x box again(4,4) = %08X (expected FF0000FF)\n", GetPixel(4, 4));
			printf("MSAA 4x box again(12,12)= %08X (expected FF00FF00)\n", GetPixel(12, 12));
			SetDrawScreen(plain);
			ClearDrawScreen();
			DrawGraph(0, 0, ms[3], FALSE);
			printf("MSAA 4x as image (4,4) = %08X (expected FF0000FF)\n", GetPixel(4, 4));

			// マルチサンプルと float の組み合わせ( 4 倍、RGBA16F )
			SetCreateDrawValidGraphMultiSample(4, 0);
			SetDrawValidFloatTypeGraphCreateFlag(TRUE);
			const int msFloat = MakeScreen(16, 16, FALSE);
			SetCreateDrawValidGraphMultiSample(0, 0);
			SetDrawValidFloatTypeGraphCreateFlag(FALSE);
			printf("MakeScreen MSAA 4x RGBA16F     = %s (expected OK)\n", msFloat >= 0 ? "OK" : "NG");
			SetDrawScreen(msFloat);
			ClearDrawScreen();
			DrawTriangle(1, 1, 15, 5, 5, 15, 0xffffff, TRUE);
			const int countFloat = CountIntermediateColors(16);
			printf("MSAA 4x RGBA16F        = %d (expected 1..3) %s\n", countFloat, (countFloat >= 1 && countFloat <= 3) ? "OK" : "NG");
			printf("Blt from MSAA RGBA16F  = %d (expected -1, format differs)\n", BltDrawValidGraph(msFloat, 0, 0, 16, 16, 0, 0, gCopy));

			for (int i = 0; i < 6; i++) DeleteGraph(ms[i]);
			DeleteGraph(plain);
			DeleteGraph(gCopy);
			DeleteGraph(msFloat);
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- 自由変形の確認：-キーで実行。2x2 の画像( 赤・緑・青・白 )を変形して描き、各コマの色を読む ----
		if (graphTest7)
		{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);

			// 2x2 の画像：左上が赤、右上が緑、左下が青、右下が白( 実行時に書き出して、終わりに消す )
			const unsigned char pngPixels[12] = { 255, 0, 0,  0, 255, 0,  0, 0, 255,  255, 255, 255 };
			const bool written = WriteTestPng("test\\tmp_modi.png", 2, 2, 3, pngPixels);
			printf("test PNG written       = %s (expected OK)\n", written ? "OK" : "NG");
			SetDrawMode(DX_DRAWMODE_NEAREST); // コマの境目をはっきり見るため
			const int g = LoadGraph("test\\tmp_modi.png");
			const int scr = MakeScreen(64, 64, FALSE);
			SetDrawScreen(scr);

			// 色の確認用( 期待値との比較 )
			struct Probe { const char* name; int x; int y; unsigned int expected; };
			auto check = [](const Probe& p)
			{
				const unsigned int c = (unsigned int)GetPixel(p.x, p.y);
				printf("%-26s (%2d,%2d) = %08X (expected %08X)%s\n", p.name, p.x, p.y, c, p.expected, c == p.expected ? "" : "  NG");
			};

			// 長方形
			ClearDrawScreen();
			printf("DrawModiGraph(rect)        = %d (expected 0)\n", DrawModiGraph(8, 8, 56, 8, 56, 56, 8, 56, g, FALSE));
			const Probe rect[5] = { { "rect red", 16, 16, 0xFFFF0000 }, { "rect green", 48, 16, 0xFF00FF00 },
				{ "rect blue", 16, 48, 0xFF0000FF }, { "rect white", 48, 48, 0xFFFFFFFF }, { "rect outside", 4, 4, 0xFF000000 } };
			for (int i = 0; i < 5; i++) check(rect[i]);

			// 平行四辺形( 三角形2枚 )
			ClearDrawScreen();
			DrawModiGraph(8, 8, 40, 8, 56, 56, 24, 56, g, FALSE);
			const Probe para[5] = { { "parallelogram red", 20, 20, 0xFFFF0000 }, { "parallelogram green", 36, 20, 0xFF00FF00 },
				{ "parallelogram blue", 28, 44, 0xFF0000FF }, { "parallelogram white", 44, 44, 0xFFFFFFFF }, { "parallelogram outside", 52, 12, 0xFF000000 } };
			for (int i = 0; i < 5; i++) check(para[i]);

			// 台形( 格子に分けて描く )。(33,20) は、格子( 位置と UV を均等に補間 )なら緑。三角形2枚だけだと赤になる
			ClearDrawScreen();
			DrawModiGraph(4, 8, 60, 8, 40, 56, 24, 56, g, FALSE);
			const Probe trap[6] = { { "trapezoid seam right", 33, 20, 0xFF00FF00 }, { "trapezoid seam left", 30, 20, 0xFFFF0000 },
				{ "trapezoid blue", 30, 50, 0xFF0000FF }, { "trapezoid white", 36, 50, 0xFFFFFFFF },
				{ "trapezoid outside L", 8, 50, 0xFF000000 }, { "trapezoid outside R", 56, 50, 0xFF000000 } };
			for (int i = 0; i < 6; i++) check(trap[i]);

			// 反転( 頂点の左右を入れ替え )
			ClearDrawScreen();
			DrawModiGraph(56, 8, 8, 8, 8, 56, 56, 56, g, FALSE);
			const Probe flip[4] = { { "flip red", 48, 16, 0xFFFF0000 }, { "flip green", 16, 16, 0xFF00FF00 },
				{ "flip blue", 48, 48, 0xFF0000FF }, { "flip white", 16, 48, 0xFFFFFFFF } };
			for (int i = 0; i < 4; i++) check(flip[i]);

			// float 版
			ClearDrawScreen();
			printf("DrawModiGraphF             = %d (expected 0)\n", DrawModiGraphF(8.0f, 8.0f, 56.0f, 8.0f, 56.0f, 56.0f, 8.0f, 56.0f, g, FALSE));
			check({ "float red", 16, 16, 0xFFFF0000 });
			check({ "float white", 48, 48, 0xFFFFFFFF });

			// 不正なハンドル
			printf("DrawModiGraph(bad handle)  = %d (expected -1)\n", DrawModiGraph(8, 8, 56, 8, 56, 56, 8, 56, -1, FALSE));

			// 描画の順番：画像 → 自由変形( 格子 )→ 画像 の順に描いて、あとから描いたものが上になること
			ClearDrawScreen();
			DrawGraph(40, 40, g, FALSE);                              // (40,40) は赤
			DrawModiGraph(4, 8, 60, 8, 40, 56, 24, 56, g, FALSE);     // (40,40) を白で上書き( 格子の描画で、バッチが区切られる )
			DrawGraph(30, 30, g, FALSE);                              // (31,30) を緑で上書き
			check({ "order: modi over image", 40, 40, 0xFFFFFFFF });
			check({ "order: image over modi", 31, 30, 0xFF00FF00 });

			// 明るさ( SetDrawBright )は、自由変形にも効く
			ClearDrawScreen();
			SetDrawBright(128, 255, 255);
			DrawModiGraph(8, 8, 56, 8, 56, 56, 8, 56, g, FALSE);
			SetDrawBright(255, 255, 255);
			check({ "bright red x0.5", 16, 16, 0xFF800000 });

			DeleteGraph(g);
			DeleteGraph(scr);
			std::remove("test\\tmp_modi.png");
			SetDrawMode(DX_DRAWMODE_BILINEAR); // 確認用の画面の設定に戻す
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		// ---- フィルター・ブレンド・ブレンド画像の確認：Qキーで実行。小さな画像にかけて、GetPixel の値を期待値と比べる ----
		if (graphTest8)
		{
			const int savedBlendMode = DrawSetting_GetBlendMode();
			const int savedBlendParam = DrawSetting_GetBlendParam();
			SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
			SetDrawMode(DX_DRAWMODE_NEAREST);

			// テスト用の画像を、実行時に書き出す( 終わりに消す )
			const unsigned char pxSrc[6] = { 200, 100, 50,  10, 20, 30 };                      // 2x1
			const unsigned char pxBlend[6] = { 128, 128, 128,  255, 255, 255 };                // 2x1( 灰色、白 )
			const unsigned char pxAlpha[4] = { 255, 255, 255, 128 };                           // 1x1( 白、α128 )
			const unsigned char pxBlk[24] = { 255,255,255, 0,0,0, 0,0,0, 0,0,0,  255,255,255, 0,0,0, 0,0,0, 0,0,0 }; // 4x2( 左端の列だけ白 )
			const unsigned char pxWhite[6] = { 255, 255, 255,  255, 255, 255 };               // 2x1( 白、白 )
			const unsigned char pxWipe[6] = { 0, 0, 0,  255, 255, 255 };                       // 2x1( 左が黒、右が白。ブレンド画像にすると、左が α0、右が α255 )
			const bool written = WriteTestPng("test\\tmp_f_src.png", 2, 1, 3, pxSrc) && WriteTestPng("test\\tmp_f_blend.png", 2, 1, 3, pxBlend) &&
				WriteTestPng("test\\tmp_f_alpha.png", 1, 1, 4, pxAlpha) && WriteTestPng("test\\tmp_f_blk.png", 4, 2, 3, pxBlk) &&
				WriteTestPng("test\\tmp_f_white.png", 2, 1, 3, pxWhite) && WriteTestPng("test\\tmp_f_wipe.png", 2, 1, 3, pxWipe);
			printf("test PNGs written          = %s (expected OK)\n", written ? "OK" : "NG");

			const int gSrc = LoadGraph("test\\tmp_f_src.png");
			const int gBlend = LoadGraph("test\\tmp_f_blend.png");
			const int gAlpha = LoadGraph("test\\tmp_f_alpha.png");
			const int gBlk = LoadGraph("test\\tmp_f_blk.png");
			const int gWhite = LoadGraph("test\\tmp_f_white.png");
			const int gWipe = LoadBlendGraph("test\\tmp_f_wipe.png");
			const int scr = MakeScreen(32, 32, FALSE);
			const int gPlain = MakeGraph(2, 1);
			printf("loads / MakeScreen         = %s (expected OK)\n", (gSrc >= 0 && gBlend >= 0 && gAlpha >= 0 && gBlk >= 0 && gWhite >= 0 && gWipe >= 0 && scr >= 0 && gPlain >= 0) ? "OK" : "NG");
			SetDrawScreen(scr);

			auto chk = [](const char* name, int x, int y, unsigned int expected, int tol)
			{
				const unsigned int c = (unsigned int)GetPixel(x, y);
				bool ok = true;
				for (int s = 0; s < 32; s += 8)
					if (std::abs((int)((c >> s) & 255) - (int)((expected >> s) & 255)) > tol) ok = false;
				printf("%-32s (%2d,%2d) = %08X (expected %08X)%s\n", name, x, y, c, expected, ok ? "" : "  NG");
			};
			auto ret = [](const char* name, int value, int expected)
			{
				printf("%-32s = %d (expected %d)%s\n", name, value, expected, value == expected ? "" : "  NG");
			};

			// ---- フィルター( 出力先は、描画先の画面 )----
			ClearDrawScreen();
			ret("Mono", GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_MONO, 0, 0), 0);
			chk("Mono px0", 0, 0, 0xFF7C7C7C, 2); chk("Mono px1", 1, 0, 0xFF121212, 2);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_INVERT);
			chk("Invert px0", 0, 0, 0xFF379BCD, 2); chk("Invert px1", 1, 0, 0xFFF5EBE1, 2);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_BRIGHT_CLIP, DX_CMP_GREATER, 100, TRUE, GetColor(255, 0, 0), 255);
			chk("BrightClip fill px0", 0, 0, 0xFFFF0000, 1); chk("BrightClip keep px1", 1, 0, 0xFF0A141E, 1);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_REPLACEMENT, 200, 100, 50, 255, 1, 2, 3, 255);
			chk("Replacement hit px0", 0, 0, 0xFF010203, 1); chk("Replacement miss px1", 1, 0, 0xFF0A141E, 1);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_TWO_COLOR, 100, GetColor(0, 0, 255), 255, GetColor(255, 255, 0), 255);
			chk("TwoColor high px0", 0, 0, 0xFFFFFF00, 1); chk("TwoColor low px1", 1, 0, 0xFF0000FF, 1);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_LEVEL, 0, 255, 100, 0, 128); // 補正後の上限を 128 にすると、値が約半分
			chk("Level after-max px0", 0, 0, 0xFF643219, 2);

			ClearDrawScreen();
			GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_HSB, 0, 0, 0, 0);
			chk("HSB no change px0", 0, 0, 0xFFC86432, 2);

			// 縮小：4x2 の画像( 左端の列だけ白 )を 1/2 にすると 2x1 になる。左は 2x2 の平均( 白と黒が半分ずつ )で灰色
			ClearDrawScreen();
			ret("DownScale", GraphFilterBlt(gBlk, scr, DX_GRAPH_FILTER_DOWN_SCALE, 2), 0);
			chk("DownScale left", 0, 0, 0xFF808080, 2); chk("DownScale right", 1, 0, 0xFF000000, 1);

			// ガウス：単色の画像は、変わらない
			ClearDrawScreen();
			ret("Gauss", GraphFilterBlt(gWhite, scr, DX_GRAPH_FILTER_GAUSS, 16, 1000), 0);
			chk("Gauss uniform px0", 0, 0, 0xFFFFFFFF, 1); chk("Gauss uniform px1", 1, 0, 0xFFFFFFFF, 1);

			// 乗算済みアルファへの変換：白α128 → RGB が約 128( 画面はアルファなしなので、読み取りの上位は FF )
			ClearDrawScreen();
			GraphFilterBlt(gAlpha, scr, DX_GRAPH_FILTER_PREMUL_ALPHA);
			chk("PremulAlpha", 0, 0, 0xFF808080, 2);

			// 矩形指定( 元の2ピクセル目だけを、(5,5) へ )
			ClearDrawScreen();
			ret("RectBlt invert", GraphFilterRectBlt(gSrc, scr, 1, 0, 2, 1, 5, 5, DX_GRAPH_FILTER_INVERT), 0);
			chk("RectBlt dest", 5, 5, 0xFFF5EBE1, 2); chk("RectBlt untouched", 4, 5, 0xFF000000, 0);

			// ---- 出力先が、描画先にできない画像( MakeGraph )のとき ----
			ClearDrawScreen();
			ret("Filter to MakeGraph", GraphFilterBlt(gSrc, gPlain, DX_GRAPH_FILTER_INVERT), 0);
			DrawGraph(10, 10, gPlain, FALSE);
			chk("MakeGraph dest px0", 10, 10, 0xFF379BCD, 2); chk("MakeGraph dest px1", 11, 10, 0xFFF5EBE1, 2);

			// ---- 結果の転送のブレンド( ALPHA )：白α128 を反転した黒α128 を、青の上に重ねる ----
			ClearDrawScreen();
			DrawBox(0, 0, 8, 8, 0x0000ff, TRUE);
			SetGraphFilterBltBlendMode(DX_BLENDMODE_ALPHA);
			GraphFilterBlt(gAlpha, scr, DX_GRAPH_FILTER_INVERT);
			SetGraphFilterBltBlendMode(DX_BLENDMODE_NOBLEND);
			chk("BltBlendMode ALPHA on screen", 0, 0, 0xFF00007F, 2);
			ret("SetGraphFilterBltBlendMode(bad)", SetGraphFilterBltBlendMode(99), -1);

			// ---- ブレンド( 元画像 gSrc、ブレンド画像 gBlend = 灰色、白 )----
			ClearDrawScreen();
			ret("Blend Multiple", GraphBlendBlt(gSrc, gBlend, scr, 255, DX_GRAPH_BLEND_MULTIPLE), 0);
			chk("Multiple px0", 0, 0, 0xFF643219, 2); chk("Multiple px1", 1, 0, 0xFF0A141E, 2);
			ClearDrawScreen();
			GraphBlendBlt(gSrc, gBlend, scr, 255, DX_GRAPH_BLEND_DIFFERENCE);
			chk("Difference px0", 0, 0, 0xFF480000, 2); chk("Difference px1", 1, 0, 0xFF000000, 2);
			ClearDrawScreen();
			GraphBlendBlt(gSrc, gBlend, scr, 255, DX_GRAPH_BLEND_ADD);
			chk("Add px0", 0, 0, 0xFFFFE4B2, 2);
			ClearDrawScreen();
			GraphBlendBlt(gSrc, gBlend, scr, 128, DX_GRAPH_BLEND_NORMAL);
			chk("Normal ratio128 px0", 0, 0, 0xFFA47259, 2);
			ClearDrawScreen();
			GraphBlendBlt(gSrc, gBlend, scr, 255, DX_GRAPH_BLEND_RGBA_SELECT_MIX, DX_RGBA_SELECT_BLEND_R, DX_RGBA_SELECT_SRC_G, DX_RGBA_SELECT_SRC_INV_B, DX_RGBA_SELECT_SRC_A);
			chk("RgbaSelectMix px0", 0, 0, 0xFF8064CD, 2);

			// ---- 追加の確認：期待値は、本家の hlsl の式から計算した値( 本家を実際に動かした値ではない )----
			{
				// テスト用の画像( 実行時に書き出して、終わりに消す )。RGBA は channels = 4
				const unsigned char pxS6[24] = { 200,100,50,255,  0,0,0,255,  64,64,64,255,  255,128,0,255,  200,100,50,255,  200,100,50,255 }; // 6x1 RGBA 元( RGB だと、黒が透過色になる )
				const unsigned char pxB6[24] = { 128,128,128,255,  255,255,255,255,  0,0,0,255,  1,1,1,255,  255,255,255,255,  64,64,64,255 }; // 6x1 RGBA ブレンド
				const unsigned char pxSA[8] = { 200,100,50,128,  255,0,0,255 };                                                     // 2x1 RGBA 元
				const unsigned char pxBA[8] = { 50,100,200,128,  0,0,255,0 };                                                       // 2x1 RGBA ブレンド
				const unsigned char pxMap[16] = { 255,0,0,255,  0,0,255,255,  0,255,0,255,  0,255,0,255 };                         // 2x2 RGBA( 1行目：赤、青。2行目：緑、緑 )
				const unsigned char pxGS[12] = { 0,0,0,255,  255,255,255,128,  128,128,128,255 };                                  // 3x1 RGBA( 黒、白α128、灰 )
				unsigned char pxGauss[39] = { 0 };                                                                                  // 13x1( 中央 x=6 だけ白 )
				pxGauss[18] = 255; pxGauss[19] = 255; pxGauss[20] = 255;
				const unsigned char pxYuv2[6] = { 130,100,170,  130,0,128 };                                                        // 2x1 YUV
				const unsigned char pxY4[12] = { 130,0,0,  130,0,0,  130,0,0,  200,0,0 };                                           // 4x1 Y
				const unsigned char pxUV2[6] = { 100,170,0,  200,60,0 };                                                            // 2x1 UV( U = R、V = G )
				const unsigned char pxUV4[12] = { 100,170,0,  200,60,0,  0,128,0,  0,64,0 };                                        // 4x1 UV( 右半分は α用 )
				const unsigned char pxPS[4] = { 100,50,20,200 };                                                                    // 1x1 RGBA 乗算済みとして扱う
				const unsigned char pxPB[4] = { 60,30,90,120 };                                                                     // 1x1 RGBA 乗算済みとして扱う
				enum { iS6, iB6, iSA, iBA, iMap, iGS, iGauss, iYuv2, iY4, iUV2, iUV4, iPS, iPB, iCount };
				struct XImg { const char* path; int w; int h; int ch; const unsigned char* px; };
				const XImg ximgs[iCount] =
				{
					{ "test\\tmp_x_s6.png", 6, 1, 4, pxS6 }, { "test\\tmp_x_b6.png", 6, 1, 4, pxB6 },
					{ "test\\tmp_x_sa.png", 2, 1, 4, pxSA }, { "test\\tmp_x_ba.png", 2, 1, 4, pxBA },
					{ "test\\tmp_x_map.png", 2, 2, 4, pxMap }, { "test\\tmp_x_gs.png", 3, 1, 4, pxGS },
					{ "test\\tmp_x_gauss.png", 13, 1, 3, pxGauss }, { "test\\tmp_x_yuv2.png", 2, 1, 3, pxYuv2 },
					{ "test\\tmp_x_y4.png", 4, 1, 3, pxY4 }, { "test\\tmp_x_uv2.png", 2, 1, 3, pxUV2 },
					{ "test\\tmp_x_uv4.png", 4, 1, 3, pxUV4 }, { "test\\tmp_x_ps.png", 1, 1, 4, pxPS },
					{ "test\\tmp_x_pb.png", 1, 1, 4, pxPB }
				};
				bool xWritten = true;
				for (int i = 0; i < iCount; i++) xWritten = WriteTestPng(ximgs[i].path, ximgs[i].w, ximgs[i].h, ximgs[i].ch, ximgs[i].px) && xWritten;
				int xh[iCount];
				bool xLoaded = true;
				for (int i = 0; i < iCount; i++) { xh[i] = LoadGraph(ximgs[i].path); if (xh[i] < 0) xLoaded = false; }
				const int scrA = MakeScreen(32, 32, TRUE); // アルファありの画面( αの確認用 )
				ret("extra PNGs written / loaded", (xWritten && xLoaded && scrA >= 0) ? 1 : 0, 1);

				// アルファは GetPixel で読めない( 上位は常に FF )。黒い画面に ALPHA で重ねて、「色 x α」の値で確かめる
				auto chkA = [&](const char* name, int src, int x, int y, unsigned int expected)
				{
					SetDrawScreen(scr);
					ClearDrawScreen();
					SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
					DrawGraph(0, 0, src, TRUE);
					SetDrawBlendMode(DX_BLENDMODE_NOBLEND, 0);
					const unsigned int a = expected >> 24;
					unsigned int e = 0xFF000000u;
					for (int s = 0; s < 24; s += 8) e |= ((((expected >> s) & 255u) * a + 127u) / 255u) << s;
					chk(name, x, y, e, 3); // 表示の期待値は、色 x α にしたもの
					SetDrawScreen(src);
				};

				// TwoColor：しきい値と等しいとき( 暗い側 )。gBlk の左端は白、その隣は黒。しきい値 0
				SetDrawScreen(scr);
				ClearDrawScreen();
				GraphFilterBlt(gBlk, scr, DX_GRAPH_FILTER_TWO_COLOR, 0, GetColor(0, 0, 255), 255, GetColor(255, 255, 0), 255);
				chk("TwoColor above px0", 0, 0, 0xFFFFFF00, 1); chk("TwoColor equal px1", 1, 0, 0xFF0000FF, 1);

				// Level：境界。下限 50、上限 200。R は上限ちょうどで 255、B は下限ちょうどで 0。G は途中( 約 84 )。2画素目は下限未満で黒
				ClearDrawScreen();
				GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_LEVEL, 50, 200, 100, 0, 255);
				chk("Level edges px0", 0, 0, 0xFFFF5400, 2); chk("Level below-min px1", 1, 0, 0xFF000000, 1);

				// 覆い焼き・焼き込み・ソフトライト( 6画素 )
				const unsigned int expDodge[6] = { 0xFFFFC964, 0xFFFFFFFF, 0xFF404040, 0xFFFF8000, 0xFFFFFFFF, 0xFFFF8643 };
				const unsigned int expBurn[6] = { 0xFF910000, 0xFF000000, 0xFF000000, 0xFFFF0000, 0xFFC86432, 0xFF240000 };
				const unsigned int expSoft[6] = { 0xFFC86432, 0xFF000000, 0xFF101010, 0xFFFF4100, 0xFFE2A071, 0xFFB13F16 };
				const struct { const char* name; int type; const unsigned int* exp; } blends[3] =
				{ { "Dodge", DX_GRAPH_BLEND_DODGE, expDodge }, { "Burn", DX_GRAPH_BLEND_BURN, expBurn }, { "SoftLight", DX_GRAPH_BLEND_SOFTLIGHT, expSoft } };
				for (int b = 0; b < 3; b++)
				{
					ClearDrawScreen();
					ret(blends[b].name, GraphBlendBlt(xh[iS6], xh[iB6], scr, 255, blends[b].type), 0);
					for (int x = 0; x < 6; x++)
					{
						char nm[48];
						snprintf(nm, sizeof(nm), "%s px%d", blends[b].name, x);
						chk(nm, x, 0, blends[b].exp[x], 2);
					}
				}

				// ガウス：黒の中の白1画素。中央からの距離 0〜6 の値。左右が同じになること
				ClearDrawScreen();
				ret("Gauss spread", GraphFilterBlt(xh[iGauss], scr, DX_GRAPH_FILTER_GAUSS, 8, 100), 0);
				const unsigned int gv[7] = { 0xFF666666, 0xFF1F1F1F, 0xFF1F1F1F, 0xFF070707, 0xFF070707, 0xFF010101, 0xFF010101 };
				for (int d = 0; d <= 6; d++)
				{
					char nm[48];
					snprintf(nm, sizeof(nm), "Gauss right +%d", d);
					chk(nm, 6 + d, 0, gv[d], 2);
					if (d > 0) { snprintf(nm, sizeof(nm), "Gauss left -%d", d); chk(nm, 6 - d, 0, gv[d], 2); }
				}

				// YUV → RGB( 通常 )：2画素
				ClearDrawScreen();
				ret("YuvToRgb", GraphFilterBlt(xh[iYuv2], scr, DX_GRAPH_FILTER_YUV_TO_RGB), 0);
				chk("YuvToRgb px0", 0, 0, 0xFFC96D4D, 2); chk("YuvToRgb px1", 1, 0, 0xFF86B600, 2);

				// Y2UV1：UV 画像が Y 画像の半分の幅。位置の計算の確認( 中間の2つは補間 )
				ClearDrawScreen();
				ret("Y2UV1ToRgb", GraphFilterBlt(xh[iY4], scr, DX_GRAPH_FILTER_Y2UV1_TO_RGB, xh[iUV2]), 0);
				chk("Y2UV1 px0", 0, 0, 0xFFC96D4D, 2); chk("Y2UV1 px1", 1, 0, 0xFF9D7A80, 3);
				chk("Y2UV1 px2", 2, 0, 0xFF4593E5, 3); chk("Y2UV1 px3", 3, 0, 0xFF6BF1FF, 2);

				// ---- アルファありの画面 ----
				SetDrawScreen(scrA);

				// YUV → RGB( RRA )：出力は幅が半分。αは右半分から求める
				ClearDrawScreen();
				ret("YuvToRgbRRA", GraphFilterBlt(xh[iYuv2], scrA, DX_GRAPH_FILTER_YUV_TO_RGB_RRA), 0);
				chkA("YuvToRgbRRA px0 (A=134)", scrA, 0, 0, 0x86C96D4D);

				// Y2UV1 RRA：UV 画像の右半分がα用
				ClearDrawScreen();
				ret("Y2UV1ToRgbRRA", GraphFilterBlt(xh[iY4], scrA, DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA, xh[iUV4]), 0);
				chkA("Y2UV1RRA px0 (A=134)", scrA, 0, 0, 0x86C96D4D); chkA("Y2UV1RRA px1 (A=113)", scrA, 1, 0, 0x71199FFF);

				// ADD_ALPHACH：合成αで割る。2画素目は、ブレンドのαが 0 なので元のまま
				ClearDrawScreen();
				ret("Blend AddAlphaCh", GraphBlendBlt(xh[iSA], xh[iBA], scrA, 255, DX_GRAPH_BLEND_ADD_ALPHACH), 0);
				chkA("AddAlphaCh px0 (A=192)", scrA, 0, 0, 0xC0A785A7); chkA("AddAlphaCh px1", scrA, 1, 0, 0xFFFF0000);

				// GradientMap：マップの1行目を読む。結果のαに元のαを掛ける
				ClearDrawScreen();
				ret("GradientMap", GraphFilterBlt(xh[iGS], scrA, DX_GRAPH_FILTER_GRADIENT_MAP, xh[iMap], FALSE), 0);
				chkA("GradientMap px0 (black)", scrA, 0, 0, 0xFFFF0000); chkA("GradientMap px1 (white a128)", scrA, 1, 0, 0x800000FF);
				chkA("GradientMap px2 (gray)", scrA, 2, 0, 0xFF7F0080);

				// RgbaSelectMix( 乗算済みアルファ )：色を戻してから選び、最後にαを掛ける
				ClearDrawScreen();
				ret("PMA RgbaSelectMix", GraphBlendBlt(xh[iPS], xh[iPB], scrA, 255, DX_GRAPH_BLEND_PMA_RGBA_SELECT_MIX,
					DX_RGBA_SELECT_BLEND_R, DX_RGBA_SELECT_SRC_G, DX_RGBA_SELECT_SRC_INV_B, DX_RGBA_SELECT_SRC_A), 0);
				chkA("PMA RgbaSelectMix px0", scrA, 0, 0, 0xC86432B4);

				// PremulAlpha：アルファありの画面で、αは変わらない
				ClearDrawScreen();
				ret("PremulAlpha (alpha screen)", GraphFilterBlt(gAlpha, scrA, DX_GRAPH_FILTER_PREMUL_ALPHA), 0);
				chkA("PremulAlpha A=80", scrA, 0, 0, 0x80808080);

				SetDrawScreen(scr);

				// BrightnessClip「塗りつぶさない」：クリップされた画素は、出力先が残る。2画素目は、そのまま
				const int clipModes[2] = { DX_BLENDMODE_NOBLEND, DX_BLENDMODE_ALPHA };
				const char* clipNames[2] = { "NOBLEND", "ALPHA" };
				for (int m = 0; m < 2; m++)
				{
					char nm[64];
					// 出力先が描画先の画面：あらかじめ青で塗っておく
					ClearDrawScreen();
					DrawBox(0, 0, 8, 8, 0x0000ff, TRUE);
					SetGraphFilterBltBlendMode(clipModes[m]);
					GraphFilterBlt(gSrc, scr, DX_GRAPH_FILTER_BRIGHT_CLIP, DX_CMP_GREATER, 100, FALSE);
					SetGraphFilterBltBlendMode(DX_BLENDMODE_NOBLEND);
					snprintf(nm, sizeof(nm), "ClipKeep screen %s px0 (kept)", clipNames[m]); chk(nm, 0, 0, 0xFF0000FF, 1);
					snprintf(nm, sizeof(nm), "ClipKeep screen %s px1", clipNames[m]); chk(nm, 1, 0, 0xFF0A141E, 1);

					// 出力先が普通の画像( MakeGraph )：先に反転した内容を入れておく
					GraphFilterBlt(gSrc, gPlain, DX_GRAPH_FILTER_INVERT);
					SetGraphFilterBltBlendMode(clipModes[m]);
					GraphFilterBlt(gSrc, gPlain, DX_GRAPH_FILTER_BRIGHT_CLIP, DX_CMP_GREATER, 100, FALSE);
					SetGraphFilterBltBlendMode(DX_BLENDMODE_NOBLEND);
					ClearDrawScreen();
					DrawGraph(10, 10, gPlain, FALSE);
					snprintf(nm, sizeof(nm), "ClipKeep image %s px0 (kept)", clipNames[m]); chk(nm, 10, 10, 0xFF379BCD, 2);
					snprintf(nm, sizeof(nm), "ClipKeep image %s px1", clipNames[m]); chk(nm, 11, 10, 0xFF0A141E, 1);
				}

				for (int i = 0; i < iCount; i++) { DeleteGraph(xh[i]); std::remove(ximgs[i].path); }
				DeleteGraph(scrA);
				SetDrawScreen(scr);
			}

			// 元と先が同じ画像( GraphFilter )：gSrc を反転して書き戻し、描いて確認
			ClearDrawScreen();
			ret("GraphFilter( same image )", GraphFilter(gSrc, DX_GRAPH_FILTER_INVERT), 0);
			DrawGraph(20, 20, gSrc, FALSE);
			chk("same image invert px0", 20, 20, 0xFF379BCD, 2);

			// ---- 不正な指定 ----
			ret("Filter bad handle", GraphFilter(-1, DX_GRAPH_FILTER_MONO, 0, 0), -1);
			ret("Filter bad type", GraphFilter(gSrc, 99), -1);
			ret("Filter SSAO (unsupported)", GraphFilter(gSrc, DX_GRAPH_FILTER_SSAO), -1);
			ret("Blend bad type", GraphBlend(gSrc, gBlend, 255, 99), -1);

			// ---- ブレンド画像( SetBlendGraph、DrawBlendGraph )：gWipe は、左が α0、右が α255( 赤成分が α )----
			ClearDrawScreen();
			SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
			ret("DrawBlendGraph border255", DrawBlendGraph(0, 0, gWhite, TRUE, gWipe, 255, 0), 0);
			chk("Wipe 255: left drawn", 0, 0, 0xFFFFFFFF, 1); chk("Wipe 255: right hidden", 1, 0, 0xFF000000, 1);
			ClearDrawScreen();
			DrawBlendGraph(0, 0, gWhite, TRUE, gWipe, 0, 0);
			chk("Wipe 0: left hidden", 0, 0, 0xFF000000, 1);
			ClearDrawScreen();
			DrawGraph(0, 0, gWhite, TRUE); // DrawBlendGraph のあとは、設定が元に戻っている( ブレンドされない )
			chk("after DrawBlendGraph: normal", 1, 0, 0xFFFFFFFF, 1);
			ClearDrawScreen();
			ret("SetBlendGraphParam ALPHA", SetBlendGraphParam(gWipe, DX_BLENDGRAPHTYPE_ALPHA), 0);
			DrawGraph(0, 0, gWhite, TRUE);
			chk("AlphaType: left hidden", 0, 0, 0xFF000000, 1); chk("AlphaType: right drawn", 1, 0, 0xFFFFFFFF, 1);
			// 起点座標( 画面基準で x=1 に置くと、画面の x=0 も x=1 も、ブレンド画像の左端( α0 )に当たる )
			ClearDrawScreen();
			SetBlendGraphPositionMode(DX_BLENDGRAPH_POSMODE_SCREEN);
			SetBlendGraphPosition(1, 0);
			DrawGraph(0, 0, gWhite, TRUE);
			chk("Position: x=0 hidden", 0, 0, 0xFF000000, 1); chk("Position: x=1 hidden", 1, 0, 0xFF000000, 1);
			SetBlendGraphPosition(0, 0);
			SetBlendGraphPositionMode(DX_BLENDGRAPH_POSMODE_DRAWGRAPH);
			ret("SetBlendGraphParam(-1)", SetBlendGraphParam(-1, DX_BLENDGRAPHTYPE_NORMAL), 0);
			ClearDrawScreen();
			DrawGraph(0, 0, gWhite, TRUE);
			chk("blend graph cleared", 0, 0, 0xFFFFFFFF, 1);
			ret("SetBlendGraphPositionMode(bad)", SetBlendGraphPositionMode(9), -1);

			DeleteGraph(gSrc); DeleteGraph(gBlend); DeleteGraph(gAlpha); DeleteGraph(gBlk); DeleteGraph(gWhite); DeleteGraph(gWipe);
			DeleteGraph(gPlain); DeleteGraph(scr);
			std::remove("test\\tmp_f_src.png"); std::remove("test\\tmp_f_blend.png"); std::remove("test\\tmp_f_alpha.png");
			std::remove("test\\tmp_f_blk.png"); std::remove("test\\tmp_f_white.png"); std::remove("test\\tmp_f_wipe.png");
			SetDrawMode(DX_DRAWMODE_BILINEAR); // 確認用の画面の設定に戻す
			SetDrawBlendMode(savedBlendMode, savedBlendParam);
		}

		SetDrawScreen(screenHandle);
		ClearDrawScreen();
		DrawBox(0, 0, 256, 256, 0xff0000, TRUE); // screenHandleに描く
		if (pixelTest)
		{
			// ---- GetPixel の確認(MakeScreenの画面)：期待値と一致すれば OK ----
			SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
			DrawBox(0, 0, 256, 256, 0xff0000, TRUE);
			printf("GetPixel(screen 10,10)  = %08X (expected FFFF0000)\n", GetPixel(10, 10));
			printf("GetPixel(screen 256,0)  = %08X (expected FFFFFFFF)\n", GetPixel(256, 0));
			// SetBackgroundColor の確認：色を変えて ClearDrawScreen すると、その色になる。確認後は黒に戻す
			SetBackgroundColor(255, 0, 255);
			ClearDrawScreen();
			printf("GetPixel(screen bg)     = %08X (expected FFFF00FF, SetBackgroundColor(255,0,255))\n", GetPixel(10, 10));
			SetBackgroundColor(0, 0, 0);
		}

		SetDrawScreen(DX_SCREEN_BACK);
		ClearDrawScreen();
		DrawGraph(100, 100, screenHandle, TRUE); // screenHandleを普通の画像として描画

		ClearDrawScreen();
		SetDrawBlendMode(DX_BLENDMODE_ALPHA, 128);
		DrawBox(100, 100, 300, 200, 0xff0000, TRUE);
		DrawBox(200, 150, 400, 250, 0xaf0000, TRUE);
		DrawBox(400, 200, 600, 300, 0x6f0000, TRUE);
		DrawCircle(500, 300, 80, 0x00ff00, TRUE);

		DrawRotaGraph(300, 300, 1.0, 3.14159265 / 4.0, grhandle, TRUE); // 画像中心を(300,300)に置き、45度回転

		// ---- 入力の確認（描画）----
		unsigned int inputColor = 0x808080;
		if (buttons & MOUSE_INPUT_LEFT)   inputColor |= 0xff0000;
		if (buttons & MOUSE_INPUT_RIGHT)  inputColor |= 0x0000ff;
		if (buttons & MOUSE_INPUT_MIDDLE) inputColor |= 0x00ff00;
		DrawCircle(mouseX, mouseY, 24, inputColor, TRUE);
		DrawLine(mouseX - 40, mouseY, mouseX + 40, mouseY, 0xffffff);
		DrawLine(mouseX, mouseY - 40, mouseX, mouseY + 40, 0xffffff);
		int bar = wheelPos * 5;						// ホイールの積算量（上方向が正）。右端に表示する
		if (bar > 120) bar = 120;
		if (bar < -120) bar = -120;
		DrawBox(1244, 300 - (bar > 0 ? bar : 0), 1268, 300 - (bar < 0 ? bar : 0), 0xffff00, TRUE);
		DrawLine(1238, 300, 1274, 300, 0xffffff);

		// ---- 描画バッチの確認（右上）：三角形・線・画像を交互に描く。10組すべてが欠けずに並べば正常 ----
		for (int i = 0; i < 10; i++)
		{
			const int bx = 700 + i * 57;
			DrawCircle(bx, 70, 24, 0x00ffff, TRUE);
			DrawLine(bx - 24, 40, bx + 24, 100, 0xffffff);
			DrawBox(bx - 18, 120, bx + 18, 150, 0xffa000, TRUE);
			DrawRotaGraph(bx, 200, 0.4, 0.0, grhandle, TRUE);
		}

		// ---- AAの確認（下）：左から
		//   通常の線、AAの線(細)、AAの線(太)、通常の円、AAの円、AAの円の輪郭、AAの楕円、AAの三角形、AAの四角の輪郭
		// AAのほうが、斜めの線や円の縁が滑らかなら正常 ----
		DrawLine(30, 450, 130, 690, 0xffffff);
		DrawLineAA(150, 450, 250, 690, 0xffffff, 1.0f);
		DrawLineAA(270, 450, 370, 690, 0xffffff, 5.0f);
		DrawCircle(470, 570, 65, 0x00ffff, TRUE);
		DrawCircleAA(620, 570, 65, 64, 0x00ffff, TRUE);
		DrawCircleAA(770, 570, 65, 64, 0x00ffff, FALSE, 6.0f);
		DrawOvalAA(940, 570, 70, 45, 64, 0xffff00, TRUE);
		DrawTriangleAA(1040, 690, 1100, 450, 1160, 690, 0xff80ff, TRUE);
		DrawBoxAA(1180.5f, 450.5f, 1260.5f, 690.5f, 0x80ff80, FALSE, 3.0f);

		// ---- GetPixel の確認(裏画面)：4キーで実行。結果をコンソールに出す。期待値と一致すれば OK ----
		// ( 背景の確認は、マウスの円が (650,705) にかかっていない状態で行う )
		if (pixelTest)
		{
			SetDrawBlendMode(DX_BLENDMODE_ALPHA, 255);
			DrawBox(1160, 250, 1230, 300, 0x336699, TRUE);
			printf("GetPixel(1195,275)      = %08X (expected FF336699)\n", GetPixel(1195, 275));
			printf("GetPixel(650,705) bg    = %08X (expected FF000000)\n", GetPixel(650, 705));
			printf("GetPixel(-1,0)          = %08X (expected FFFFFFFF)\n", GetPixel(-1, 0));
			printf("GetPixel(1280,0)        = %08X (expected FFFFFFFF)\n", GetPixel(1280, 0));
			printf("GetPixel(0,720)         = %08X (expected FFFFFFFF)\n", GetPixel(0, 720));
			// GetPixel のあとも描画を続けられること：ここで描いた四角が、画面にも出て、読み戻せる
			DrawBox(1160, 310, 1230, 360, 0x996633, TRUE);
			printf("GetPixel(1195,335)      = %08X (expected FF996633, drawn after GetPixel)\n", GetPixel(1195, 335));
			// ---- その他画面操作の確認：期待値と一致すれば OK ----
			printf("GetColor(255,128,0)    = %06X (expected FF8000)\n", GetColor(255, 128, 0));
			printf("GetColor(300,-5,7)     = %06X (expected FF0007)\n", GetColor(300, -5, 7));
			{
				int sx = 0, sy = 0, cb = 0;
				const int r = GetScreenState(&sx, &sy, &cb);
				printf("GetScreenState         = %d, %dx%d, %dbit (expected 0, 1280x720, 32bit)\n", r, sx, sy, cb);
			}
			printf("ClearDrawScreenZBuffer = %d (expected 0)\n", ClearDrawScreenZBuffer());
			const int fs1 = SetFullScreenResolutionMode(DX_FSRESOLUTIONMODE_NATIVE);
			const int fs2 = SetFullScreenScalingMode(DX_FSSCALINGMODE_NEAREST, TRUE);
			const int fs3 = SetFullSceneAntiAliasingMode(4, 2);
			printf("FullScreen setters     = %d %d %d (expected 0 0 0)\n", fs1, fs2, fs3);

			// ---- SetDrawArea の確認：範囲の外には描かれない。x2、y2 は範囲に含まない ----
			// ( マウスの円が、(650..850, 300..450) と (900..1000, 330..430) にかかっていない状態で行う )
			SetDrawArea(700, 330, 800, 420);
			DrawBox(650, 300, 850, 450, 0x00ff00, TRUE);
			printf("GetPixel(750,375) in    = %08X (expected FF00FF00)\n", GetPixel(750, 375));
			printf("GetPixel(700,330) edge  = %08X (expected FF00FF00, left-top is inside)\n", GetPixel(700, 330));
			printf("GetPixel(799,419) edge  = %08X (expected FF00FF00, last pixel inside)\n", GetPixel(799, 419));
			printf("GetPixel(699,375) out   = %08X (expected FF000000)\n", GetPixel(699, 375));
			printf("GetPixel(800,375) out   = %08X (expected FF000000, right-bottom is outside)\n", GetPixel(800, 375));
			printf("GetPixel(750,420) out   = %08X (expected FF000000)\n", GetPixel(750, 420));
			// GetPixel のあとも、範囲が保たれていること
			DrawBox(650, 300, 850, 450, 0x0000ff, TRUE);
			printf("GetPixel(750,375) in    = %08X (expected FF0000FF, after GetPixel)\n", GetPixel(750, 375));
			printf("GetPixel(675,375) out   = %08X (expected FF000000, still clipped)\n", GetPixel(675, 375));
			// 面積0の範囲では、何も描かれない
			SetDrawArea(950, 380, 950, 420);
			DrawBox(900, 330, 1000, 430, 0xff0000, TRUE);
			printf("GetPixel(950,400) zero  = %08X (expected FF000000)\n", GetPixel(950, 400));
			// 範囲を戻すと、全体に描ける
			SetDrawArea(0, 0, 1280, 720);
			DrawBox(1160, 370, 1230, 420, 0x339966, TRUE);
			printf("GetPixel(1195,395)      = %08X (expected FF339966, area restored)\n", GetPixel(1195, 395));
		}

		// ---- LoadGraphScreen の確認：5キーで実行。画像が1フレームだけ、(900,500) に出る ----
		if (graphTest)
		{
			printf("LoadGraphScreen        = %d (expected 0)\n", LoadGraphScreen(900, 500, "test\\glass_walk1.png", TRUE));
			printf("LoadGraphScreen(none)  = %d (expected -1)\n", LoadGraphScreen(0, 0, "test\\no_such_file.png", TRUE));
		}

		// ---- 文字( 幅、描画、フォント )の確認は、main2.cpp に分けた ----

		ScreenFlip();
	}

	DX12Lib_End();
	return 0;
}



