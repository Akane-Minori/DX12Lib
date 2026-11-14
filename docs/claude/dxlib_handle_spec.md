# DXライブラリ ハンドル管理 挙動仕様

対象：本家 `DxHandle.cpp / DxHandle.h`（DxLibMake3_25a）
目的：現代的なC++で書き直すときに、**再現すべき挙動**の基準にする。

> 凡例　「本家」＝code.md の原本、「移植版」＝new.md の DxHandle.cpp（std::mutex 化済み）

---

## 1. ハンドル値の構造（32bit int）

| ビット | 幅 | 内容 |
|---|---|---|
| 31 | 1 | エラー用（正常なハンドルは常に0） |
| 26〜30 | 5 | ハンドルの種類（最大32種） |
| 18〜25 | 8 | 照合ID |
| 0〜17 | 18 | 配列の添字（最大 262144 個） |

- 値は `添字 | 種類マスク | (ID << 18)`。
- 種類マスクは `種類 << 26`。
- 照合IDは「使い回された添字の古いハンドル」を弾くために使う。

---

## 2. データ構造

### 2.1 HANDLEINFO（各ハンドルの共通ヘッダ）
各種類の実データ構造体は、**先頭に HANDLEINFO を持つ**。確保サイズは種類ごとの `OneSize`。

| フィールド | 意味 |
|---|---|
| ID | 照合ID |
| Handle | 自分のハンドル値 |
| AllocSize | 確保したメモリサイズ |
| DeleteFlag | 削除時に -1 を書き込む先（`int*`、未設定ならNULL） |
| ASyncLoadCount | 非同期読み込み処理の対象になっている数 |
| ASyncLoadResult | 非同期読み込みの結果 |
| ASyncDataNumber | 非同期読み込みデータ番号（-1 は未割り当て） |
| ASyncLoadFinishDeleteRequestFlag | 読み込み完了後に削除するフラグ |
| ASyncLoadFinishCallback / ...Data | 完了時コールバックとその引数 |
| List | 全ハンドルリストの連結 |
| DeleteRequestFlag | 削除リクエスト登録済みか |
| DeleteRequestList | 削除リクエストリストの連結 |

### 2.2 HANDLEMANAGE（種類ごとの管理情報）
`HandleManageArray[32]`（種類ごとに1つ）。

| フィールド | 意味 |
|---|---|
| InitializeFlag | 初期化済みか |
| Handle | `HANDLEINFO*` の配列（長さ MaxNum、空きはNULL） |
| ListFirst / ListLast | 全ハンドルのリスト（番兵） |
| HandleTypeMask | 種類マスク |
| OneSize | 1ハンドルあたりのサイズ |
| MaxNum / Num | 最大数 / 現在数 |
| AreaMin / AreaMax | 使用中の添字の範囲 |
| NextID | 次に割り当てる照合ID |
| CriticalSection | 種類ごとの排他（**再帰ロック**） |
| InitializeFunction | 作成直後に呼ぶ関数 |
| TerminateFunction | 削除直前に呼ぶ関数（1を返すと削除キャンセル） |
| DumpInfoFunction | ダンプ用関数 |
| Name | 種類名（ログ用） |
| DeleteRequestHandleNum | 削除リクエスト中の数 |
| DeleteRequestListFirst / Last | 削除リクエストリスト（番兵） |

### 2.3 リスト
- 番兵付き双方向リスト。`First` と `Last` の `Data` は NULL。
- `Add`：`First` の**直後**に挿入する（新しいものほど先頭側）。
- `Sub`：前後をつなぎ直し、自身の Prev/Next を NULL にする。
- `NewMemory`：要素のメモリアドレスが変わったとき、前後の参照を更新する。

---

## 3. 初期化と終了

### InitializeHandleManage(種類, OneSize, MaxNum, 初期化関数, 終了関数, ダンプ関数, 名前)
1. 既に初期化済みなら何もせず -1。
2. **NextID だけ残して**構造体を全部ゼロクリアする。
3. パラメータを設定し、`Handle` 配列を MaxNum 個（NULL埋め）で確保する。
4. 2つのリスト（全ハンドル／削除リクエスト）を初期化する。
5. InitializeFlag を立てて 0 を返す。

### TerminateHandleManage(種類)
1. 未初期化なら -1。
2. `AllHandleSub(種類)` で全ハンドルを削除する。
3. `Handle` 配列を解放する。
4. **NextID だけ残して**ゼロクリアし、InitializeFlag を倒して 0 を返す。

