

Live2D用の関数一覧（ただし全て廃止）です  
このページの内容は[本家](https://dxlib.xsrv.jp/function/dxfunc_live2D.html)とほぼ同じ！  


<br>


# 必ず使用する関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_SetCubism4CoreDLLPath(const TCHAR* CoreDLLFilePath) | Live2DCubismCore.dll のファイルパスを設定する |
| × | int Live2D_RenderBegin(void) | Live2D の描画処理を開始する |
| × | int Live2D_RenderEnd(void) | Live2D の描画処理を終了する |
| × | int Live2D_LoadModel(const TCHAR* FilePath) |Live2D のモデルファイルを読み込む |
| × | int Live2D_DeleteModel(int Live2DModelHandle) | Live2D のモデルを削除する |
| × | int Live2D_Model_Update(int Live2DModelHandle, float DeltaTimeSeconds) | Live2D のモデルの状態を更新する |
| × | int Live2D_Model_Draw(int Live2DModelHandle) | Live2D のモデルを描画する |





<br><br><br><br>

# 位置・拡大率・回転を設定する関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_Model_SetTranslate(int Live2DModelHandle, float x, float y) | Live2D のモデルの位置を設定する |
| × | int Live2D_Model_SetExtendRate(int Live2DModelHandle, float ExRateX, float ExRateY) | Live2D のモデルの拡大率を設定する |
| × | int Live2D_Model_SetRotate(int Live2DModelHandle, float RotAngle) | Live2D のモデルの回転を設定する |


<br><br><br><br>

# モーション関係の関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_Model_StartMotion(int Live2DModelHandle, const TCHAR* group, int no, float fadeInSeconds DEFAULTPARAM(= -1.0f), float fadeOutSeconds DEFAULTPARAM(= -1.0f), int isLoopFadeIn DEFAULTPARAM(= TRUE), int isLoop DEFAULTPARAM(= FALSE)) | Live2D のモデルの指定のモーションを再生する |
| × | int Live2D_Model_IsMotionFinished(int Live2DModelHandle) | Live2D のモデルのモーション再生が終了しているかを取得する( 戻り値  TRUE:再生が終了している  FALSE:再生中 ) |
| × | int Live2D_Model_SetExpression(int Live2DModelHandle, const TCHAR* expressionID) | Live2D のモデルの指定の表情モーションを設定する |


<br><br><br><br>

# パラメータ関係の関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | float Live2D_Model_GetParameterValue(int Live2DModelHandle, const TCHAR* parameterId) | Live2D のモデルに設定されているパラメータを取得する |
| × | int Live2D_Model_SetParameterValue(int Live2DModelHandle, const TCHAR* parameterId, float value) | Live2D のモデルに設定されているパラメータを設定する |


<br><br><br><br>

# 当たり判定関係の関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_Model_HitTest(int Live2DModelHandle, const TCHAR* hitAreaName, float x, float y) | 指定の座標が Live2D のモデルの指定の当たり判定の矩形範囲内か判定する |


<br><br><br><br>

# モデルの情報取得系の関数

| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_Model_GetHitAreasCount(int Live2DModelHandle) | Live2D のモデルに設定された当たり判定の数を取得する |
| × | const TCHAR* Live2D_Model_GetHitAreaName(int Live2DModelHandle, int index) | Live2D のモデルの当たり判定に設定された名前を取得する |
| × | const TCHAR* Live2D_Model_GetPhysicsFileName(int Live2DModelHandle) | Live2D のモデルの物理演算設定ファイルの名前を取得する |
| × | const TCHAR* Live2D_Model_GetPoseFileName(int Live2DModelHandle) | Live2D のモデルのパーツ切り替え設定ファイルの名前を取得する |
| × | int Live2D_Model_GetExpressionCount(int Live2DModelHandle) | Live2D のモデルの表情設定ファイルの数を取得する |
| × | const TCHAR* Live2D_Model_GetExpressionName(int Live2DModelHandle, int index) | Live2D のモデルの表情設定ファイルを識別するIDを取得する |
| × | const TCHAR* Live2D_Model_GetExpressionFileName(int Live2DModelHandle, int index) | Live2D のモデルの表情設定ファイルの名前を取得する |
| × | int Live2D_Model_GetMotionGroupCount(int Live2DModelHandle) | Live2D のモデルのモーショングループの数を取得する |
| × | const TCHAR* Live2D_Model_GetMotionGroupName(int Live2DModelHandle, int index) | Live2D のモデルのモーショングループの名前を取得する |
| × | int Live2D_Model_GetMotionCount(int Live2DModelHandle, const TCHAR* groupName) | Live2D のモデルのモーショングループに含まれるモーションの数を取得する |
| × | const TCHAR* Live2D_Model_GetMotionFileName(int Live2DModelHandle, const TCHAR* groupName, int index) | Live2D のモデルのグループ名とインデックス値からモーションファイルの名前を取得する |
| × | const TCHAR* Live2D_Model_GetMotionSoundFileName(int Live2DModelHandle, const TCHAR* groupName, int index) | Live2D のモデルのモーションに対応するサウンドファイルの名前を取得する |
| × | float Live2D_Model_GetMotionFadeInTimeValue(int Live2DModelHandle, const TCHAR* groupName, int index) | Live2D のモデルのモーション開始時のフェードイン処理時間を取得する |
| × | float Live2D_Model_GetMotionFadeOutTimeValue(int Live2DModelHandle, const TCHAR* groupName, int index) | Live2D のモデルのモーション終了時のフェードアウト処理時間を取得する |
| × | const TCHAR* Live2D_Model_GetUserDataFile(int Live2DModelHandle) | Live2D のモデルのユーザデータのファイル名を取得する |
| × | int Live2D_Model_GetEyeBlinkParameterCount(int Live2DModelHandle) | Live2D のモデルの目パチに関連付けられたパラメータの数を取得する |
| × | const TCHAR* Live2D_Model_GetEyeBlinkParameterId(int Live2DModelHandle, int index) | Live2D のモデルの目パチに関連付けられたパラメータのIDを取得する |
| × | int Live2D_Model_GetLipSyncParameterCount(int Live2DModelHandle) | Live2D のモデルのリップシンクに関連付けられたパラメータの数を取得する |
| × | const TCHAR* Live2D_Model_GetLipSyncParameterId(int Live2DModelHandle, int index) | Live2D のモデルのリップシンクに関連付けられたパラメータのIDを取得する |



<br><br><br><br>


# 非公開


| 実装 | 関数 | 内容 |
| ---- | ---- | ---- |
| × | int Live2D_SetCubism4CoreDLLPathWithStrLen(const TCHAR* CoreDLLFilePath, size_t CoreDLLFilePathLength) | Live2DCubismCore.dll のファイルパスを設定する |
| × | int Live2D_SetCubism3CoreDLLPath(const TCHAR* CoreDLLFilePath) | Live2DCubismCore.dll のファイルパスを設定する |
| × | int Live2D_SetCubism3CoreDLLPathWithStrLen(const TCHAR* CoreDLLFilePath, size_t CoreDLLFilePathLength) | Live2DCubismCore.dll のファイルパスを設定する |
| × | int Live2D_LoadModelWithStrLen(const TCHAR* FilePath, size_t FilePathLength) | Live2D のモデルファイルを読み込む( 0以上:Live2Dモデルハンドル  マイナス値:エラー発生 ) |
| × | int Live2D_InitModel(void) | すべての Live2D のモデルを削除する |
| × | int Live2D_SetUserShader(int TargetShader , int ShaderHandle DEFAULTPARAM(= -1)) | Live2D のモデル描画で使用するシェーダーを設定する( ShaderHandle に -1 を渡すと設定を解除 ) |
| × | int Live2D_DrawCallback(void (*Callback)(int Live2DModelHandle, int TextureIndex, void* UserData), void* UserData) | Live2D のモデル描画の前に呼ばれるコールバック関数を設定する Callback に NULL を渡すと設定を解除 ) |
| × | int Live2D_SetUseAutoScaling(int UseFlag) | Live2D のモデル描画をする際に、画面サイズに応じたスケーリングを行うかを設定する( UseFlag  TRUE:スケーリングを行う( デフォルト )  FALSE:スケーリングを行わない ) |
| × | int Live2D_SetUseAutoCentering(int UseFlag) | Live2D のモデルを画面の中心に描画するかを設定する( UseFlag   TRUE:画面の中心に描画する( デフォルト )   FALSE:画面の中心に描画しない ) |
| × | int Live2D_SetUseReverseYAxis(int UseFlag) | Live2D_Model_SetTranslate で指定する平行移動値の y の向きを反転するかを設定する( UseFlag   TRUE:反転する( デフォルト )   FALSE:反転しない ) |
| × | int Live2D_Model_StartMotionWithStrLen(int Live2DModelHandle, const TCHAR* group, size_t groupLength, int no, float fadeInSeconds DEFAULTPARAM(= -1.0f), float fadeOutSeconds DEFAULTPARAM(= -1.0f), int isLoopFadeIn DEFAULTPARAM(= TRUE), int isLoop DEFAULTPARAM(= FALSE)) | Live2D のモデルの指定のモーションを再生する |
| × | int Live2D_Model_GetLastPlayMotionNo(int Live2DModelHandle) | Live2D のモデルで最後に再生したモーションのグループ内の番号を取得する |
| × | float Live2D_Model_GetMotionPlayTime(int Live2DModelHandle) | Live2D のモデルのモーション再生時間を取得する |
| × | int Live2D_Model_SetExpressionWithStrLen(int Live2DModelHandle, const TCHAR* expressionID, size_t expressionIDLength) | Live2D のモデルの指定の表情モーションを設定する |
| × | int Live2D_Model_HitTestWithStrLen(int Live2DModelHandle, const TCHAR* hitAreaName, size_t hitAreaNameLength, float x, float y) | 指定の座標が Live2D のモデルの指定の当たり判定の矩形範囲内か判定する( TRUE:矩形範囲内  FALSE:矩形範囲外 ) |
| × | int Live2D_Model_GetParameterCount(int Live2DModelHandle) | Live2D のモデルに設定されているパラメータの数を取得する |
| × | const TCHAR* Live2D_Model_GetParameterId(int Live2DModelHandle, int index) | Live2D のモデルに設定されているパラメータのIDを取得する |
| × | float Live2D_Model_GetParameterValueWithStrLen(int Live2DModelHandle, const TCHAR* parameterId, size_t parameterIdLength) | Live2D のモデルに設定されているパラメータを取得する |
| × | int Live2D_Model_SetParameterValueWithStrLen(int Live2DModelHandle, const TCHAR* parameterId, size_t parameterIdLength, float value) | Live2D のモデルに設定されているパラメータを設定する |
| × | int Live2D_Model_GetMotionCountWithStrLen(int Live2DModelHandle, const TCHAR* groupName, size_t groupNameLength) | Live2D のモデルのモーショングループに含まれるモーションの数を取得する |
| × | const TCHAR* Live2D_Model_GetMotionFileNameWithStrLen(int Live2DModelHandle, const TCHAR* groupName, size_t groupNameLength, int index) | Live2D のモデルのグループ名とインデックス値からモーションファイルの名前を取得する |
| × | const TCHAR* Live2D_Model_GetMotionSoundFileNameWithStrLen(int Live2DModelHandle, const TCHAR* groupName, size_t groupNameLength, int index) | Live2D のモデルのモーションに対応するサウンドファイルの名前を取得する |
| × | float Live2D_Model_GetMotionFadeInTimeValueWithStrLen(int Live2DModelHandle, const TCHAR* groupName, size_t groupNameLength, int index) | Live2D のモデルのモーション開始時のフェードイン処理時間を取得する |
| × | float Live2D_Model_GetMotionFadeOutTimeValueWithStrLen(int Live2DModelHandle, const TCHAR* groupName, size_t groupNameLength, int index) | Live2D のモデルのモーション終了時のフェードアウト処理時間を取得する |
| × | float Live2D_Model_GetCanvasWidth(int Live2DModelHandle) | Live2D のモデルのキャンバスの横幅を取得する |
| × | float Live2D_Model_GetCanvasHeight(int Live2DModelHandle) | Live2D のモデルのキャンバスの縦幅を取得する |
