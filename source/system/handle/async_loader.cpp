#include "async_loader_internal.h"
#include "handle.h"
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <new>
#include <utility>

typedef std::chrono::steady_clock AsyncClock;

// ------------------------------------------------------------------------------------------------
// データ
//   全ての共有データは、g_AsyncLoader.Lock（1つの std::mutex）で保護する
//   「〜_Locked」という名前の関数は、ロックを取得済みの状態で呼ぶ
//   ジョブの関数とメインスレッド依頼の関数は、ロックの外で実行する
// ------------------------------------------------------------------------------------------------

// ジョブ 1 つ
struct AsyncJob
{
    int Id = 0;                                     // 登録順に増える番号
    bool Run = false;                               // 実行を開始しているか
    bool Detached = false;                          // 実行中に取り消され、ジョブ表から外れているか（解放はワーカーが行う）
    std::atomic<int>* DeleteOneSetAddr = nullptr;   // 削除時に 1 を書き込む先（通常 nullptr）
    std::function<void()> Function;                 // 実行する関数
};

// メインスレッドへの依頼 1 つ（依頼したワーカーのスタック上に置く）
struct AsyncMainThreadRequest
{
    std::function<int()> Function;
    int ThreadNo = -1;                              // 依頼したワーカーの番号
    int Result = 0;                                 // 実行結果
};

// ワーカー 1 本の状態
struct AsyncWorker
{
    SuspendableThread Thread;
    bool ExitFlag = false;                          // 終了したか
    bool JobFlag = false;                           // 仕事中か
    bool MainThreadRequest = false;                 // メインスレッドへ依頼を出していて、未完了か
    bool MainThreadRequestSuspend = false;          // 依頼のために眠っているか
    bool SuspendFlag = false;                       // 眠っているか（眠る側が立て、起こす側が倒す）
    AsyncClock::time_point SuspendStartTime;        // 眠った時刻
    AsyncJob* Job = nullptr;                        // 担当中のジョブ
};

struct AsyncLoaderData
{
    std::mutex Lock;

    bool InitializeFlag = false;
    std::thread::id MainThreadId;
    bool ThreadEndRequestFlag = false;

    int ThreadNum = 0;                              // 通常ワーカーの数（Setup 後は 32。0 なら未 Setup）
    int ThreadMaxResumeNum = 0;                     // 同時に動かすワーカー数の上限
    int ThreadResumeNum = 0;                        // 起きているワーカー数（眠る側が -1、起こす側が +1）
    AsyncWorker Thread[ASYNCLOAD_THREAD_MAXNUM + 1];    // 最後の 1 本が専用ワーカー

    std::deque<AsyncMainThreadRequest*> MainThreadRequests;
    int MainThreadRequestSuspendThreadNum = 0;      // 依頼待ちで眠っているワーカー数

    std::map<int, AsyncJob*> Jobs;                  // ジョブID の小さい順 = 古い順
    int NextJobId = 0;

    int MainThreadRunJobId = -1;                    // 専用ワーカーに処理させるジョブ
    bool MainThreadRunEnable = false;

    AsyncLoaderMessageFunction MessageFunction = nullptr;   // 待ちループで呼ぶメッセージ処理関数
};

static AsyncLoaderData g_AsyncLoader;

// 今のスレッドがワーカーなら、その番号。そうでなければ -1
static thread_local int t_WorkerNo = -1;

// ------------------------------------------------------------------------------------------------
// 内部の部品
// ------------------------------------------------------------------------------------------------

static bool IsMainThread_Locked()
{
    return std::this_thread::get_id() == g_AsyncLoader.MainThreadId;
}

// 眠っているワーカーを起こした側が行う記録（SuspendFlag を倒し、起きている数を増やす）
static void Worker_WakeUp_Locked(AsyncWorker* Worker)
{
    AsyncLoaderData& g = g_AsyncLoader;
    Worker->SuspendFlag = false;
    g.ThreadResumeNum++;
    if (Worker->MainThreadRequestSuspend)
    {
        Worker->MainThreadRequestSuspend = false;
        g.MainThreadRequestSuspendThreadNum--;
    }
}

