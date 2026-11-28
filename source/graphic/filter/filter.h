#pragma once

// フィルター( GraphFilter 系 )の種類
#define DX_GRAPH_FILTER_MONO                (0)  // モノトーン
#define DX_GRAPH_FILTER_GAUSS               (1)  // ガウス
#define DX_GRAPH_FILTER_DOWN_SCALE          (2)  // 縮小
#define DX_GRAPH_FILTER_BRIGHT_CLIP         (3)  // 明るさクリップ
#define DX_GRAPH_FILTER_BRIGHT_SCALE        (4)  // 指定の明るさ領域を拡大
#define DX_GRAPH_FILTER_HSB                 (5)  // 色相・彩度・明度
#define DX_GRAPH_FILTER_INVERT              (6)  // 階調の反転
#define DX_GRAPH_FILTER_LEVEL               (7)  // レベル補正
#define DX_GRAPH_FILTER_TWO_COLOR           (8)  // 2階調化
#define DX_GRAPH_FILTER_GRADIENT_MAP        (9)  // グラデーションマップ
#define DX_GRAPH_FILTER_REPLACEMENT         (10) // 色の置換
#define DX_GRAPH_FILTER_BILATERAL_BLUR      (11) // バイラテラルブラー
#define DX_GRAPH_FILTER_PREMUL_ALPHA        (12) // 通常のαチャンネル付き画像 → 乗算済みアルファ画像
#define DX_GRAPH_FILTER_INTERP_ALPHA        (13) // 乗算済みアルファ画像 → 通常のαチャンネル付き画像
#define DX_GRAPH_FILTER_YUV_TO_RGB          (14) // YUV → RGB
#define DX_GRAPH_FILTER_Y2UV1_TO_RGB        (15) // YUV → RGB( UV が Y より小さい画像 )
#define DX_GRAPH_FILTER_YUV_TO_RGB_RRA      (16) // YUV → RGB( 右側半分の R をαとして扱う )
#define DX_GRAPH_FILTER_Y2UV1_TO_RGB_RRA    (17) // Y2UV1 の RRA 版
#define DX_GRAPH_FILTER_BICUBIC_SCALE       (18) // バイキュービックの拡大縮小
#define DX_GRAPH_FILTER_LANCZOS3_SCALE      (19) // Lanczos-3 の拡大縮小
#define DX_GRAPH_FILTER_SSAO                (20) // SSAO( 未対応。深度画像が必要なため、3D の実装後 )
#define DX_GRAPH_FILTER_FLOAT_COLOR_SCALE   (21) // float 型の色のスケーリング
#define DX_GRAPH_FILTER_PMA_BRIGHT_CLIP     (22) // 乗算済みアルファ画像用 ( 22〜30 )
#define DX_GRAPH_FILTER_PMA_BRIGHT_SCALE    (23)
#define DX_GRAPH_FILTER_PMA_HSB             (24)
#define DX_GRAPH_FILTER_PMA_INVERT          (25)
#define DX_GRAPH_FILTER_PMA_LEVEL           (26)
#define DX_GRAPH_FILTER_PMA_TWO_COLOR       (27)
#define DX_GRAPH_FILTER_PMA_GRADIENT_MAP    (28)
#define DX_GRAPH_FILTER_PMA_REPLACEMENT     (29)
#define DX_GRAPH_FILTER_PMA_BILATERAL_BLUR  (30)
#define DX_GRAPH_FILTER_NUM                 (31)

