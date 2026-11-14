#include "async_load_internal.h"
#include <utility>
#ifdef _WIN32
#include <windows.h>
#endif

// ------------------------------------------------------------------------------------------------
// スレッドを作る
// ------------------------------------------------------------------------------------------------
int SuspendableThread_Start(SuspendableThread* Thread, std::function<void()> Function)
{
    if (Thread->Thread.joinable() || !Function)
    {
        return -1;
    }

    {
        std::lock_guard<std::mutex> lock(Thread->Mutex);
        Thread->Suspended = false;
        Thread->ResumeRequested = false;
    }

    // 本家と同じく、関数を実行する前に、まず自分で休止する
    Thread->Thread = std::thread([Thread, Func = std::move(Function)]()
    {
        SuspendableThread_Suspend(Thread);
        Func();
    });

    // 新しいスレッドが休止に入るまで待つ（本家は呼び出し側が少し眠って待っていた）
    std::unique_lock<std::mutex> lock(Thread->Mutex);
    Thread->SuspendedCondition.wait(lock, [Thread] { return Thread->Suspended; });
    return 0;
}

// ------------------------------------------------------------------------------------------------
// 自分自身を休止する
// ------------------------------------------------------------------------------------------------
void SuspendableThread_Suspend(SuspendableThread* Thread)
{
    std::unique_lock<std::mutex> lock(Thread->Mutex);
    Thread->Suspended = true;
    Thread->ResumeRequested = false;
    Thread->SuspendedCondition.notify_all();
    Thread->ResumeCondition.wait(lock, [Thread] { return Thread->ResumeRequested; });
}

// ------------------------------------------------------------------------------------------------
// 休止中のスレッドを再開する
// ------------------------------------------------------------------------------------------------
int SuspendableThread_Resume(SuspendableThread* Thread)
{
    std::lock_guard<std::mutex> lock(Thread->Mutex);
    if (!Thread->Suspended)
    {
        return 0;
    }
    // 再開の要求と同時に休止中でなくする（続けて Resume しても 0 になる）
    Thread->Suspended = false;
    Thread->ResumeRequested = true;
    Thread->ResumeCondition.notify_one();
    return 1;
}

// ------------------------------------------------------------------------------------------------
// スレッドの終了を待つ
// ------------------------------------------------------------------------------------------------
void SuspendableThread_Join(SuspendableThread* Thread)
{
    if (Thread->Thread.joinable())
    {
        Thread->Thread.join();
    }
}

int SuspendableThread_IsValid(SuspendableThread* Thread)
{
    return Thread->Thread.joinable() ? 1 : 0;
}

int SuspendableThread_IsSuspended(SuspendableThread* Thread)
{
    std::lock_guard<std::mutex> lock(Thread->Mutex);
    return Thread->Suspended ? 1 : 0;
}

std::thread::id SuspendableThread_GetId(SuspendableThread* Thread)
{
    return Thread->Thread.get_id();
}

// ------------------------------------------------------------------------------------------------
// 優先度を設定する（Windows のみ）
// ------------------------------------------------------------------------------------------------
void SuspendableThread_SetPriority(SuspendableThread* Thread, SuspendableThreadPriority Priority)
{
#ifdef _WIN32
    if (!Thread->Thread.joinable())
    {
        return;
    }
    const int winPriority = (Priority == SUSPENDABLE_THREAD_PRIORITY_BELOW_NORMAL) ? THREAD_PRIORITY_BELOW_NORMAL : THREAD_PRIORITY_NORMAL;
    SetThreadPriority(Thread->Thread.native_handle(), winPriority);
#else
    (void)Thread;
    (void)Priority;
#endif
}