// ジョブ表から外して、通知先があれば 1 を書く（解放はしない）
static void Job_Unlink_Locked(AsyncJob* Job)
{
    if (Job->DeleteOneSetAddr != nullptr)
    {
        Job->DeleteOneSetAddr->store(1);
    }
    g_AsyncLoader.Jobs.erase(Job->Id);
}

static int DeleteJob_Locked(int JobId, bool FromMainThread)
{
    AsyncLoaderData& g = g_AsyncLoader;

    std::map<int, AsyncJob*>::iterator it = g.Jobs.find(JobId);
    if (it == g.Jobs.end())
    {
        return -1;
    }

    AsyncJob* job = it->second;

    // メインスレッドからの取り消しで、実行中なら取り消せない
    if (FromMainThread && job->Run)
    {
        return -2;
    }

    Job_Unlink_Locked(job);
    if (job->Run)
    {
        // 実行中の関数を壊さないよう、解放はワーカーが関数を終えてから行う
        job->Detached = true;
    }
    else
    {
        delete job;
    }
    return 0;
}

// メインスレッドへの依頼が済んだワーカーを、1 本だけ再開する（起きている数の上限は見ない）
static void ResumeRequestDoneWorker_Locked()
{
    AsyncLoaderData& g = g_AsyncLoader;
    const int total = g.ThreadNum + 1;

    for (int i = 0; i < total; i++)
    {
        AsyncWorker* w = &g.Thread[i];
        if (w->ExitFlag || !w->SuspendFlag || !w->JobFlag || !w->MainThreadRequestSuspend || w->MainThreadRequest)
        {
            continue;
        }
        if (SuspendableThread_Resume(&w->Thread) == 0)
        {
            continue;
        }
        Worker_WakeUp_Locked(w);
        break;
    }
}

// 眠っているワーカーを起こす（本家の ResumeASyncLoadThread）
//   AddNum : 起きている数の上限判定に足す数
static int ResumeThreads_Locked(int AddNum)
{
    AsyncLoaderData& g = g_AsyncLoader;

    // A：メインスレッドへの依頼が済んだワーカーを再開する
    ResumeRequestDoneWorker_Locked();

    if (g.ThreadResumeNum >= g.ThreadMaxResumeNum + AddNum)
    {
        return 0;
    }

    // B：新しく起こすワーカーを選ぶ
    int lastFailIndex = -1;
    int failCount = 0;
    for (;;)
    {
        int pick = -1;

        // 1. 仕事を持ったまま眠っているワーカーのうち、担当ジョブが最も古いもの
        for (int i = 0; i < g.ThreadNum; i++)
        {
            AsyncWorker* w = &g.Thread[i];
            if (w->ExitFlag || !w->SuspendFlag || !w->JobFlag || w->MainThreadRequest)
            {
                continue;
            }
            if (pick < 0 || w->Job->Id < g.Thread[pick].Job->Id)
            {
                pick = i;
            }
        }

        // 2. なければ、最も長く眠っているワーカー
        if (pick < 0)
        {
            for (int i = 0; i < g.ThreadNum; i++)
            {
                AsyncWorker* w = &g.Thread[i];
                if (w->ExitFlag || !w->SuspendFlag || w->MainThreadRequest)
                {
                    continue;
                }
                if (pick < 0 || w->SuspendStartTime < g.Thread[pick].SuspendStartTime)
                {
                    pick = i;
                }
            }
        }

        // 3. それもなければ、終了処理中のときだけ専用ワーカーを選ぶ
        if (pick < 0)
        {
            if (!g.ThreadEndRequestFlag)
            {
                break;
            }
            pick = g.ThreadNum;
        }

        // 4. 再開できなければやり直す。同じワーカーで 3 回連続して失敗したら諦める
        //    （眠る印を立ててから実際に休止に入るまでの間は、再開できない）
        if (SuspendableThread_Resume(&g.Thread[pick].Thread) == 0)
        {
            if (pick == lastFailIndex)
            {
                failCount++;
            }
            else
            {
                lastFailIndex = pick;
                failCount = 1;
            }
            if (failCount >= 3)
            {
                break;
            }
            std::this_thread::yield();
            continue;
        }

        // 5. 成功
        Worker_WakeUp_Locked(&g.Thread[pick]);
        break;
    }

    return 0;
}