// ブレンド( GraphBlend 系 )の種類
#define DX_GRAPH_BLEND_NORMAL               (0)  // 通常
#define DX_GRAPH_BLEND_RGBA_SELECT_MIX      (1)  // RGBA の要素を選択して合成
#define DX_GRAPH_BLEND_MULTIPLE             (2)  // 乗算
#define DX_GRAPH_BLEND_DIFFERENCE           (3)  // 減算
#define DX_GRAPH_BLEND_ADD                  (4)  // 加算
#define DX_GRAPH_BLEND_SCREEN               (5)  // スクリーン
#define DX_GRAPH_BLEND_OVERLAY              (6)  // オーバーレイ
#define DX_GRAPH_BLEND_DODGE                (7)  // 覆い焼き
#define DX_GRAPH_BLEND_BURN                 (8)  // 焼き込み
#define DX_GRAPH_BLEND_DARKEN               (9)  // 比較(暗)
#define DX_GRAPH_BLEND_LIGHTEN              (10) // 比較(明)
#define DX_GRAPH_BLEND_SOFTLIGHT            (11) // ソフトライト
#define DX_GRAPH_BLEND_HARDLIGHT            (12) // ハードライト
#define DX_GRAPH_BLEND_EXCLUSION            (13) // 除外
#define DX_GRAPH_BLEND_NORMAL_ALPHACH       (14) // αチャンネル付き画像の通常合成
#define DX_GRAPH_BLEND_ADD_ALPHACH          (15) // αチャンネル付き画像の加算合成
#define DX_GRAPH_BLEND_MULTIPLE_A_ONLY      (16) // アルファチャンネルのみの乗算
#define DX_GRAPH_BLEND_PMA_NORMAL           (17) // 乗算済みアルファ画像用 ( 17〜33、35 )
#define DX_GRAPH_BLEND_PMA_RGBA_SELECT_MIX  (18)
#define DX_GRAPH_BLEND_PMA_MULTIPLE         (19)
#define DX_GRAPH_BLEND_PMA_DIFFERENCE       (20)
#define DX_GRAPH_BLEND_PMA_ADD              (21)
#define DX_GRAPH_BLEND_PMA_SCREEN           (22)
#define DX_GRAPH_BLEND_PMA_OVERLAY          (23)
#define DX_GRAPH_BLEND_PMA_DODGE            (24)
#define DX_GRAPH_BLEND_PMA_BURN             (25)
#define DX_GRAPH_BLEND_PMA_DARKEN           (26)
#define DX_GRAPH_BLEND_PMA_LIGHTEN          (27)
#define DX_GRAPH_BLEND_PMA_SOFTLIGHT        (28)
#define DX_GRAPH_BLEND_PMA_HARDLIGHT        (29)
#define DX_GRAPH_BLEND_PMA_EXCLUSION        (30)
#define DX_GRAPH_BLEND_PMA_NORMAL_ALPHACH   (31)
#define DX_GRAPH_BLEND_PMA_ADD_ALPHACH      (32)
#define DX_GRAPH_BLEND_PMA_MULTIPLE_A_ONLY  (33)
#define DX_GRAPH_BLEND_MASK                 (34) // マスク( 元画像のαを優先 )
#define DX_GRAPH_BLEND_PMA_MASK             (35)
#define DX_GRAPH_BLEND_NUM                  (36)

// DX_GRAPH_BLEND_RGBA_SELECT_MIX の、色の選択
#define DX_RGBA_SELECT_SRC_R                (0)
#define DX_RGBA_SELECT_SRC_G                (1)
#define DX_RGBA_SELECT_SRC_B                (2)
#define DX_RGBA_SELECT_SRC_A                (3)
#define DX_RGBA_SELECT_BLEND_R              (4)
#define DX_RGBA_SELECT_BLEND_G              (5)
#define DX_RGBA_SELECT_BLEND_B              (6)
#define DX_RGBA_SELECT_BLEND_A              (7)
#define DX_RGBA_SELECT_SRC_INV_R            (8)
#define DX_RGBA_SELECT_SRC_INV_G            (9)
#define DX_RGBA_SELECT_SRC_INV_B            (10)
#define DX_RGBA_SELECT_SRC_INV_A            (11)
#define DX_RGBA_SELECT_BLEND_INV_R          (12)
#define DX_RGBA_SELECT_BLEND_INV_G          (13)
#define DX_RGBA_SELECT_BLEND_INV_B          (14)
#define DX_RGBA_SELECT_BLEND_INV_A          (15)

// 明るさクリップ( DX_GRAPH_FILTER_BRIGHT_CLIP )の、比較の種類( 本家の値 )
#ifndef DX_CMP_LESS
#define DX_CMP_LESS    (2) // 基準より小さい部分
#endif
#ifndef DX_CMP_GREATER
#define DX_CMP_GREATER (5) // 基準より大きい部分
#endif

// 画像にフィルター処理を行う( 戻り値 0:成功 -1:失敗 )
// ( 追加の引数は、フィルターの種類ごとに決まる。本家の GraphFilter と同じ )
int GraphFilter(int GrHandle, int FilterType, ...);
int GraphFilterBlt(int SrcGrHandle, int DestGrHandle, int FilterType, ...);
int GraphFilterRectBlt(int SrcGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int DestX, int DestY, int FilterType, ...);

// 二つの画像を、特殊効果付きでブレンドする
int GraphBlend(int GrHandle, int BlendGrHandle, int BlendRatio, int BlendType, ...);
int GraphBlendBlt(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int BlendRatio, int BlendType, ...);
int GraphBlendRectBlt(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int BlendX, int BlendY, int DestX, int DestY, int BlendRatio, int BlendType, ...);
int GraphBlendRectBlt2(int SrcGrHandle, int BlendGrHandle, int DestGrHandle, int SrcX1, int SrcY1, int SrcX2, int SrcY2, int BlendX1, int BlendY1, int BlendX2, int BlendY2, int DestX, int DestY, int BlendRatio, int BlendType, ...);

// GraphFilterBlt や GraphBlendBlt の結果を、出力先に転送するときのブレンドモード( DX_BLENDMODE_NOBLEND と DX_BLENDMODE_ALPHA のみ )
int SetGraphFilterBltBlendMode(int BlendMode);
// GraphBlend で、元画像とブレンド画像の大きさが違うときの拡大縮小( TRUE:バイリニア( 既定 ) FALSE:ネアレスト )
int SetGraphBlendScalingFilterMode(int IsBilinearFilter);
