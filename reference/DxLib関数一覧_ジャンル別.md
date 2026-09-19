# DxLib 関数一覧(ジャンル別)


## 目次

- [文字列入力(IME)関連](#文字列入力(IME)関連)
- [シェーダー関連](#シェーダー関連)
- [エフェクト(Effekseer)関連](#エフェクト(Effekseer)関連)
- [ハンドル管理・非同期ロード関連](#ハンドル管理・非同期ロード関連)
- [時間・乱数関連](#時間・乱数関連)
- [ログ・エラー関連](#ログ・エラー関連)
- [OS連携(クリップボード/メール/INI)関連](#OS連携(クリップボード/メール/INI)関連)
- [その他(初期化・システム全般)](#その他(初期化・システム全般))



## 文字列入力(IME)関連

| 関数 | 内容 |
| ---- | ---- |
| int GetOneChar(TCHAR* CharBuffer, int DeleteFlag) | 文字コードバッファに溜まったデータから１文字分取得する |
| int GetOneCharWait(TCHAR* CharBuffer, int DeleteFlag) | 文字コードバッファに溜まったデータから１文字分取得する、バッファに何も文字コードがない場合は文字コードがバッファに一文字分溜まるまで待つ |
| int GetCtrlCodeCmp(TCHAR Char) | 指定の文字コードがアスキーコントロールコードか調べる |
| int SetUseIMEFlag(int UseFlag) | ＩＭＥを使用するかどうかを設定する |
| int GetUseIMEFlag(void) | ＩＭＥを使用するかどうかの設定を取得する |
| int GetStringPoint(const TCHAR* String, int Point) | 全角文字、半角文字入り乱れる中から指定の文字数での半角文字数を得る |
| int GetStringPoint2(const TCHAR* String, int Point) | 全角文字、半角文字入り乱れる中から指定の半角文字数での文字数を得る |
| int GetStringLength(const TCHAR* String) | 全角文字、半角文字入り乱れる中から文字数を取得する |
| int GetObtainsStringCharPosition(int x, int y, int AddY, const TCHAR* String, int StrLen, int* PosX, int* PosY, int FontHandle DEFAULTPARAM(= -1), int* LineCount DEFAULTPARAM(= NULL)) | 描画可能領域に収まるように改行しながら文字列を描画した場合の文字列の末端の座標を取得する |
| int GetObtainsStringCharPosition_CharClip(int x, int y, int AddY, const TCHAR* String, int StrLen, int* PosX, int* PosY, int FontHandle DEFAULTPARAM(= -1), int* LineCount DEFAULTPARAM(= NULL)) | 描画可能領域に収まるように改行しながら文字列を描画した場合の文字列の末端の座標を取得する( クリップが文字単位 ) |
| int GetObtainsStringCharPosition_WordClip(int x, int y, int AddY, const TCHAR* String, int StrLen, int* PosX, int* PosY, int FontHandle DEFAULTPARAM(= -1), int* LineCount DEFAULTPARAM(= NULL)) | 描画可能領域に収まるように改行しながら文字列を描画した場合の文字列の末端の座標を取得する( クリップが単語単位 ) |


## シェーダー関連

| 関数 | 内容 |
| ---- | ---- |
| int SetUseNormalDrawShader(int Flag) | 通常描画にプログラマブルシェーダーを使用するかどうかを設定する( TRUE:使用する( デフォルト )  FALSE:使用しない ) |
| int GetValidShaderVersion(void) | 使用できるシェーダーのバージョンを取得する( 0=使えない  200=シェーダーモデル２．０が使用可能  300=シェーダーモデル３．０が使用可能 ) |
| int LoadVertexShader(const TCHAR* FileName) | 頂点シェーダーバイナリをファイルから読み込み頂点シェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int LoadGeometryShader(const TCHAR* FileName) | ジオメトリシェーダーバイナリをファイルから読み込みジオメトリシェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int LoadPixelShader(const TCHAR* FileName) | ピクセルシェーダーバイナリをファイルから読み込みピクセルシェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int LoadVertexShaderFromMem(const void* ImageAddress, int ImageSize) | メモリに読み込まれた頂点シェーダーバイナリから頂点シェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int LoadGeometryShaderFromMem(const void* ImageAddress, int ImageSize) | メモリに読み込まれたジオメトリシェーダーバイナリからジオメトリシェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int LoadPixelShaderFromMem(const void* ImageAddress, int ImageSize) | メモリに読み込まれたピクセルシェーダーバイナリからピクセルシェーダーハンドルを作成する( 戻り値 -1:エラー  -1以外:シェーダーハンドル ) |
| int DeleteShader(int ShaderHandle) | シェーダーハンドルの削除( 頂点シェーダー・ピクセルシェーダー共通 ) |
| int InitShader(void) | シェーダーハンドルを全て削除する( 頂点シェーダーハンドル・ピクセルシェーダーハンドルどちらもすべて削除 ) |
| int GetConstIndexToShader(const TCHAR* ConstantName, int ShaderHandle) | 指定の名前を持つ定数が使用するシェーダー定数の番号を取得する |
| int GetConstCountToShader(const TCHAR* ConstantName, int ShaderHandle) | 指定の名前を持つ定数が使用するシェーダー定数の数を取得する |
| const FLOAT4* GetConstDefaultParamFToShader(const TCHAR* ConstantName, int ShaderHandle) | 指定の名前を持つ浮動小数点数定数のデフォルトパラメータが格納されているメモリアドレスを取得する |
| int SetRenderTargetToShader(int TargetIndex, int DrawScreen, int SurfaceIndex DEFAULTPARAM(= 0), int MipLevel DEFAULTPARAM(= 0)) | シェーダーを使用した描画での描画先を設定する( DrawScreen に -1 を渡すと無効化 ) |
| int SetUseTextureToShader(int StageIndex, int GraphHandle) | シェーダーを使用した描画で使用するグラフィックハンドルを設定する |
| int SetUseVertexShader(int ShaderHandle) | シェーダーを使用した描画に使用する頂点シェーダーを設定する( -1を渡すと解除 ) |
| int SetUseGeometryShader(int ShaderHandle) | シェーダーを使用した描画に使用するジオメトリシェーダーを設定する( -1を渡すと解除 ) |
| int SetUsePixelShader(int ShaderHandle) | シェーダーを使用した描画に使用するピクセルシェーダーを設定する( -1を渡すと解除 ) |
| int CalcPolygonBinormalAndTangentsToShader(VERTEX3DSHADER* VertexArray, int PolygonNum) | ポリゴンの頂点の接線と従法線をＵＶ座標から計算してセットする |
| int CalcPolygonIndexedBinormalAndTangentsToShader(VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum) | ポリゴンの頂点の接線と従法線をＵＶ座標から計算してセットする( 頂点インデックスを使用する ) |
| int CalcPolygon32bitIndexedBinormalAndTangentsToShader(VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum) | ポリゴンの頂点の接線と従法線をＵＶ座標から計算してセットする( 頂点インデックスを使用する ) |
| int DrawBillboard3DToShader(VECTOR Pos, float cx, float cy, float Size, float Angle, int GrHandle, int TransFlag, int ReverseXFlag DEFAULTPARAM(= FALSE), int ReverseYFlag DEFAULTPARAM(= FALSE)) | シェーダーを使ってビルボードを描画する |
| int DrawPolygon2DToShader(const VERTEX2DSHADER* VertexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する |
| int DrawPolygon3DToShader(const VERTEX3DSHADER* VertexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する |
| int DrawPolygonIndexed2DToShader(const VERTEX2DSHADER* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する( 頂点インデックスを使用する ) |
| int DrawPolygon32bitIndexed2DToShader(const VERTEX2DSHADER* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する( 頂点インデックスを使用する ) |
| int DrawPolygonIndexed3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する( 頂点インデックスを使用する ) |
| int DrawPolygon32bitIndexed3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する( 頂点インデックスを使用する ) |
| int DrawPrimitive2DToShader(const VERTEX2DSHADER* VertexArray, int VertexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する |
| int DrawPrimitive3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する |
| int DrawPrimitiveIndexed2DToShader(const VERTEX2DSHADER* VertexArray, int VertexNum, const unsigned short* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する( 頂点インデックスを使用する ) |
| int DrawPrimitive32bitIndexed2DToShader(const VERTEX2DSHADER* VertexArray, int VertexNum, const unsigned int* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する( 頂点インデックスを使用する ) |
| int DrawPrimitiveIndexed3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned short* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点インデックスを使用する ) |
| int DrawPrimitive32bitIndexed3DToShader(const VERTEX3DSHADER* VertexArray, int VertexNum, const unsigned int* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点インデックスを使用する ) |
| int DrawPolygon2DToShader2(const VERTEX2D* VertexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する( 頂点データが VERTEX2D版 ) |
| int DrawPolygon3DToShader2(const VERTEX3D* VertexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する( 頂点データが VERTEX3D版 ) |
| int DrawPolygonIndexed2DToShader2(const VERTEX2D* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX2D版 ) |
| int DrawPolygon32bitIndexed2DToShader2(const VERTEX2D* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum) | シェーダーを使って２Ｄポリゴンを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX2D版 ) |
| int DrawPolygonIndexed3DToShader2(const VERTEX3D* VertexArray, int VertexNum, const unsigned short* IndexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX3D版 ) |
| int DrawPolygon32bitIndexed3DToShader2(const VERTEX3D* VertexArray, int VertexNum, const unsigned int* IndexArray, int PolygonNum) | シェーダーを使って３Ｄポリゴンを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX3D版 ) |
| int DrawPrimitive2DToShader2(const VERTEX2D* VertexArray, int VertexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する( 頂点データが VERTEX2D版 ) |
| int DrawPrimitive3DToShader2(const VERTEX3D* VertexArray, int VertexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点データが VERTEX3D版 ) |
| int DrawPrimitiveIndexed2DToShader2(const VERTEX2D* VertexArray, int VertexNum, const unsigned short* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX2D版 ) |
| int DrawPrimitive32bitIndexed2DToShader2(const VERTEX2D* VertexArray, int VertexNum, const unsigned int* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って２Ｄプリミティブを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX2D版 ) |
| int DrawPrimitiveIndexed3DToShader2(const VERTEX3D* VertexArray, int VertexNum, const unsigned short* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX3D版 ) |
| int DrawPrimitive32bitIndexed3DToShader2(const VERTEX3D* VertexArray, int VertexNum, const unsigned int* IndexArray, int IndexNum, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点インデックスを使用する )( 頂点データが VERTEX3D版 ) |
| int DrawPolygon3DToShader_UseVertexBuffer(int VertexBufHandle) | シェーダーを使って３Ｄポリゴンを描画する( 頂点バッファ使用版 ) |
| int DrawPolygonIndexed3DToShader_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle) | シェーダーを使って３Ｄポリゴンを描画する( 頂点バッファとインデックスバッファ使用版 ) |
| int DrawPrimitive3DToShader_UseVertexBuffer(int VertexBufHandle, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点バッファ使用版 ) |
| int DrawPrimitive3DToShader_UseVertexBuffer2(int VertexBufHandle, int PrimitiveType , int StartVertex, int UseVertexNum) | シェーダーを使って３Ｄプリミティブを描画する( 頂点バッファ使用版 ) |
| int DrawPrimitiveIndexed3DToShader_UseVertexBuffer(int VertexBufHandle, int IndexBufHandle, int PrimitiveType ) | シェーダーを使って３Ｄプリミティブを描画する( 頂点バッファとインデックスバッファ使用版 ) |
| int DrawPrimitiveIndexed3DToShader_UseVertexBuffer2(int VertexBufHandle, int IndexBufHandle, int PrimitiveType , int BaseVertex, int StartVertex, int UseVertexNum, int StartIndex, int UseIndexNum) | シェーダーを使って３Ｄプリミティブを描画する( 頂点バッファとインデックスバッファ使用版 ) |
| int InitShaderConstantBuffer(void) | 全てのシェーダー用定数バッファハンドルを削除する |
| int CreateShaderConstantBuffer(int BufferSize) | シェーダー用定数バッファハンドルを初期化する |
| int DeleteShaderConstantBuffer(int SConstBufHandle) | シェーダー用定数バッファハンドルを削除する |
| void* GetBufferShaderConstantBuffer(int SConstBufHandle) | シェーダー用定数バッファハンドルの定数バッファのアドレスを取得する |
| int UpdateShaderConstantBuffer(int SConstBufHandle) | シェーダー用定数バッファハンドルの定数バッファへの変更を適用する |
| int SetShaderConstantBuffer(int SConstBufHandle, int TargetShader , int Slot) | シェーダー用定数バッファハンドルの定数バッファを指定のシェーダーの指定のスロットにセットする |


## エフェクト(Effekseer)関連

| 関数 | 内容 |
| ---- | ---- |



## 文字コード変換関連

| 関数 | 内容 |
| ---- | ---- |
| int ConvertStringCharCodeFormat(int SrcCharCodeFormat , const void* SrcString, int DestCharCodeFormat , void* DestStringBuffer) | 文字列の文字コード形式を別の文字コード形式に変換する |
| int GetUseCharCodeFormat(void) | 文字列の引数の文字コード形式を取得する( 戻り値：文字コード形式( DX_CHARCODEFORMAT_SHIFTJIS 等 ) )( UNICODE版では無効 ) |
| int Get_wchar_t_CharCodeFormat(void) | wchar_t型の文字コード形式を取得する( 戻り値： DX_CHARCODEFORMAT_UTF16LE など ) |
| int SetFontCharCodeFormatToHandle(int CharCodeFormat , int FontHandle) | 指定のフォントハンドルを使用する関数の引数に渡す文字列の文字コード形式を設定する( UNICODE版では無効 ) |
| int SetFontCharCodeFormat(int CharCodeFormat ) | デフォルトフォントハンドルを使用する関数の引数に渡す文字列の文字コード形式を設定する( UNICODE版では無効 ) |


## ハンドル管理・非同期ロード関連

| 関数 | 内容 |
| ---- | ---- |
| DWORD_PTR CreateRandHandle(int Seed DEFAULTPARAM(= -1)) | 乱数ハンドルを作成する( 戻り値　0以外:乱数ハンドル　0:エラー ) |
| int DeleteRandHandle(DWORD_PTR RandHandle) | 乱数ハンドルを削除する |
| int SRandHandle(DWORD_PTR RandHandle, int Seed) | 乱数ハンドルの初期値を再設定する |
| int GetRandHandle(DWORD_PTR RandHandle, int RandMax) | 乱数ハンドルを使用して乱数を取得する( RandMax : 返って来る値の最大値 ) |
| DWORD GetMersenneTwisterRandHandle(DWORD_PTR RandHandle) | 乱数ハンドルを使用してメルセンヌ・ツイスターアルゴリズムで生成された乱数値を無加工で取得する |
| int GetUseASyncLoadFlag(void) | 読み込み処理系の関数で非同期読み込みを行うかどうかを取得する( 非同期読み込みに対応している関数のみ有効 )( TRUE:非同期読み込みを行う  FALSE:非同期読み込みを行わない( デフォルト ) ) |
| int GetHandleASyncLoadResult(int Handle) | ハンドルの非同期読み込み処理の戻り値を取得する( 非同期読み込み中の場合は一つ前の非同期読み込み処理の戻り値が返ってきます ) |
| int SetASyncLoadFinishDeleteFlag(int Handle) | ハンドルの非同期読み込み処理が完了したらハンドルを削除するフラグを立てる |
| int SetASyncLoadFinishCallback(int Handle, void (*Callback)(int Handle, void* Data), void* Data) | ハンドルの非同期読み込み処理が完了したら呼ばれる関数をセットする |
| int WaitHandleASyncLoad(int Handle) | 指定のハンドルの非同期読み込み処理が終了するまで待つ |
| int WaitHandleASyncLoadAll(void) | 全ての非同期読み込みデータが読み込み終わるまで待つ |
| int SetASyncLoadThreadNum(int ThreadNum) | 非同期読み込み処理を行うスレッドの数を設定する( ThreadNum に指定できる数は 1 ～ 32 ) |
| int SetDeleteHandleFlag(int Handle, int* DeleteFlag) | ハンドルが削除されたときに－１が設定される変数を登録する |
| int GetHandleNum(int HandleType ) | 指定のタイプのハンドルの数を取得する |
| int GetMaxHandleNum(int HandleType ) | 指定のタイプのハンドルが最大で幾つ作成できるかを取得する |
| int DumpHandleInfo(int HandleType ) | 指定のタイプの全ハンドルの情報をログに出力する |
| int GetDrawStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, const TCHAR* String, int StrLen, int FontHandle, int VerticalFlag DEFAULTPARAM(= FALSE)) | フォントハンドルを使用した文字列の描画幅・高さ・行数を取得する |
| int GetDrawFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, int FontHandle, const TCHAR* FormatString, ...) | フォントハンドルを使用した書式付き文字列の描画幅・高さ・行数を取得する |
| int GetDrawExtendStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const TCHAR* String, int StrLen, int FontHandle, int VerticalFlag DEFAULTPARAM(= FALSE)) | フォントハンドルを使用した文字列の描画幅・高さ・行数を取得する |
| int GetDrawExtendFormatStringSizeToHandle(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, int FontHandle, const TCHAR* FormatString, ...) | フォントハンドルを使用した書式付き文字列の描画幅・高さ・行数を取得する |
| int GetDrawStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const TCHAR* String, int StrLen, int FontHandle, int VerticalFlag DEFAULTPARAM(= FALSE)) | フォントハンドルを使用した文字列の１文字毎の情報を取得する |
| int GetDrawFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, int FontHandle, const TCHAR* FormatString, ...) | フォントハンドルを使用した書式付き文字列の１文字毎の情報を取得する |
| int GetDrawExtendStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const TCHAR* String, int StrLen, int FontHandle, int VerticalFlag DEFAULTPARAM(= FALSE)) | フォントハンドルを使用した文字列の１文字毎の情報を取得する |
| int GetDrawExtendFormatStringCharInfoToHandle(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, int FontHandle, const TCHAR* FormatString, ...) | フォントハンドルを使用した書式付き文字列の１文字毎の情報を取得する |
| int GetDrawStringKerningPairInfoToHandle(const TCHAR* PairChar, int* KernAmount, int FontHandle) | フォントハンドルを使用した二つの文字のペアのカーニング情報を取得する( PairChar:カーニング情報を調べるペアとなる2文字の文字列( 2文字以上あっても先頭の2文字だけ使用されます )  KernAmount:2文字目の文字を基本の位置からずらすドット数を代入するint型変数のアドレス ) |
| int BltStringSoftImageToHandle(int x, int y, const TCHAR* StrData, int DestSIHandle, int DestEdgeSIHandle , int FontHandle, int VerticalFlag DEFAULTPARAM(= FALSE)) | ソフトウエアイメージハンドルに文字列を描画する( フォントハンドル使用版 ) |

## 時間・乱数関連

| 関数 | 内容 |
| ---- | ---- |
| int SleepThread(int WaitTime) | 指定の時間だけスレッドを眠らせる |
| ULONGLONG GetNowSysPerformanceCount(void) | OSが提供する高精度カウンタの現在の値を得る |
| ULONGLONG GetSysPerformanceFrequency(void) | OSが提供する高精度カウンタの周波数( 1秒辺りのカウント数 )を得る |
| ULONGLONG ConvSysPerformanceCountToSeconds(ULONGLONG Count) | OSが提供する高精度カウンタの値を秒の値に変換する |
| ULONGLONG ConvSysPerformanceCountToMilliSeconds(ULONGLONG Count) | OSが提供する高精度カウンタの値をミリ秒の値に変換する |
| ULONGLONG ConvSysPerformanceCountToMicroSeconds(ULONGLONG Count) | OSが提供する高精度カウンタの値をマイクロ秒の値に変換する |
| ULONGLONG ConvSysPerformanceCountToNanoSeconds(ULONGLONG Count) | OSが提供する高精度カウンタの値をナノ秒の値に変換する |
| ULONGLONG ConvSecondsToSysPerformanceCount(ULONGLONG Seconds) | 秒の値をOSが提供する高精度カウンタの値に変換する |
| ULONGLONG ConvMilliSecondsToSysPerformanceCount(ULONGLONG MilliSeconds) | ミリ秒の値をOSが提供する高精度カウンタの値に変換する |
| ULONGLONG ConvMicroSecondsToSysPerformanceCount(ULONGLONG MicroSeconds) | マイクロ秒の値をOSが提供する高精度カウンタの値に変換する |
| ULONGLONG ConvNanoSecondsToSysPerformanceCount(ULONGLONG NanoSeconds) | ナノ秒の値をOSが提供する高精度カウンタの値に変換する |
| DWORD GetMersenneTwisterRand(void) | メルセンヌ・ツイスターアルゴリズムで生成された乱数値を無加工で取得する |
| int GetBatteryLifePercent(void) | 電池の残量を % で取得する( 戻り値： 100=フル充電状態  0=充電残量無し ) |
| int SetUseConvertNormalFormatLoad(int UseFlag) | 画像ファイル読み込み時に DX_BASEIMAGE_FORMAT_NORMAL 以外の形式のイメージを DX_BASEIMAGE_FORMAT_NORMAL 形式のイメージに変換するかどうかを設定する( TRUE:変換処理を行う  FALSE:変換処理を行なわない( デフォルト ) ) |
| int GetUseConvertNormalFormatLoad(void) | 画像ファイル読み込み時に DX_BASEIMAGE_FORMAT_NORMAL 以外の形式のイメージを DX_BASEIMAGE_FORMAT_NORMAL 形式のイメージに変換するかどうかを取得する( TRUE:変換処理を行う  FALSE:変換処理を行なわない( デフォルト ) ) |
| int ConvertNormalFormatBaseImage(BASEIMAGE* BaseImage, int ReleaseOrigGraphData DEFAULTPARAM(= TRUE)) | DX_BASEIMAGE_FORMAT_NORMAL 以外の形式のイメージを DX_BASEIMAGE_FORMAT_NORMAL 形式のイメージに変換する |

## ログ・エラー関連

| 関数 | 内容 |
| ---- | ---- |
| int GetLastErrorCode(void) | 最後に発生したエラーのエラーコードを取得する( 戻り値　0:エラーが発生していない、又はエラーコード出力に対応したエラーが発生していない　　0以外：エラーコード、DX_ERRORCODE_WIN_DESKTOP_24BIT_COLOR など ) |
| int GetLastErrorMessage(TCHAR* StringBuffer, int StringBufferBytes) | 最後に発生したエラーのエラーメッセージを指定の文字列バッファに取得する |
| int LogFileAdd(const TCHAR* String) | ログファイル( Log.txt ) に文字列を出力する |
| int LogFileAddWithStrLen(const TCHAR* String, size_t StringLength) | ログファイル( Log.txt ) に文字列を出力する |
| int LogFileFmtAdd(const TCHAR* FormatString, ...) | 書式付きで ログファイル( Log.txt ) に文字列を出力する( 書式は printf と同じ ) |
| int LogFileTabAdd(void) | ログファイル( Log.txt ) に出力する文字列の前に付けるタブの数を一つ増やす |
| int LogFileTabSub(void) | ログファイル( Log.txt ) に出力する文字列の前に付けるタブの数を一つ減らす |
| int AppLogAdd(const TCHAR* String, ...) | LogFileFmtAdd と同じ機能の関数 |
| int SetOutApplicationSystemLogValidFlag(int Flag) | ログファイル( Log.txt ) にＤＸライブラリ内部のログ出力を行うかどうか設定する( TRUE:ＤＸライブラリ内部のログ出力を行う( デフォルト )  FALSE:ＤＸライブラリ内部のログ出力を行わない ) |
| int SetApplicationLogFileName(const TCHAR* FileName) | ログファイルの名前を設定する( Log.txt 以外にしたい場合に使用 ) |
| int SetUseDateNameLogFile(int Flag) | ログファイル名に日付をつけるかどうかをセットする( TRUE:付ける  FALSE:付けない( デフォルト ) ) |
| int SetLogDrawOutFlag(int DrawFlag) | printfDx の結果を画面に出力するかどうかを設定する、TRUE:出力を行う  FALSE:出力を行わない( printfDx を実行すると内部で SetLogDrawOutFlag( TRUE ) ; が呼ばれます ) |
| int GetLogDrawFlag(void) | printfDx の結果を画面に出力するかどうかの設定を取得する( 戻り値  TRUE:出力を行う  FALSE:出力を行わない ) |
| int SetLogDrawArea(int x1, int y1, int x2, int y2) | printfDx の結果を画面に出力する際の描画する領域を設定する |

## OS連携(クリップボード/メール/INI)関連

| 関数 | 内容 |
| ---- | ---- |
| int GetClipboardText(TCHAR* DestBuffer, int DestBufferBytes DEFAULTPARAM(= -1)) | クリップボードに格納されているテキストデータを読み出す( DestBuffer:文字列を格納するバッファの先頭アドレス   戻り値  -1:クリップボードにテキストデータが無い  -1以外:クリップボードに格納されている文字列データのサイズ( 単位:byte ) ) |
| int SetClipboardText(const TCHAR* Text) | クリップボードにテキストデータを格納する |
| int GetPrivateProfileStringDx(const TCHAR* AppName, const TCHAR* KeyName, const TCHAR* Default, TCHAR* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const TCHAR* IniFilePath, int IniFileCharCodeFormat DEFAULTPARAM(= -1) ) | GetPrivateProfileString のＤＸライブラリ版 |
| int GetPrivateProfileIntDx(const TCHAR* AppName, const TCHAR* KeyName, int          Default, const TCHAR* IniFilePath, int IniFileCharCodeFormat DEFAULTPARAM(= -1) ) | GetPrivateProfileInt のＤＸライブラリ版 |
| int GetPrivateProfileStringDxForMem(const TCHAR* AppName, const TCHAR* KeyName, const TCHAR* Default, TCHAR* ReturnedStringBuffer, size_t ReturnedStringBufferBytes, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat DEFAULTPARAM(= -1) ) | GetPrivateProfileStringDx のメモリから読み込む版 |
| int GetPrivateProfileIntDxForMem(const TCHAR* AppName, const TCHAR* KeyName, int          Default, const void* IniFileImage, size_t IniFileImageBytes, int IniFileCharCodeFormat DEFAULTPARAM(= -1) ) | GetPrivateProfileIntDx のメモリから読み込む版 |
| int MailApp_Send(const TCHAR* MailAddr DEFAULTPARAM(= NULL), const TCHAR* MailCCAddr DEFAULTPARAM(= NULL), const TCHAR* MailBCCAddr DEFAULTPARAM(= NULL), const TCHAR* Subject DEFAULTPARAM(= NULL), const TCHAR* Text DEFAULTPARAM(= NULL)) |  |

## その他(初期化・システム全般)

| 関数 | 内容 |
| ---- | ---- |
| int DxLib_GlobalStructInitialize(void) | ライブラリの内部で使用している構造体をゼロ初期化して、DxLib_Init の前に行った設定を無効化する( DxLib_Init の前でのみ有効 ) |
| int DxLib_IsInit(void) | ライブラリが初期化されているかどうかを取得する( 戻り値: TRUE=初期化されている  FALSE=されていない ) |
| int SetNotDrawFlag(int Flag) | ＤＸライブラリの描画機能を使うかどうかを設定する( TRUE:使用しない  FALSE:使用する( デフォルト ) ) |
| int SetUseTimeStampFlag(int UseFlag) | ログファイル( Log.txt ) に出力する文字列の前に起動してからの時間を付けるかどうかを設定する( TRUE:付ける( デフォルト)  FALSE:付けない ) |
| int putsDx(const TCHAR* String, int NewLine DEFAULTPARAM(= TRUE)) | puts と同じ引数で画面に文字列を表示するための関数 |
| int SetConnectTimeOutWait(int Time) | 接続のタイムアウトまでの時間を設定する |
| int Paint(int x, int y, unsigned int FillColor, ULONGLONG BoundaryColor DEFAULTPARAM(= ULL_PARAM(0xffffffffffffffff))) | 指定点から境界色があるところまで塗りつぶす(境界色を -1 にすると指定点の色の領域を塗りつぶす) |
| int SetUserScreenImage(void* Image, int PixelFormat ) | 画面のメモリイメージをセットする( DxLib_Init の前で呼ぶ必要がある( DxLib_Init の前に一度でも呼んでいれば、DxLib_Init 後は Image のアドレスのみの変更目的で呼ぶことは可能 )、PixelFormat に DX_USER_SCREEN_PIXEL_FORMAT_R5G6B5 又は DX_USER_SCREEN_PIXEL_FORMAT_X8R8G8B8 の二つ以外を指定した場合はＤＸライブラリの描画関数は一切使用できなくなります ) |
| int GetDisplayMaxResolution(int* SizeX, int* SizeY, int DisplayIndex DEFAULTPARAM(= 0)) | ディスプレイの最大解像度を取得する |
| float GetFPS(void) | フレームレート( １秒間に呼ばれる ScreenFlip の回数 )を取得する |
| int CreateVertexBuffer(int VertexNum, int VertexType ) | 頂点バッファを作成する( -1:エラー  0以上:頂点バッファハンドル ) |
| int DeleteVertexBuffer(int VertexBufHandle) | 頂点バッファを削除する |
| int InitVertexBuffer(void) | すべての頂点バッファを削除する |
| int SetVertexBufferData(int SetIndex, const void* VertexArray, int VertexNum, int VertexBufHandle) | 頂点バッファに頂点データを転送する |
| void* GetBufferVertexBuffer(int VertexBufHandle) | 頂点バッファハンドルの頂点バッファのアドレスを取得する |
| int UpdateVertexBuffer(int VertexBufHandle, int UpdateStartIndex, int UpdateVertexNum) | 頂点バッファハンドルの頂点バッファへの変更を適用する( GetBufferVertexBuffer で取得したバッファへの変更を反映する ) |
| int CreateIndexBuffer(int IndexNum, int IndexType ) | インデックスバッファを作成する( -1:エラー　0以上：インデックスバッファハンドル ) |
| int DeleteIndexBuffer(int IndexBufHandle) | インデックスバッファを削除する |
| int InitIndexBuffer(void) | すべてのインデックスバッファを削除する |
| int SetIndexBufferData(int SetIndex, const void* IndexArray, int IndexNum, int IndexBufHandle) | インデックスバッファにインデックスデータを転送する |
| void* GetBufferIndexBuffer(int IndexBufHandle) | インデックスバッファハンドルのインデックスバッファのアドレスを取得する |
| int UpdateIndexBuffer(int IndexBufHandle, int UpdateStartIndex, int UpdateIndexNum) | インデックスバッファハンドルのインデックスバッファへの変更を適用する( GetBufferIndexBuffer で取得したバッファへの変更を反映する ) |
| int GetMaxPrimitiveCount(void) | グラフィックスデバイスが対応している一度に描画できるプリミティブの最大数を取得する |
| int GetMaxVertexIndex(void) | グラフィックスデバイスが対応している一度に使用することのできる最大頂点数を取得する |
| int SetMaterialParam(MATERIALPARAM Material) | ３Ｄ描画のライティング計算で使用するマテリアルパラメータを設定する |
| int SetUseSpecular(int UseFlag) | ３Ｄ描画にスペキュラを使用するかどうかを設定する |
| int GetTexFormatIndex(const IMAGEFORMATDESC* Format) | テクスチャフォーマットのインデックスを得る |
| int GetUseMaskScreenFlag(void) | マスクスクリーンを使用するかどうかを取得する |
| int GetMaskBaseImageInfo(BASEIMAGE* BaseImage, int MaskHandle) | マスクハンドルが持つマスクイメージのBASEIMAGEデータを取得する( フォーマットが変更されるような操作をすると正常に動作しなくなります、あと、ReleaseBaseImage は実行する必要はありません ) |
| int CreateMaskFromMem(const void* FileImage, int FileImageSize) | メモリ上にある画像ファイルイメージを読み込みマスクハンドルを作成する |
| int CreateDivMaskFromMem(const void* FileImage, int FileImageSize, int AllNum, int XNum, int YNum, int XSize, int YSize, int* HandleArray) | メモリ上にある画像ファイルイメージを分割読み込みしてマスクハンドルを作成する |
| int GetMaskScreenData(int x1, int y1, int x2, int y2, int MaskHandle) | マスクスクリーンの指定矩形部分をマスクハンドルに転送する |
| int GetMaskUseFlag(void) | マスクスクリーンを使用する設定になっているかどうかを取得する |
| int GetDrawStringSize(int* SizeX, int* SizeY, int* LineCount, const TCHAR* String, int StrLen, int VerticalFlag DEFAULTPARAM(= FALSE)) | デフォルトフォントハンドルを使用した文字列の描画幅・高さ・行数を取得する |
| int GetDrawFormatStringSize(int* SizeX, int* SizeY, int* LineCount, const TCHAR* FormatString, ...) | デフォルトフォントハンドルを使用した書式付き文字列の描画幅・高さ・行数を取得する |
| int GetDrawExtendStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const TCHAR* String, int StrLen, int VerticalFlag DEFAULTPARAM(= FALSE)) | デフォルトフォントハンドルを使用した文字列の描画幅・高さ・行数を取得する( 拡大率付き ) |
| int GetDrawExtendFormatStringSize(int* SizeX, int* SizeY, int* LineCount, double ExRateX, double ExRateY, const TCHAR* FormatString, ...) | デフォルトフォントハンドルを使用した書式付き文字列の描画幅・高さ・行数を取得する( 拡大率付き ) |
| int GetDrawStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const TCHAR* String, int StrLen, int VerticalFlag DEFAULTPARAM(= FALSE)) | デフォルトフォントハンドルを使用した文字列の１文字毎の情報を取得する |
| int GetDrawFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, const TCHAR* FormatString, ...) | デフォルトフォントハンドルを使用した書式付き文字列の１文字毎の情報を取得する |
| int GetDrawExtendStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const TCHAR* String, int StrLen, int VerticalFlag DEFAULTPARAM(= FALSE)) | デフォルトフォントハンドルを使用した文字列の１文字毎の情報を取得する |
| int GetDrawExtendFormatStringCharInfo(DRAWCHARINFO* InfoBuffer, size_t InfoBufferSize, double ExRateX, double ExRateY, const TCHAR* FormatString, ...) | デフォルトフォントハンドルを使用した書式付き文字列の１文字毎の情報を取得する |
| int GetDrawStringKerningPairInfo(const TCHAR* PairChar, int* KernAmount) | デフォルトフォントハンドルを使用した二つの文字のペアのカーニング情報を取得する( PairChar:カーニング情報を調べるペアとなる2文字の文字列( 2文字以上あっても先頭の2文字だけ使用されます )  KernAmount:2文字目の文字を基本の位置からずらすドット数を代入するint型変数のアドレス ) |
| int MultiByteCharCheck(const char* Buf, int CharSet ) | ２バイト文字か調べる( TRUE:２バイト文字  FALSE:１バイト文字 ) |
| int CreateBmpInfo(BITMAPINFO* BmpInfo, int Width, int Height, int Pitch, const void* SrcGrData, void** DestGrData) | 24bitカラー形式のビットマップデータからＢＭＰデータを構築する |
| int GetImageSize_File(const TCHAR* FileName, int* SizeX, int* SizeY) | 画像ファイルの横ピクセル数と縦ピクセル数を取得する |
| int GetImageSize_Mem(const void* FileImage, int FileImageSize, int* SizeX, int* SizeY) | メモリ上に展開された画像ファイルの横ピクセル数と縦ピクセル数を取得する |
| int SetUseFastLoadFlag(int Flag) | 高速読み込みルーチンを使用するかどうかを設定する( TRUE:使用する( デフォルト )  FALSE:使用しない ) |