// ------------------------------------------------------------------------------------------------
// ワーカースレッド
// ------------------------------------------------------------------------------------------------
static void Worker_Main(int No)
{
    AsyncLoaderData& g = g_AsyncLoader;
    AsyncWorker* w = &g.Thread[No];
    const bool dedicated = (No == g.ThreadNum);     // メインスレッド依頼専用か
    t_WorkerNo = No;

    for (;;)
    {
        std::unique_lock<std::mutex> lock(g.Lock);

        if (g.ThreadEndRequestFlag)
        {
            break;
        }

        // 眠るか、ジョブを選ぶ（本家と違い、眠る条件の判定もロックの中で行う）
        bool sleep = false;
        AsyncJob* job = nullptr;
        if (dedicated)
        {
            if (!g.MainThreadRunEnable)
            {
                sleep = true;
            }
            else
            {
                std::map<int, AsyncJob*>::iterator it = g.Jobs.find(g.MainThreadRunJobId);
                if (it == g.Jobs.end())
                {
                    // 依頼されたジョブが既に無い
                    g.MainThreadRunEnable = false;
                    sleep = true;
                }
                else
                {
                    job = it->second;
                }
            }
        }
        else
        {
            if (g.Jobs.empty())
            {
                sleep = true;
            }
            else
            {
                // 未実行のジョブのうち、最も古い（ジョブIDが最小の）もの
                for (std::map<int, AsyncJob*>::iterator it = g.Jobs.begin(); it != g.Jobs.end(); ++it)
                {
                    if (!it->second->Run)
                    {
                        job = it->second;
                        break;
                    }
                }
                if (job == nullptr)
                {
                    // 全て実行中。別のワーカーに回して、自分は眠る
                    ResumeThreads_Locked(1);
                    sleep = true;
                }
            }
        }

        if (sleep)
        {
            w->SuspendFlag = true;
            w->SuspendStartTime = AsyncClock::now();
            g.ThreadResumeNum--;
            lock.unlock();
            SuspendableThread_Suspend(&w->Thread);
            continue;
        }

        job->Run = true;
        w->JobFlag = true;
        w->Job = job;
        lock.unlock();

        // ジョブの関数は、ロックの外で実行する
        job->Function();

        lock.lock();
        if (!job->Detached)
        {
            Job_Unlink_Locked(job);
        }
        delete job;
        w->JobFlag = false;
        w->Job = nullptr;
        if (dedicated)
        {
            g.MainThreadRunEnable = false;
        }
    }

    // 終了処理（ループを抜けると、ループ内のロックは解放されているので、取り直す）
    std::lock_guard<std::mutex> lock(g.Lock);
    w->ExitFlag = true;
    g.ThreadResumeNum--;
}

// ------------------------------------------------------------------------------------------------
// 初期化と終了
// ------------------------------------------------------------------------------------------------
int AsyncLoader_Initialize(std::thread::id MainThreadId)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);

    if (g.InitializeFlag)
    {
        return -1;
    }

    g.MainThreadId = MainThreadId;
    g.InitializeFlag = true;
    return 0;
}

int AsyncLoader_Setup(int ProcessorNum)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag)
    {
        return -1;
    }
    if (g.ThreadNum != 0)
    {
        return -1;
    }

    g.ThreadNum = ASYNCLOAD_THREAD_MAXNUM;

    // 同時に動かす数の上限を決める
    if (g.ThreadMaxResumeNum != 0)
    {
        // 事前に設定されていた値は 1〜ThreadNum に丸める（D5）
        if (g.ThreadMaxResumeNum < 1) g.ThreadMaxResumeNum = 1;
        if (g.ThreadMaxResumeNum > g.ThreadNum) g.ThreadMaxResumeNum = g.ThreadNum;
    }
    else
    {
        g.ThreadMaxResumeNum = ProcessorNum - 1;
        if (g.ThreadMaxResumeNum <= 0)
        {
            g.ThreadMaxResumeNum = 1;
        }
    }

    g.ThreadResumeNum = 0;
    g.ThreadEndRequestFlag = false;
    g.MainThreadRequests.clear();
    g.MainThreadRequestSuspendThreadNum = 0;
    g.MainThreadRunJobId = -1;
    g.MainThreadRunEnable = false;

    // 33 本（通常 32 本 + 専用 1 本）を作る。作られたスレッドは、まず自分で休止する
    for (int i = 0; i <= g.ThreadNum; i++)
    {
        AsyncWorker* w = &g.Thread[i];
        w->ExitFlag = false;
        w->JobFlag = false;
        w->MainThreadRequest = false;
        w->MainThreadRequestSuspend = false;
        w->Job = nullptr;

        if (SuspendableThread_Start(&w->Thread, [i]() { Worker_Main(i); }) != 0)
        {
            return -1;
        }
        SuspendableThread_SetPriority(&w->Thread, (i == g.ThreadNum) ? SUSPENDABLE_THREAD_PRIORITY_NORMAL : SUSPENDABLE_THREAD_PRIORITY_BELOW_NORMAL);

        w->SuspendFlag = true;
        w->SuspendStartTime = AsyncClock::now();
    }

    return 0;
}