---

## 4. 有効判定（HANDLECHK）

次の**どれか1つでも**当てはまると「無効」。上から順に評価する。

1. その種類が未初期化
2. bit31（エラービット）が立っている
3. 種類が一致しない
4. 添字が MaxNum 以上
5. その添字の枠が NULL
6. 照合IDが一致しない
7. （通常版のみ）非同期読み込み中の場合の待ち処理
   - `ASyncLoadCount != 0` のとき、`ASyncLoadCount > 1` または `ASyncDataNumber < 0` なら `WaitASyncLoad(Handle)` を呼ぶ。
   - それ以外なら `MainThreadProcessASyncLoadData(ASyncDataNumber)` で、そのデータをメインスレッドで処理してしまう。
   - 待ち／処理の結果が負、または待ち終わったらハンドルが消えていたら無効。

### 2つの版
- **HANDLECHK_ASYNC**：1〜6のみ。非同期の待ちをしない。ハンドル管理の内部処理はこちらを使う。
- **HANDLECHK**：1〜7。各種類の公開関数（例：画像の描画）が使う。
- `DX_NON_HANDLE_ERROR_CHECK` が定義されている場合は、さらに簡略化した判定になる（本プロジェクトでは考えなくてよい）。

---

## 5. AddHandle（作成）

`AddHandle(種類, 非同期スレッドか, 既存ハンドル値 or -1)`

1. 未初期化なら -1。ロックを取得する。
2. `Num == MaxNum`（満杯）ならログを出して -1。
3. **枠の選び方**（上から順に、最初に成立したもの）
   1. 既存ハンドル値の指定があり、その添字の枠が空 → その添字
   2. `Num == 0` → 添字0
   3. `AreaMax + 1 < MaxNum` → `AreaMax + 1`
   4. `AreaMin - 1 > 0` → `AreaMin - 1`（**添字0は対象外**）
   5. 先頭から線形探索して最初の空き
4. `OneSize` 分を**ゼロクリアして**確保する。失敗なら -1。
5. 照合IDの決め方
   - 既存ハンドル値の指定がある → その ID を引き継ぐ。
   - 指定なし → `NextID++`。`NextID >= 255` になったら 0 に戻す。
     - つまり使われる値は 0〜254。**255 は使われない**。
     - NextID は種類ごとのカウンタで、全ハンドルを消しても保持される。
6. `AllocSize = OneSize`。非同期関連の項目を初期化する。
   - FinishDeleteRequestFlag = FALSE、Callback = NULL、CallbackData = NULL。
   - **非同期スレッドから呼ばれた場合のみ** `ASyncLoadCount = 1`、`ASyncDataNumber = -1`。
7. ハンドル値を組み立てる（`添字 | 種類マスク | ID<<18`）。
8. `Num++`。使用範囲を更新する。
   - `Num == 1` なら AreaMin = AreaMax = 添字。
   - それ以外は AreaMax は増える方向、AreaMin は減る方向にだけ更新する。
9. 全ハンドルリストの先頭に追加する。
10. InitializeFunction があれば呼ぶ。
11. ハンドル値を返す。

---

## 6. 削除

### 6.1 SubHandle（公開の削除入口）
`SubHandle(Handle, 非同期実行希望か, 非同期スレッドか)`

1. 未初期化なら -1。ロックを取得する。
2. 無効（HANDLECHK_ASYNC）なら -1。
3. **既に削除リクエスト登録済み**なら -1。
4. `非同期スレッド || 非同期実行希望` の場合は**削除リクエストに積むだけ**。
   - 削除リクエストリストの先頭に追加し、`DeleteRequestFlag = TRUE`、`DeleteRequestHandleNum++`。
   - ロックを解放して 0 を返す。
5. それ以外は**即時削除**。
   - **先にロックを解放してから** `SubHandleBase(Handle)` を呼ぶ。
   - 戻り値が負なら -1、そうでなければ 0。

