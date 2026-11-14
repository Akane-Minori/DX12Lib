#pragma once
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

// ------------------------------------------------------------------------------------------------
// 休止・再開できるスレッド
// 本家 DxThread の Thread_Create / Thread_Suspend / Thread_Resume を std::thread で再現する
//
// ・SuspendableThread_Start で作られたスレッドは、関数を実行する前に、まず自分で休止する
// ・SuspendableThread_Suspend は、そのスレッド自身だけが呼べる
// ・SuspendableThread_Resume は、休止中のスレッドなら再開して 1、休止していなければ 0 を返す
// ・SuspendableThread を破棄する前に、必ず SuspendableThread_Join を呼ぶこと
//   （スレッドが動いたまま std::thread が破棄されると、プログラムが異常終了する）
// ------------------------------------------------------------------------------------------------

// スレッドの優先度
enum SuspendableThreadPriority
{
    SUSPENDABLE_THREAD_PRIORITY_NORMAL,
    SUSPENDABLE_THREAD_PRIORITY_BELOW_NORMAL,
};

// スレッドの情報（メンバは直接触らず、下の関数を通して使う）
struct SuspendableThread
{
    std::thread Thread;
    std::mutex Mutex;
    std::condition_variable SuspendedCondition;     // 休止に入ったことを知らせる
    std::condition_variable ResumeCondition;        // 再開を知らせる
    bool Suspended = false;                         // 休止中か（Suspend の中にいる間だけ true）
    bool ResumeRequested = false;                   // 再開が要求されたか
};

// スレッドを作る。新しいスレッドが最初の休止に入ってから戻る
// 成功で 0、作成済み・関数が空の場合は -1
// （std::thread の作成に失敗した場合は、例外を捕まえないので異常終了する）
int SuspendableThread_Start(SuspendableThread* Thread, std::function<void()> Function);

// 自分自身を休止する。Resume されるまで戻らない（そのスレッド自身から呼ぶ）
void SuspendableThread_Suspend(SuspendableThread* Thread);

// 休止中なら再開して 1、休止していなければ 0
int SuspendableThread_Resume(SuspendableThread* Thread);

// スレッドの終了を待つ（そのスレッド自身からは呼ばない）
void SuspendableThread_Join(SuspendableThread* Thread);

// 作成済みで、まだ Join していなければ 1、そうでなければ 0
int SuspendableThread_IsValid(SuspendableThread* Thread);

// 休止中なら 1、そうでなければ 0
int SuspendableThread_IsSuspended(SuspendableThread* Thread);

// スレッドのIDを取得する（作成前、Join 後は std::thread::id() と等しい）
std::thread::id SuspendableThread_GetId(SuspendableThread* Thread);

// 優先度を設定する。Windows 以外では何もしない
void SuspendableThread_SetPriority(SuspendableThread* Thread, SuspendableThreadPriority Priority);