int AsyncLoader_Close()
{
    AsyncLoaderData& g = g_AsyncLoader;

    {
        std::lock_guard<std::mutex> lock(g.Lock);
        if (!g.InitializeFlag || !IsMainThread_Locked())
        {
            return -1;
        }
        g.ThreadEndRequestFlag = true;
    }

    for (int i = 0; i <= ASYNCLOAD_THREAD_MAXNUM; i++)
    {
        AsyncWorker* w = &g.Thread[i];
        if (SuspendableThread_IsValid(&w->Thread) == 0)
        {
            continue;
        }

        // 終了するまで、依頼を処理しつつ、眠っているワーカーを起こして回る
        for (;;)
        {
            {
                std::lock_guard<std::mutex> lock(g.Lock);
                if (w->ExitFlag)
                {
                    break;
                }
            }

            AsyncLoader_ProcessMainThreadRequests();

            {
                std::lock_guard<std::mutex> lock(g.Lock);
                if (g.ThreadResumeNum == 0)
                {
                    ResumeThreads_Locked(0);
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        SuspendableThread_Join(&w->Thread);
    }

    std::lock_guard<std::mutex> lock(g.Lock);
    g.ThreadEndRequestFlag = false;
    g.ThreadNum = 0;
    return 0;
}

int AsyncLoader_Terminate()
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag)
    {
        return -1;
    }
    for (int i = 0; i <= ASYNCLOAD_THREAD_MAXNUM; i++)
    {
        if (SuspendableThread_IsValid(&g.Thread[i].Thread) != 0)
        {
            return -1;
        }
    }

    // キューに残っていたジョブを破棄する
    for (std::map<int, AsyncJob*>::iterator it = g.Jobs.begin(); it != g.Jobs.end(); ++it)
    {
        delete it->second;
    }
    g.Jobs.clear();
    g.MainThreadRequests.clear();

    g.NextJobId = 0;
    g.ThreadNum = 0;
    g.ThreadMaxResumeNum = 0;
    g.ThreadResumeNum = 0;
    g.MainThreadRequestSuspendThreadNum = 0;
    g.MainThreadRunJobId = -1;
    g.MainThreadRunEnable = false;
    g.MessageFunction = nullptr;
    g.MainThreadId = std::thread::id();
    g.InitializeFlag = false;
    return 0;
}

// 同時に動かすワーカー数の上限を設定する
//   Setup 前：値をそのまま保存し、Setup のときに 1〜32 に丸める（0 なら既定値）
//   Setup 後：1〜32 に丸めて、すぐ反映する
int SetASyncLoadThreadNum(int Num)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);

    if (g.ThreadNum == 0)
    {
        // Setup 前：そのまま保存して、Setup のときに丸める
        g.ThreadMaxResumeNum = Num;
    }
    else
    {
        if (Num < 1) Num = 1;
        if (Num > g.ThreadNum) Num = g.ThreadNum;
        g.ThreadMaxResumeNum = Num;
    }
    return 0;
}

// キューにあるジョブの数（実行中のものを含む）
int GetASyncLoadNum(void)
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return (int)g_AsyncLoader.Jobs.size();
}