### 6.2 SubHandleBase（実削除）
1. 未初期化なら -1。ロックを取得する。無効なら -1。
2. （非同期ビルド）`ASyncLoadCount != 0` の場合
   - `ASyncDataNumber < 0`、または `DeleteASyncLoadData(ASyncDataNumber, TRUE) < -1` なら、**取消し不能**とみなす。
   - 取消し不能の場合は、ロックを解放し、`ASyncLoadCount == 0` になるまで
     `ProcessASyncLoadRequestMainThread()` と `Thread_Sleep(0)` を繰り返し、ロックを取り直す。
   - 取消しに成功した場合はそのまま削除に進む。
3. TerminateFunction があれば呼ぶ。**戻り値が 1 なら削除をキャンセル**する。
   - 削除リクエスト登録済みなら、フラグを倒しリストから外し `DeleteRequestHandleNum--`。
   - その後、何も削除せず 0 を返す。
4. `DeleteFlag` が設定されていれば、指す先に **-1 を書く**。
5. 全ハンドルリストから外す。
6. 削除リクエスト登録済みなら、そのリストからも外し `DeleteRequestHandleNum--`。
7. メモリを解放し、`Handle[添字] = NULL`、`Num--`。
8. 使用範囲の更新
   - `Num == 0` → AreaMin = AreaMax = 0。
   - そうでなく、削除した添字が AreaMax → NULLでない枠まで AreaMax を下げる。
   - そうでなく、削除した添字が AreaMin → NULLでない枠まで AreaMin を上げる。
   - （`else if` なので、片方しか更新されない）
9. 0 を返す。

### 6.3 AllHandleSub(種類, 残す判定関数 = NULL)
1. 未初期化なら -1。
2. 次を**削除できるものがなくなるまで**繰り返す。
   - ロックを取得し、`AreaMin〜AreaMax` を先頭から走査する。
   - 判定関数があり、それが TRUE を返したハンドルは**残す**。
   - 最初に見つけた削除対象について、**ロックを解放して** `SubHandle(Handle, FALSE, FALSE)`、ロックを取り直して**走査を最初からやり直す**。
3. 0 を返す。

### 6.4 DeleteRequestHandleDelete(全部削除か)
**メインスレッド専用**（そうでなければ -1）。非同期ビルドのみ。

1. 関数に入った時刻を `StartTime` として記録する（全種類で共通）。
2. 全種類について順に処理する。
   - 未初期化、または `DeleteRequestHandleNum == 0` の種類は飛ばす。
   - ロックを取得する。
   - `DeleteRequestHandleNum > 0` の間、繰り返す。
     1. リストの**末尾側（最も古く積まれたもの）**から新しい方へたどり、`ASyncLoadCount == 0` の最初のハンドルを探す。
     2. 見つからなければ、この種類の処理を終える。
     3. 見つかったら `SubHandleBase(Handle)` で削除する。
     4. `StartTime` から **2ms 以上**経っていたら、この種類の処理を打ち切る。
   - この種類の残りリクエスト数を合計 `DeleteRequestTotal` に足す。
3. 「全部削除」指定で `DeleteRequestTotal > 0` なら、`ProcessASyncLoadRequestMainThread()` を呼んで**最初からやり直す**。
4. 0 を返す。

---

## 7. 非同期読み込みのカウント関係

| 関数 | 挙動 |
|---|---|
| IncASyncLoadCount(Handle, データ番号) | ロックし、`ASyncLoadCount++`、`ASyncDataNumber = データ番号`。 |
| DecASyncLoadCount(Handle) | ロックし `ASyncLoadCount--`。**0になったら**（1）完了コールバックがあれば呼ぶ（2）`FinishDeleteRequestFlag` が立っていれば `SubHandle(Handle, FALSE, TRUE)`（＝削除リクエストに積む）。カウントの下限チェックはない。 |
| GetASyncLoadFinishDeleteFlag(Handle) | フラグの値を返す。 |
| CheckHandleASyncLoad(Handle) | `ASyncLoadCount != 0` を TRUE/FALSE で返す。無効なら -1。 |
| GetHandleASyncLoadResult(Handle) | `ASyncLoadResult` を返す（読み込み中は一つ前の結果）。 |
| SetASyncLoadFinishDeleteFlag(Handle) | `ASyncLoadCount == 0` ならその場で `SubHandle(Handle, FALSE, FALSE)`。そうでなければフラグを立てる。 |
| SetASyncLoadFinishCallback(Handle, 関数, 引数) | `ASyncLoadCount == 0` ならその場でコールバックを呼ぶ。そうでなければ登録する。 |
| WaitHandleASyncLoad(Handle) | `WaitASyncLoad` と同じ。 |
| WaitHandleASyncLoadAll() | `GetASyncLoadNum() > 0` の間、`ProcessMessage() < 0` なら中断、そうでなければ `Sleep(1)` を繰り返す。 |