// ------------------------------------------------------------------------------------------------
// ジョブ
// ------------------------------------------------------------------------------------------------
int AsyncLoader_AddJob(std::function<void()> Function)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag || !Function)
    {
        return -1;
    }

    // 満杯（D1：本家は return しない）
    if ((int)g.Jobs.size() >= ASYNCLOAD_JOB_MAXNUM)
    {
        return -1;
    }

    AsyncJob* job = new (std::nothrow) AsyncJob();
    if (job == nullptr)
    {
        return -1;
    }
    job->Id = g.NextJobId++;
    job->Function = std::move(Function);
    g.Jobs[job->Id] = job;

    // 眠っているワーカーを起こす
    ResumeThreads_Locked(0);
    return job->Id;
}

int AsyncLoader_DeleteJob(int JobId, int FromMainThread)
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return DeleteJob_Locked(JobId, FromMainThread != 0);
}

int AsyncLoader_MainThreadProcessJob(int JobId)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::unique_lock<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag || !IsMainThread_Locked())
    {
        return -1;
    }

    std::map<int, AsyncJob*>::iterator it = g.Jobs.find(JobId);
    if (it == g.Jobs.end())
    {
        return -1;
    }
    AsyncJob* job = it->second;

    if (job->Run)
    {
        // 既に実行中：終わって削除されるのを待つ
        std::atomic<int> done(0);
        job->DeleteOneSetAddr = &done;
        lock.unlock();

        while (done.load() == 0)
        {
            AsyncLoader_ProcessMainThreadRequests();
            std::this_thread::yield();
        }
        return 0;
    }

    // 専用ワーカーが無ければ、待っても終わらない
    if (g.ThreadNum == 0)
    {
        return -1;
    }
    AsyncWorker* dedicated = &g.Thread[g.ThreadNum];

    // まだ実行していない：専用ワーカーに実行させる
    job->Run = true;
    g.MainThreadRunJobId = JobId;
    g.MainThreadRunEnable = true;
    dedicated->SuspendFlag = false;
    g.ThreadResumeNum++;
    lock.unlock();

    // 専用ワーカーが再開するまで、Resume を繰り返す
    while (SuspendableThread_Resume(&dedicated->Thread) == 0)
    {
        std::this_thread::yield();
    }

    // 実行が終わるまで待つ（その間も、ワーカーからの依頼は処理する）
    // 本家と同じく、メッセージ処理関数が 0 以外を返したら（ウィンドウが閉じられたなど）、待つのをやめる
    for (;;)
    {
        {
            std::lock_guard<std::mutex> guard(g.Lock);
            if (!g.MainThreadRunEnable)
            {
                break;
            }
        }
        if (AsyncLoader_ProcessMessage() != 0)
        {
            break;
        }
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // 専用ワーカーが眠るまで待つ
    for (;;)
    {
        {
            std::lock_guard<std::mutex> guard(g.Lock);
            if (dedicated->SuspendFlag)
            {
                break;
            }
        }
        if (AsyncLoader_ProcessMessage() != 0)
        {
            break;
        }
        AsyncLoader_ProcessMainThreadRequests();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    return 0;
}

// ------------------------------------------------------------------------------------------------
// メインスレッドへの処理依頼
// ------------------------------------------------------------------------------------------------
int AsyncLoader_AddMainThreadRequest(std::function<int()> Function)
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::unique_lock<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag || !Function || t_WorkerNo < 0 || t_WorkerNo > g.ThreadNum)
    {
        return -1;
    }

    // 依頼キューの本来の上限（ワーカー数）で判定する（D4）
    if ((int)g.MainThreadRequests.size() >= g.ThreadNum + 1)
    {
        return -1;
    }

    AsyncWorker* w = &g.Thread[t_WorkerNo];

    AsyncMainThreadRequest request;
    request.Function = std::move(Function);
    request.ThreadNo = t_WorkerNo;
    request.Result = 0;

    w->MainThreadRequest = true;
    g.MainThreadRequests.push_back(&request);

    // 自分が眠る代わりに、別のワーカーを 1 本起こす
    ResumeThreads_Locked(1);

    // 眠る準備
    w->SuspendFlag = true;
    w->SuspendStartTime = AsyncClock::now();
    g.ThreadResumeNum--;
    w->MainThreadRequestSuspend = true;
    g.MainThreadRequestSuspendThreadNum++;

    lock.unlock();
    SuspendableThread_Suspend(&w->Thread);

    return request.Result;
}

int AsyncLoader_ProcessMainThreadRequests()
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::unique_lock<std::mutex> lock(g.Lock);

    if (!g.InitializeFlag || !IsMainThread_Locked())
    {
        return -1;
    }

    // 依頼がある場合のみ処理する
    if (!g.MainThreadRequests.empty())
    {
        const AsyncClock::time_point startTime = AsyncClock::now();
        while (!g.MainThreadRequests.empty())
        {
            // 開始から 2ms を超えたら、残りは次回へ持ち越す
            if (std::chrono::duration_cast<std::chrono::milliseconds>(AsyncClock::now() - startTime).count() > 2)
            {
                break;
            }

            AsyncMainThreadRequest* request = g.MainThreadRequests.front();
            g.MainThreadRequests.pop_front();
            const int threadNo = request->ThreadNo;

            // 依頼の関数は、ロックの外で実行する
            // （依頼したワーカーは、MainThreadRequest が倒れるまで、誰にも再開されない）
            lock.unlock();
            const int result = request->Function();
            lock.lock();

            request->Result = result;
            g.Thread[threadNo].MainThreadRequest = false;

            // 依頼したワーカーを再開する
            ResumeThreads_Locked(0);
        }
    }

    // データはあるのに動いているワーカーが少ない場合は、起こす
    const int dataNum = (int)g.Jobs.size();
    int runNum = g.ThreadMaxResumeNum - 1;
    if (runNum == 0)
    {
        runNum = 1;
    }
    if (runNum > dataNum)
    {
        runNum = dataNum;
    }
    if (dataNum != 0 && runNum > g.ThreadResumeNum)
    {
        for (int i = g.ThreadResumeNum; i < runNum; i++)
        {
            ResumeThreads_Locked(0);
        }
    }

    // 依頼が済んだのに、再開し損ねたワーカーがいれば再開する
    // （眠る印を立ててから実際に休止に入るまでの間に再開を試みると、失敗するため。
    //   起きているワーカーが多いと、上の処理では起こされない）
    ResumeRequestDoneWorker_Locked();

    return 0;
}

int AsyncLoader_IsMainThread()
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return IsMainThread_Locked() ? 1 : 0;
}

// ------------------------------------------------------------------------------------------------
// メッセージ処理関数の差し込み
// ------------------------------------------------------------------------------------------------
void AsyncLoader_SetMessageFunction(AsyncLoaderMessageFunction Function)
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    g_AsyncLoader.MessageFunction = Function;
}

int AsyncLoader_ProcessMessage()
{
    AsyncLoaderMessageFunction function = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
        function = g_AsyncLoader.MessageFunction;
    }

    // 関数は、ロックの外で呼ぶ（中で、このローダーの関数を呼ぶ可能性があるため）
    if (function == nullptr)
    {
        return 0;
    }
    return function();
}

// ------------------------------------------------------------------------------------------------
// 状態の取得
// ------------------------------------------------------------------------------------------------
int AsyncLoader_GetWorkerNum()
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return g_AsyncLoader.ThreadNum;
}

int AsyncLoader_GetMaxResumeNum()
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return g_AsyncLoader.ThreadMaxResumeNum;
}

int AsyncLoader_GetResumeNum()
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return g_AsyncLoader.ThreadResumeNum;
}

int AsyncLoader_GetSuspendedWorkerNum()
{
    AsyncLoaderData& g = g_AsyncLoader;
    std::lock_guard<std::mutex> lock(g.Lock);
    int count = 0;
    for (int i = 0; i <= ASYNCLOAD_THREAD_MAXNUM; i++)
    {
        if (g.Thread[i].SuspendFlag)
        {
            count++;
        }
    }
    return count;
}

int AsyncLoader_GetMainThreadRequestNum()
{
    std::lock_guard<std::mutex> lock(g_AsyncLoader.Lock);
    return (int)g_AsyncLoader.MainThreadRequests.size();
}