### WaitASyncLoad(Handle)
1. **メインスレッド専用**（そうでなければ -1）。未初期化なら -1。
2. ロックを取得し、無効なら**ロックを解放して** -1。
3. `ASyncLoadCount != 0` なら、**ロックを解放してから**、0になるまで
   `ProcessASyncLoadRequestMainThread()` と `Thread_Sleep(1)` を繰り返す。
4. 0 を返す。

---

## 8. その他の公開関数

| 関数 | 挙動 |
|---|---|
| GetHandleInfo(Handle) | 未初期化／無効（HANDLECHK_ASYNC）なら NULL。そうでなければ HANDLEINFO*。 |
| ReallocHandle(Handle, 新サイズ) | 無効なら -1。`AllocSize == 新サイズ` なら何もせず 0。再確保に失敗したら -1。アドレスが変わったら `Handle[添字]` を更新してリストをつなぎ直す。 |
| SetDeleteHandleFlag(Handle, int*) | 無効なら -1。`DeleteFlag` を設定する。 |
| GetHandleNum(種類) | 範囲外なら -1。そうでなければ `Num`（初期化チェックなし）。 |
| GetMaxHandleNum(種類) | 範囲外なら -1。そうでなければ `MaxNum`。 |
| DumpHandleInfo(種類) | 範囲外／未初期化なら -1。ロックして `AreaMin〜AreaMax` の各ハンドルに DumpInfoFunction を呼ぶ。 |

---

## 9. ロックの規則（本家）

- ロックは種類ごとに1つ。**再帰ロック**（Windows の CRITICAL_SECTION）。
- 次の場所では、**ロックを先に解放してから**次の処理に進む。
  - `SubHandle` → `SubHandleBase` を呼ぶ前
  - `WaitASyncLoad` → 待ちループに入る前
  - `SubHandleBase` → 取消し不能で完了を待つ間
  - `AllHandleSub` → `SubHandle` を呼ぶ間
- ロックを**持ったまま**他の関数を呼ぶ箇所（再帰ロックが前提）
  - `DecASyncLoadCount` が（ロック中に）コールバックと `SubHandle` を呼ぶ
  - `DeleteRequestHandleDelete` が（ロック中に）`SubHandleBase` を呼ぶ
  - `SetASyncLoadFinishDeleteFlag` が（ロック中に）`SubHandle` を呼ぶ
  - `SetASyncLoadFinishCallback` が（ロック中に）コールバックを呼ぶ

---

## 10. 移植版（new.md）で見つかった本家との差異

1. **非再帰の `std::mutex` を使っている**
   - 上の「ロックを持ったまま呼ぶ」箇所が自己デッドロック（未定義動作）になる。
   - さらに `SubHandle` は本家と違い、ロックを持ったまま `SubHandleBase` を呼んでいる。
2. **`WaitASyncLoad` が待ちループの間ずっとロックを持っている**
   - 非同期スレッドの `DecASyncLoadCount` が同じロックを必要とするため、デッドロックする。
   - 本家は待つ前に解放する。
3. **`std::mutex` を含む構造体を `memset` でゼロクリアしている**
   - `InitializeHandleManage` と `TerminateHandleManage` で行っており、未定義動作。
4. `ReallocHandle` が `AllocSize` を更新していない（本家の挙動は要確認）。

---

## 11. 書き直しで特に注意する点

- 枠選びのアルゴリズム（特に **`AreaMin - 1 > 0`**）と、ID の範囲（0〜254、NextID は破棄後も保持）。
- `SubHandle` の3つの分岐（二重要求は -1／積むだけ／即時削除）。
- 削除リクエストの**処理順（古いものから）**と、**2ms で打ち切る**挙動。
- `TerminateFunction` が 1 を返したときの削除キャンセルと、削除リクエストの取り消し。
- `DeleteFlag` に -1 を書くタイミング（`TerminateFunction` の後、メモリ解放の前）。
- 非同期読み込み中のハンドルに対する有効判定時の待ち／処理（4章の7）。
- ロックの解放位置（9章）。再帰ロックを使うか、構造を変えて不要にするか、どちらかを選ぶ必要がある。
