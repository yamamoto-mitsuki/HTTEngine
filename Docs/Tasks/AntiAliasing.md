参照：[PostProcess.h・.cpp](../../project/HTTEngine/Graphics/PostEffect/PostProcess.cpp)・[LensPass.cpp（最後のパス）](../../project/HTTEngine/Graphics/PostEffect/LensPass.cpp)・[BloomPass.h・.cpp（パスの作り方の手本）](../../project/HTTEngine/Graphics/PostEffect/BloomPass.cpp)・[SceneRenderer.cpp（RenderToTexture・RenderToWindow）](../../project/HTTEngine/Graphics/Renderer/SceneRenderer.cpp)・[RootSignatureManager.cpp（NameToRole）](../../project/HTTEngine/Graphics/Pipeline/RootSignatureManager.cpp)・[Fullscreen.VS.shader](../../project/HTTEngine/Shader/Data/Post/Fullscreen.VS.shader)・[Texture.hlsli.shader（gSamplerClamp）](../../project/HTTEngine/Shader/Data/Resources/Texture.hlsli.shader)・[8章 描画](../Reference/08-Rendering.md)
外：[FXAA の説明（Timothy Lottes・NVIDIA のホワイトペーパー）](https://developer.download.nvidia.com/assets/gamedev/files/sdk/11/FXAA_WhitePaper.pdf)・[FXAA 3.11 の解説（Simon Rodriguez「Implementing FXAA」。手順ごとの図がある）](http://blog.simonrodriguez.fr/articles/2016/07/implementing_fxaa.html)・[Brian Karis「Tone mapping」（HDR の色を明るさで割ってから混ぜる・戻す）](http://graphicrants.blogspot.com/2013/12/tone-mapping.html)

# アンチエイリアス 段階1：FXAA

ブランチ：`feature/AntiAliasing`（`develop` の 243e82a から）。
12-07：方法を比べ、最後の目標は TAA。段階1 は、いったん SMAA にしたが、**FXAA に決めた**（SMAA は表のテクスチャ2枚を外から持ってくる必要があり、全部を自分で書ける FXAA にした）。
12-07：6章を 4 つとも案のとおりに決め、4章に写経のコード（パートA〜G）を書いた。
答え合わせ：同じコードを写し（scratchpad の worktree・ブランチ `answer-anti-aliasing`・subst V:）に入れ、Debug はエラー 0（警告は DirectXTex の前からある物だけ）。Debug の Sandbox を `AntiAliasingTest` で 30 秒動かし、落ちない・Shader のコンパイルが通る・`AntiAliasing=1`（FXAA）で起動するのを見た。見た目（7章）は手で確かめる。
12-07：頼まれて、写しの差分（4章のパートA〜G と同じ）を**本体の `feature/AntiAliasing` へ直接入れた**（写経はしない）。本体でも Debug・Release ともエラー 0・警告 0（DirectXTex は前のビルドの物が使われ、作り直されなかった）。どちらも Sandbox を `AntiAliasingTest` で 30 秒動かして落ちない・ログに `FXAAPass::Initialize`・`AntiAliasing=1`・エラーと警告の行は 0。見た目（7章の「手で」）はまだ。

## 1. 頼まれたこと
- アンチエイリアスを入れる。
- 比べた結果（12-07）：
  - トゥーンの影の境目・リムライト・ハイライトのギザギザはポリゴンの中にあるので、MSAA では直らない。深度を読む処理（深度プリパス・影の量の画面・被写界深度・自分のポストエフェクト）も多く、MSAA に合わせ続ける手間が出る。→ MSAA は飛ばす。
  - FXAA は 1 フレームの絵だけを見て縁を探し、隣と混ぜる。外の物は要らず、シェーダー 1 つで書ける。ポリゴンの中のギザギザにも効く。少しぼやける（Subpix で弱められる）。
  - 段階2 の TAA は、ちらつき・細い線に一番効き、DLSS・FSR と同じ材料（ジッター・モーションベクトル）を使う（8章）。

## 2. 今の形
- 3D は HDR の `postRT_` に描く。大きさは `InitializePost` の大きさ（ゲームの解像度）で、ポストエフェクトはこの大きさのまま進む。
- `PostProcess::Prepare`：ブルーム → 自分のポストエフェクト。`source_` が最後の HDR の絵。`work_`・`customWork_` を交互に描く先にしている。
- `PostProcess::Composite` → `LensPass::Render`：1 回のパスで、歪み・色収差・放射ブラー（HDR のまま）→ 露出・彩度・トーンマップ → 風の線・ビネット → ディザを掛ける。書く先は**画面の四角（rect）で、大きさを変えながら**書く（エディタのビュー・製品版の黒帯の内側）。
- AA は無い（どの絵も 1 サンプル）。

## 3. 決めたこと

### 3.1 掛ける場所：HDR の最後（レンズの前）
```
被写界深度 → 半透明 → ブルーム → 自分のポストエフェクト → ★FXAA → レンズ（歪み・トーンマップ・ディザ）→ ギズモの線 → UI
```
- **ゲームの解像度のまま掛ける**。レンズは画面の大きさへ引き伸ばすので、その後ではピクセルが 1 対 1 でなくなり、「隣のピクセル」を読む FXAA が合わない。
- **歪み・色収差の前**。歪んだ後の縁は斜めにぼけていて、縁として読みにくい。
- **ディザの前**。ディザの粒を縁と間違えないように（ディザは今も画面へ書く一番最後なので、何もしなくてもそうなる）。
- ギズモの線・UI は後に描くので掛からない（線・文字はぼけない）。
- `LensPass` は変えない。

| 比べた案 | 良くない所 |
|---|---|
| トーンマップの後（レンズを「トーンマップの段」と「仕上げの段」に分け、間に入れる） | 色収差・放射ブラーが HDR でなくなり、今の見た目（明るい所ほど筋が明るい）が変わる。パスが2つ増える |
| レンズの後（画面の大きさ） | 上の「1 対 1 でない」問題。黒帯の四角の外まで読んでしまう |

### 3.2 HDR のまま掛けるための工夫（明るさを縮めてから掛け、後で戻す）
FXAA は 0〜1 の、見た目に近い（ガンマを掛けた）色を前提にしている。HDR のまま混ぜると、明るさ 10 の縁と 0.1 の背景を半分ずつ混ぜても 5 になり、トーンマップの後ではどちらも白に近い＝縁が直らない。明るさの差で縁を探す所も、HDR では明るい所ばかりが縁になる。
そこで、FXAA の前後に変換を挟む。

```
縮める：c' = c / (1 + max(c.r, c.g, c.b))   … どんなに明るくても 1 未満に収まる（Karis の「戻せるトーンマップ」）
        e  = sqrt(c')                         … ガンマ 2 を掛けて、暗い所の差も縁として拾えるように
戻す  ：c' = e * e
        c  = c' / (1 - max(c'.r, c'.g, c'.b))
```
- 露出（`kExposure`。カメラの上書きを混ぜた後の値）を掛けてから縮め、戻した後に割る（画面で見える明るさで縁を探すため）。
- FXAA は線形で読んだ（ずらして読んだ）色をそのまま使うので、**縮めた絵を先に1枚作る**必要がある（読んだ後に縮めても間に合わない）。縮めるパスで、明るさ（Luma）も a に入れておく（FXAA は 1 ピクセルにつき明るさを 10 回以上読むので、毎回計算しない）。
- 縮めた絵は HDR の作業用の絵（R16G16B16A16_FLOAT）に書く。中身は 0〜1 だが、8 ビットより細かく持てる。

### 3.3 パスの並び
| パス | 読む | 書く | Shader |
|---|---|---|---|
| 0. 縮める | `source_`（HDR） | 作業用の絵 A（rgb＝縮めた色・a＝明るさ） | `FullscreenVS`＋`FXAAEncodePS` |
| 1. FXAA（＋戻す） | A | 作業用の絵 B（HDR） | `FullscreenVS`＋`FXAAPS` |

- A・B は `work_`・`customWork_` を使い回す（新しい絵は作らない）。`source_` でない方を A、A でない方を B にする。B が `source_` と同じ絵になってもよい（`source_` は 0 で読み終わっている）。
- `RenderTextureFormat`・`TextureManager`・シェーダーの検索パス・`HTTEngine.props` は変えない（SMAA で要った物は全部要らなくなった）。

### 3.4 FXAA の手順（4.1 の Shader の番号と同じ）
1. **縁か**：上下左右と自分の明るさの、一番明るい − 一番暗い が小さければ何もしない（明るい所ほど大きな差が要る。暗い所は Edge Threshold Min で下を止める）。
2. **斜めの 4 つ**も読む。
3. **細かいギザギザ**：周り 8 つの平均と自分の差が大きいほど（1 ピクセルだけ飛び出た点・細い線ほど）ぼかす量を増やす（Subpix）。
4. **縁は横向きか縦向きか**：上下の変わり方と左右の変わり方を比べる。
5. **縁は自分のどちら側か**：差の大きい方（上か下・左か右）。
6. **縁の端を探す**：自分と隣のピクセルの間（縁の上）を、縁に沿って両方向へ進む。線形で読むと両側の平均の明るさになるので、それが最初の平均から大きく外れたら「縁が終わった」。歩幅は近くは 1 ピクセル、遠くは 1.5・2・4・8 と大きくする（12 回まで）。
7. **混ぜる量**：近い方の端からの距離で決める。端に近いピクセルほど多く混ぜる（階段の一段を、斜めの線に見えるように埋める）。端の明るさの向きを見て、階段の外の角の側だけを埋める。
8. **ずらして読む**：縁を横切る向きに、7 と 3 の大きい方だけずらして線形で読む（ずらした分だけ隣と混ざる）。

### 3.5 ビューごとの扱い
| ビュー | 掛けるか |
|---|---|
| Game ビュー（`All`） | 掛ける |
| 製品版のウィンドウ（`All`） | 掛ける |
| Scene ビュー（`NoLens`） | 掛ける（色の調整と同じ。絵が動かないので、ギズモ・クリックの位置とずれない） |
| ポストエフェクトを全部外したビュー（`None`） | 掛けない |

### 3.6 調整項目（GlobalVariables の PostEffect → AntiAliasing）
| 名前 | 初めの値 | 中身 |
|---|---|---|
| Mode | `FXAA` | `None`／`FXAA`。段階2 で `TAA` を足す |
| Subpix | 0.75 | 細かいギザギザをぼかす強さ（0〜1）。下げるとテクスチャ・細い線がくっきり残り、上げるとなめらかだがぼやける |
| EdgeThreshold | 0.166 | 縁とみなす明るさの差（近くの一番明るい所に対する割合）。0.125 で多く拾う・0.25 で少し |
| EdgeThresholdMin | 0.0833 | 暗い所で、これより小さい差は縁としない（暗い所の細かい模様を残す） |
| Debug | `None` | `None`／`Edges`（混ぜた所だけを、赤＝横向きの縁・緑＝縦向きの縁で出す。濃いほど多く混ぜた。縁でない所は暗くした元の絵） |

- 初めの値は FXAA 3.11 の初めの値と同じ。
- enum は `AntiAliasingMode`（`PostProcess.h`）・`FXAADebugView`（`FXAAPass.h`）。名前の一覧は magic_enum（`GlobalVariables::MakeEnumCombo`）。
- カメラごとの上書き（`PostParam`）には足さない（カメラで AA を切り替える場面が無い）。

## 4. 写経のコード（パートA〜G。A から順に写す）

### 4.1 Shader（パートA。`Shader/Data/Post/AntiAliasing/` に 4 つ置く。`Post/` はもう 26 ファイルあるので分ける。段階2 の TAA もここ）
エンジンの Shader の名前はフォルダを含まないので、`FXAAEncodePS`・`FXAAPS` になる。

`Post/AntiAliasing/AntiAliasing.hlsli.shader`（縮める・戻す。段階2 の TAA も使う）：
```hlsl
#META
stage: Include
#META_END

#HLSL
// ===== HDR の色 ⇔ 0〜1 の色（アンチエイリアスは 0〜1 の、見た目に近い色で掛ける）=====
// HDR のまま混ぜると、明るさ 10 の縁と 0.1 の背景を半分ずつ混ぜても 5 になり、トーンマップの後ではどちらも白に近い＝縁が直らない
// そこで、明るさで割って 0〜1 未満に縮め（Karis の戻せるトーンマップ）、ガンマ 2 を掛けてから掛け、後で戻す

// HDR → 0〜1（exposure は画面で見える明るさにそろえる倍率）
float32_t3 EncodeForAntiAliasing(float32_t3 hdr, float exposure)
{
    float32_t3 c = max(hdr * exposure, 0.0f); // 負の値は 0 に
    c /= 1.0f + max(c.r, max(c.g, c.b));      // どんなに明るくても 1 未満に収まる
    return sqrt(c);                           // 暗い所の差も縁として拾えるように
}

// 0〜1 → HDR（EncodeForAntiAliasing の逆）
float32_t3 DecodeFromAntiAliasing(float32_t3 encoded, float exposure)
{
    float32_t3 c = encoded * encoded;
    c /= max(1.0f - max(c.r, max(c.g, c.b)), 1.0e-4f); // 1 に近い所で割りすぎないように
    return c / exposure;
}

// 縮めた色の明るさ（目が感じる明るさに近い重み）
float LumaOf(float32_t3 encoded)
{
    return dot(encoded, float32_t3(0.299f, 0.587f, 0.114f));
}
#HLSL_END
```

`Post/AntiAliasing/FXAA.hlsli.shader`（2 つの PS の共通）：
```hlsl
#META
stage: Include
#META_END

#HLSL
#include "Resources/Texture.hlsli"
#include "Post/AntiAliasing/AntiAliasing.hlsli"

// FXAAPass::Param と同じ並び（16 バイト × 3）
struct FXAAParam
{
    float32_t2 texelSize;   // 1 ピクセルの UV（1/幅, 1/高さ）
    uint32_t sourceIndex;   // HDR の絵（縮める PS が読む）
    uint32_t encodedIndex;  // 縮めた絵（FXAA の PS が読む。a に明るさ）
    float exposure;         // 縮める前に掛け、戻した後に割る
    float subpix;           // 細かいギザギザ（1 ピクセルの点・線）をぼかす強さ（0〜1）
    float edgeThreshold;    // 縁とみなす明るさの差（近くの一番明るい所に対する割合）
    float edgeThresholdMin; // これより小さい差は、暗い所でも縁としない
    uint32_t debugView;     // FXAADebugView の番号
    float32_t3 padding;
};
ConstantBuffer<FXAAParam> gFXAA : register(b0);

// FullscreenVS の出力
struct VSOutput
{
    float32_t4 position : SV_Position;
    float32_t2 texcoord : TEXCOORD0;
};
#HLSL_END
```

`Post/AntiAliasing/FXAAEncode.PS.shader`（0. 縮める）：
```hlsl
#META
stage: PS
profile : ps_6_0
#META_END

#HLSL
#include "Post/AntiAliasing/FXAA.hlsli"

// HDR の絵を 0〜1 に縮め、a に明るさを入れる（FXAA は明るさだけで縁を探すので、毎回計算しないよう先に入れておく）
float32_t4 main(VSOutput input) : SV_TARGET
{
    float32_t3 hdr = gTextures[gFXAA.sourceIndex].SampleLevel(gSamplerClamp, input.texcoord, 0).rgb;
    float32_t3 encoded = EncodeForAntiAliasing(hdr, gFXAA.exposure);
    return float32_t4(encoded, LumaOf(encoded));
}
#HLSL_END
```

`Post/AntiAliasing/FXAA.PS.shader`（1. FXAA＋戻す。番号は 3.4 と同じ）：
```hlsl
#META
stage: PS
profile : ps_6_0
#META_END

#HLSL
#include "Post/AntiAliasing/FXAA.hlsli"

// 縁に沿って端を探すときの、1 回ごとの歩幅（ピクセル）。近くは細かく、遠くは大きく進む（FXAA 3.11 の品質 39 と同じ並び）
static const uint32_t kSearchStepCount = 12;
static const float kSearchSteps[kSearchStepCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f};

static const uint32_t kDebugEdges = 1; // FXAADebugView::Edges

// 縮めた絵を読む（線形。ピクセルの間を読むと、両側の平均になる）
float32_t4 SampleEncoded(float32_t2 uv)
{
    return gTextures[gFXAA.encodedIndex].SampleLevel(gSamplerClamp, uv, 0);
}

// 隣のピクセルの明るさ
float LumaAt(float32_t2 uv, int2 offset)
{
    return gTextures[gFXAA.encodedIndex].SampleLevel(gSamplerClamp, uv, 0, offset).a;
}

// 色を HDR へ戻して書く
float32_t4 Output(float32_t3 encoded)
{
    return float32_t4(DecodeFromAntiAliasing(encoded, gFXAA.exposure), 1.0f);
}

float32_t4 main(VSOutput input) : SV_TARGET
{
    float32_t2 uv = input.texcoord;
    float32_t2 texel = gFXAA.texelSize;
    float32_t4 center = SampleEncoded(uv);

    // ===== 1. 縁か：上下左右との明るさの差が小さければ、何もしない =====
    float lumaM = center.a;
    float lumaN = LumaAt(uv, int2(0, -1));
    float lumaS = LumaAt(uv, int2(0, 1));
    float lumaW = LumaAt(uv, int2(-1, 0));
    float lumaE = LumaAt(uv, int2(1, 0));
    float lumaMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
    float lumaMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
    float range = lumaMax - lumaMin;
    if (range < max(gFXAA.edgeThresholdMin, lumaMax * gFXAA.edgeThreshold))
    {
        // 明るい所ほど大きな差が要る（明るい所の小さな差は目立たない）。暗い所は edgeThresholdMin で下を止める
        return (gFXAA.debugView == kDebugEdges) ? Output(center.rgb * 0.3f) : Output(center.rgb);
    }

    // ===== 2. 斜めの 4 つ =====
    float lumaNW = LumaAt(uv, int2(-1, -1));
    float lumaNE = LumaAt(uv, int2(1, -1));
    float lumaSW = LumaAt(uv, int2(-1, 1));
    float lumaSE = LumaAt(uv, int2(1, 1));

    // ===== 3. 細かいギザギザ：周りの平均と自分の差が大きいほど（1 ピクセルだけ飛び出た点・線ほど）ぼかす =====
    float lumaNS = lumaN + lumaS;
    float lumaWE = lumaW + lumaE;
    float average = (2.0f * (lumaNS + lumaWE) + (lumaNW + lumaNE + lumaSW + lumaSE)) / 12.0f;
    float subpixA = saturate(abs(average - lumaM) / range);
    float subpixB = (-2.0f * subpixA + 3.0f) * subpixA * subpixA; // smoothstep の形
    float subpixOffset = subpixB * subpixB * gFXAA.subpix;

    // ===== 4. 縁は横向きか縦向きか（上下の変わり方と、左右の変わり方を比べる）=====
    float edgeHorizontal = abs(-2.0f * lumaM + lumaNS) * 2.0f + abs(-2.0f * lumaE + lumaNE + lumaSE) + abs(-2.0f * lumaW + lumaNW + lumaSW);
    float edgeVertical = abs(-2.0f * lumaM + lumaWE) * 2.0f + abs(-2.0f * lumaN + lumaNW + lumaNE) + abs(-2.0f * lumaS + lumaSW + lumaSE);
    bool isHorizontal = edgeHorizontal >= edgeVertical; // 横向きの縁（上と下で明るさが変わる）

    // ===== 5. 縁は自分のどちら側か（差の大きい方）=====
    float luma1 = isHorizontal ? lumaN : lumaW; // 上（縦向きの縁なら左）
    float luma2 = isHorizontal ? lumaS : lumaE; // 下（縦向きの縁なら右）
    float gradient1 = abs(luma1 - lumaM);
    float gradient2 = abs(luma2 - lumaM);
    bool is1Steepest = gradient1 >= gradient2;
    float gradientScaled = 0.25f * max(gradient1, gradient2); // 端に着いたと見なす差
    float stepLength = isHorizontal ? texel.y : texel.x;      // 縁を横切る向きの 1 ピクセル
    float lumaLocalAverage;
    if (is1Steepest)
    {
        stepLength = -stepLength; // 上（左）へ
        lumaLocalAverage = 0.5f * (luma1 + lumaM);
    }
    else
    {
        lumaLocalAverage = 0.5f * (luma2 + lumaM);
    }

    // ===== 6. 縁に沿って両方向へ進み、縁の端を探す =====
    // 縁の上（自分と隣のピクセルの間）を進むので、線形で読むと両側の平均の明るさになる
    float32_t2 edgeUv = uv;
    if (isHorizontal)
    {
        edgeUv.y += stepLength * 0.5f;
    }
    else
    {
        edgeUv.x += stepLength * 0.5f;
    }
    float32_t2 along = isHorizontal ? float32_t2(texel.x, 0.0f) : float32_t2(0.0f, texel.y); // 縁に沿う向きの 1 ピクセル
    float32_t2 uv1 = edgeUv - along * kSearchSteps[0];
    float32_t2 uv2 = edgeUv + along * kSearchSteps[0];
    float lumaEnd1 = SampleEncoded(uv1).a - lumaLocalAverage;
    float lumaEnd2 = SampleEncoded(uv2).a - lumaLocalAverage;
    bool reached1 = abs(lumaEnd1) >= gradientScaled; // 平均から大きく外れた＝縁が終わった
    bool reached2 = abs(lumaEnd2) >= gradientScaled;
    [loop]
    for (uint32_t i = 1; i < kSearchStepCount && !(reached1 && reached2); ++i)
    {
        if (!reached1)
        {
            uv1 -= along * kSearchSteps[i];
            lumaEnd1 = SampleEncoded(uv1).a - lumaLocalAverage;
            reached1 = abs(lumaEnd1) >= gradientScaled;
        }
        if (!reached2)
        {
            uv2 += along * kSearchSteps[i];
            lumaEnd2 = SampleEncoded(uv2).a - lumaLocalAverage;
            reached2 = abs(lumaEnd2) >= gradientScaled;
        }
    }

    // ===== 7. 近い方の端からの距離で、隣とどれだけ混ぜるかを決める =====
    // 端に近いピクセルほど多く混ぜる（階段の一段を、斜めの線に見えるように埋める）
    float distance1 = isHorizontal ? (uv.x - uv1.x) : (uv.y - uv1.y);
    float distance2 = isHorizontal ? (uv2.x - uv.x) : (uv2.y - uv.y);
    bool isDirection1 = distance1 < distance2;
    float distanceFinal = min(distance1, distance2);
    float edgeLength = distance1 + distance2;
    float pixelOffset = 0.5f - distanceFinal / edgeLength;
    // 近い方の端の明るさの向きが、自分の向きと逆のときだけ混ぜる（階段の内側でなく、外の角の側だけ埋める）
    bool isLumaCenterSmaller = lumaM < lumaLocalAverage;
    bool isCorrectVariation = ((isDirection1 ? lumaEnd1 : lumaEnd2) < 0.0f) != isLumaCenterSmaller;
    float edgeOffset = isCorrectVariation ? pixelOffset : 0.0f;

    // ===== 8. 縁を横切る向きにずらして読む（線形で読むので、ずらした分だけ隣と混ざる）=====
    float finalOffset = max(edgeOffset, subpixOffset);
    float32_t2 finalUv = uv;
    if (isHorizontal)
    {
        finalUv.y += finalOffset * stepLength;
    }
    else
    {
        finalUv.x += finalOffset * stepLength;
    }

    // --- 目で確かめる用：混ぜた所を色で出す（赤＝横向きの縁・緑＝縦向きの縁。濃いほど多く混ぜた）---
    if (gFXAA.debugView == kDebugEdges)
    {
        float strength = saturate(finalOffset * 2.0f);
        return Output(isHorizontal ? float32_t3(strength, 0.0f, 0.0f) : float32_t3(0.0f, strength, 0.0f));
    }
    return Output(SampleEncoded(finalUv).rgb);
}
#HLSL_END
```
- FXAA 3.11 との違い：12 回探しても端に着かなかったときの「もう 1 歩先と見なす」処理は入れていない（その縁は、探した所までを長さとして混ぜる）。12 回で約 26 ピクセル先まで探すので、ほとんどの縁は着く。
- `LumaAt` の `int2` のずらしは、コンパイルのときに決まる数でないといけない（`SampleLevel` の決まり）。上下左右・斜めは決まった数なので使える。6 の探す所は UV を足していく。

### 4.2 RootSignatureManager（パートB）
`RootSignatureManager.h` の `RootBind` の最後に 1 行：
```cpp
	PostEffect,           // 自分のポストエフェクトの共通の値（前の段の絵・深度の番号・画面の大きさ・時間・Weight。PS）
	FXAA,                 // FXAA のパラメータ（読む絵の番号・1 ピクセルの UV・露出・しきい値。PS）
};
```
`RootSignatureManager.cpp` の `NameToRole` の表の最後に 1 行：
```cpp
	    {"gPostEffect",           RootBind::PostEffect          },
	    {"gFXAA",                 RootBind::FXAA                },
	};
```

### 4.3 FXAAPass（パートC。新しいファイル 2 つ。`BloomPass` と同じ作り）
`Graphics/PostEffect/FXAAPass.h`：
```cpp
#pragma once
#include <cstdint>
#include <d3d12.h>
#include <wrl.h>
#include "HTTEngine/Graphics/RenderTarget/RenderTexture.h"
#include "HTTEngine/Graphics/Pipeline/RootSignatureManager.h"

/// <summary>
/// FXAA の途中を、目で確かめる用に出す
/// </summary>
enum class FXAADebugView {
	None,  // ふつうに掛ける
	Edges, // 混ぜた所だけを色で出す（赤＝横向きの縁・緑＝縦向きの縁。濃いほど多く混ぜた。縁でない所は暗くした元の絵）
};


/// <summary>
/// FXAA（1 枚の絵の明るさの差から縁を探し、縁を横切る向きに隣と混ぜるアンチエイリアス）
/// <para>HDR の絵を 0〜1 に縮めてから掛け、後で戻す（シェーダーは Post/AntiAliasing/ の下）</para>
/// </summary>
class FXAAPass {
public:
	// --- 調整項目（GlobalVariables から入る。初めの値は FXAA 3.11 と同じ）---
	float kSubpix = 0.75f;             // 細かいギザギザ（1 ピクセルの点・線）をぼかす強さ（0〜1）。下げるとくっきり、上げるとなめらか
	float kEdgeThreshold = 0.166f;     // 縁とみなす明るさの差（近くの一番明るい所に対する割合）。0.125 で多く拾う・0.25 で少し
	float kEdgeThresholdMin = 0.0833f; // 暗い所で、これより小さい差は縁としない（暗い所の細かい模様を残す）
	FXAADebugView debugView = FXAADebugView::None;

	void Initialize();

	/// <summary>
	/// source を読んで、アンチエイリアスを掛けた絵を output へ描く
	/// </summary>
	/// <param name="source">掛ける前の絵（HDR。PS で読める状態）</param>
	/// <param name="encoded">途中で縮めた絵を置く作業用の絵（source・output と同じ大きさの HDR。source と同じ絵は渡さない）</param>
	/// <param name="output">描く先（HDR。source と同じ絵でもよい。source は縮めるパスで読み終わっている）</param>
	/// <param name="exposure">露出（画面で見える明るさで縁を探すため、縮める前に掛け、戻した後に割る）</param>
	void Render(RenderTexture& source, RenderTexture& encoded, RenderTexture& output, float exposure);

private:
	// シェーダーの FXAAParam と同じ並びにすること
	struct Param {
		float texelSize[2] = {0.0f, 0.0f}; // 1 ピクセルの UV（1/幅, 1/高さ）
		uint32_t sourceIndex = 0;          // HDR の絵（縮めるパスが読む）
		uint32_t encodedIndex = 0;         // 縮めた絵（FXAA のパスが読む。a に明るさ）
		float exposure = 1.0f;
		float subpix = 0.75f;
		float edgeThreshold = 0.166f;
		float edgeThresholdMin = 0.0833f;
		uint32_t debugView = 0; // FXAADebugView の番号
		float padding[3] = {0.0f, 0.0f, 0.0f};
	};
	static_assert(sizeof(Param) == 48, "シェーダーの FXAAParam（16 バイト × 3）と大きさをそろえる");

	void CreateRootSignature();
	Microsoft::WRL::ComPtr<ID3D12PipelineState> CreatePSO(const char* psName);
	void Draw(RenderTexture& target, ID3D12PipelineState* pso, D3D12_GPU_VIRTUAL_ADDRESS paramCB); // 描く先を張り、その大きさで三角形を 1 枚描く

	RootSignatureInfo rsInfo_{};
	Microsoft::WRL::ComPtr<ID3D12PipelineState> encodePSO_; // 0：縮める（HDR → 0〜1。a に明るさ）
	Microsoft::WRL::ComPtr<ID3D12PipelineState> fxaaPSO_;   // 1：FXAA を掛けて、HDR へ戻す
};
```

`Graphics/PostEffect/FXAAPass.cpp`：
```cpp
#include "FXAAPass.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/Pipeline/ShaderPackageLoader.h"
#include "HTTEngine/Graphics/Profiling/GPUScope.h"
#include "HTTEngine/Graphics/Renderer/RenderContext.h"

using namespace Microsoft::WRL;

//=============================================================================
// 初期化
//=============================================================================
void FXAAPass::Initialize() {
	CreateRootSignature();
	encodePSO_ = CreatePSO("FXAAEncodePS");
	fxaaPSO_ = CreatePSO("FXAAPS");
	LogManager::Log("Initialized");
}


//=============================================================================
// RootSignature / PSO
//=============================================================================
// ===== RootSignature =====
// 2 つのパスで共有する（どちらも gFXAA・gTextures・gSamplerClamp だけ。全部を使う FXAAPS の反射から作る）
void FXAAPass::CreateRootSignature() {
	const ShaderReflection& vs = ShaderPackageLoader::GetShaderReflection("FullscreenVS");
	const ShaderReflection& ps = ShaderPackageLoader::GetShaderReflection("FXAAPS");
	auto resources = RootSignatureManager::MergeStages(vs.resources, ps.resources);
	rsInfo_ = RootSignatureManager::MakeRootSignatureInfo(resources);
}

// ===== PSO =====
ComPtr<ID3D12PipelineState> FXAAPass::CreatePSO(const char* psName) {
	IDxcBlob* vs = ShaderPackageLoader::GetShaderReflection("FullscreenVS").blob.Get();
	IDxcBlob* ps = ShaderPackageLoader::GetShaderReflection(psName).blob.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rsInfo_.rootSignature.Get();
	desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
	desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
	desc.InputLayout = {nullptr, 0}; // 頂点バッファを使わない
	desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState.DepthEnable = FALSE;
	desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
	desc.NumRenderTargets = 1;
	// 縮めた絵も、戻した絵も HDR（PostProcess の work_・customWork_）
	desc.RTVFormats[0] = RenderTexture::ToDXGIFormat(RenderTextureFormat::HDR);
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

	ComPtr<ID3D12PipelineState> pso;
	HRESULT hr = DirectXCommon::GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
	HTT_ASSERT_MSG(SUCCEEDED(hr), "FXAA PSO作成失敗");
	return pso;
}


//=============================================================================
// 描画
//=============================================================================
// ===== 掛ける =====
void FXAAPass::Render(RenderTexture& source, RenderTexture& encoded, RenderTexture& output, float exposure) {
	HTT_ASSERT_MSG(&source != &encoded, "縮めた絵の置き場に、元の絵と同じ絵は渡せません（読みながら書くことになる）");
	GPU_SCOPE(DirectXCommon::GetCommandList(), "FXAA");

	// --- 2 つのパスで同じ値を使うので、番号を両方入れて 1 回だけ送る ---
	Param param;
	param.texelSize[0] = 1.0f / static_cast<float>(source.GetWidth());
	param.texelSize[1] = 1.0f / static_cast<float>(source.GetHeight());
	param.sourceIndex = source.GetSRVSlot();
	param.encodedIndex = encoded.GetSRVSlot();
	param.exposure = (exposure > 0.0f) ? exposure : 1.0f; // 0 だと戻すときに割れない
	param.subpix = kSubpix;
	param.edgeThreshold = kEdgeThreshold;
	param.edgeThresholdMin = kEdgeThresholdMin;
	param.debugView = static_cast<uint32_t>(debugView);
	const D3D12_GPU_VIRTUAL_ADDRESS paramCB = RenderContext::PushFrameConstant(param);

	// --- 0. 縮める（source → encoded）---
	Draw(encoded, encodePSO_.Get(), paramCB);
	// --- 1. FXAA を掛けて戻す（encoded → output）---
	Draw(output, fxaaPSO_.Get(), paramCB);
}

// ===== 1 つのパス =====
void FXAAPass::Draw(RenderTexture& target, ID3D12PipelineState* pso, D3D12_GPU_VIRTUAL_ADDRESS paramCB) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// --- 描く先を張り、ビューポートをその大きさに合わせる ---
	target.PreDraw();
	D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(target.GetWidth()), static_cast<float>(target.GetHeight()), 0.0f, 1.0f};
	D3D12_RECT scissor{0, 0, static_cast<LONG>(target.GetWidth()), static_cast<LONG>(target.GetHeight())};
	cmdList->RSSetViewports(1, &viewport);
	cmdList->RSSetScissorRects(1, &scissor);

	// --- バインドして、頂点バッファなしで画面全体を覆う三角形を 1 枚 ---
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	cmdList->SetGraphicsRootSignature(rsInfo_.rootSignature.Get());
	cmdList->SetPipelineState(pso);
	cmdList->SetGraphicsRootConstantBufferView(rsInfo_.slotOf.at(RootBind::FXAA), paramCB);
	cmdList->SetGraphicsRootDescriptorTable(rsInfo_.slotOf.at(RootBind::BindlessTexture), heapStart);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmdList->DrawInstanced(3, 1, 0, 0);

	// 次のパス（とレンズ）が PS で読める状態に戻す
	target.PostDraw();
}
```
- `Param` は `Render` の頭で 1 回だけ `RenderContext::PushFrameConstant` する。2 つのパスで同じ値を使うので、読む絵の番号を両方先に入れておく（`BloomPass` はパスごとに値が違うので毎回送っている）。
- RootSignature は 2 つのパスで共有する。どちらの PS も `gFXAA`・`gTextures`・`gSamplerClamp` しか使わないので、全部を使う `FXAAPS` の反射から作れば、`FXAAEncodePS` にもそのまま使える。

### 4.4 PostProcess（パートD。今のファイルに足す・置き換える）
`PostProcess.h`：

① include に 1 行（`DepthOfFieldPass.h` の下）：
```cpp
#include "HTTEngine/Graphics/PostEffect/FXAAPass.h"
```
② `PostEffectMode` の下に enum を足す：
```cpp
// アンチエイリアスの方法（GlobalVariables の PostEffect → AntiAliasing → Mode）
enum class AntiAliasingMode {
	None, // 掛けない
	FXAA, // 1 枚の絵の明るさの差から縁を探し、隣と混ぜる（軽い。少しやわらかくなる）
};
```
③ クラスの説明（`/// <summary>` の 1 行目と `<para>`）を置き換える：
```cpp
/// ポストエフェクトをまとめて順に掛ける（被写界深度 → ブルーム → 自分のポストエフェクト → アンチエイリアス → レンズ・露出・彩度・トーンマップ）。ブルーム・レンズ・色の調整・トーンマップ・アンチエイリアスの有無と数値は GlobalVariables で持つ
/// <para>被写界深度の値はシーンの Depth Of Field Component から（ApplyDepthOfField に渡す）</para>
/// <para>自分のポストエフェクトは、シーンの Post Effect Renderer Component が積んだ物（RenderQueue::GatherPostEffects）を Order の順に掛ける</para>
/// <para>アンチエイリアスは HDR の最後（レンズの前）に、ゲームの解像度のまま掛ける（レンズは画面の大きさへ引き伸ばすので、その後では隣のピクセルが合わない）</para>
/// <para>途中の絵は全部 HDR。画面（SDR）の 0〜1 に収めるのは、最後のレンズのパス（LensPass）</para>
```
④ `Prepare` の説明の 2 か所：
```cpp
	/// レンズの前までを掛ける（ブルーム → 自分のポストエフェクト → アンチエイリアス）。描画先を張り替えるので、この後に描画先を張る
	…
	/// <param name="mode">None ならブルーム・アンチエイリアスを掛けない。All のときだけ自分のポストエフェクトを掛ける（Scene ビューには掛けない）</param>
```
⑤ private の調整項目に 1 行（`kDitherEnabled` の下）：
```cpp
	AntiAliasingMode antiAliasing_ = AntiAliasingMode::FXAA; // アンチエイリアスの方法
```
⑥ `ApplyCustomEffects` の宣言の下に 2 つ：
```cpp
	// アンチエイリアスを掛ける（source_ を読み、作業用の絵へ描いて source_ をそれにする。None なら何もしない）
	void ApplyAntiAliasing();
	// 作業用の絵のうち、current でない方（current が work_ なら customWork_、それ以外は work_）
	RenderTexture* OtherWork(const RenderTexture* current) const;
```
⑦ `LensPass lens_;` の下に 1 行、`work_`・`customWork_` のコメントを直す：
```cpp
	LensPass lens_;
	FXAAPass fxaa_;
	std::unique_ptr<RenderTexture> depthOfFieldRT_; // 被写界深度の合成の置き場（HDR）
	std::unique_ptr<RenderTexture> work_;           // ブルーム合成の置き場（HDR）。自分のポストエフェクト・アンチエイリアスでも、customWork_ と交互に使う
	std::unique_ptr<RenderTexture> customWork_;     // 自分のポストエフェクト・アンチエイリアスの置き場（HDR）。work_ と交互に描く先にする
```

`PostProcess.cpp`：

① `Initialize`：`lens_.Initialize();` の下に `fxaa_.Initialize();`。起動時のログに Mode を足す：
```cpp
	lens_.Initialize();
	fxaa_.Initialize();
	RegisterGV();
	GlobalVariables::GetInstance()->LoadGroup("PostEffect"); // 保存済みがあれば読む
	ApplyGV();
	LogManager::Log(std::format("PostEffect Bloom={} Lens={} Threshold={:.2f} Intensity={:.2f} Vignette={:.2f} ToneMap={} Exposure={:.2f} Saturation={:.2f} AntiAliasing={}", kBloomEnabled, kLensEnabled,
	        bloom_.kThreshold, bloom_.kIntensity, lens_.kVignette, static_cast<int>(lens_.toneMap), lens_.kExposure, lens_.kSaturation, static_cast<int>(antiAliasing_)));
```
② `Prepare` の最後（自分のポストエフェクトの `if` の後）：
```cpp
	// --- アンチエイリアス：HDR の最後（レンズの前）。Scene ビューにも掛ける（絵が動かないので、ギズモ・クリックの位置とずれない）---
	if (mode != PostEffectMode::None) {
		ApplyAntiAliasing();
	}
```
③ `ApplyCustomEffects` の描く先を選ぶ行を置き換える：
```cpp
		RenderTexture* target = OtherWork(source_);
```
④ `ApplyCustomEffects` の後に足す：
```cpp
//=============================================================================
// アンチエイリアス（自分のポストエフェクトの後・レンズの前。HDR のうちに、ゲームの解像度のまま掛ける）
//=============================================================================
void PostProcess::ApplyAntiAliasing() {
	if (antiAliasing_ == AntiAliasingMode::None) {
		return;
	}
	// 縮めた絵の置き場は source_ でない方、描く先はその反対（source_ と同じ絵になってもよい。source_ は縮めるパスで読み終わる）
	// 3D の絵（scene）には書かない（後でギズモの線が、その深度を読む）。source_ が scene なら、縮めた絵は work_・描く先は customWork_
	RenderTexture* encoded = OtherWork(source_);
	RenderTexture* output = OtherWork(encoded);
	fxaa_.Render(*source_, *encoded, *output, lens_.kExposure); // 露出はカメラの上書きを混ぜた後の値（画面で見える明るさで縁を探す）
	source_ = output;
}

// ===== 作業用の絵のうち、current でない方 =====
RenderTexture* PostProcess::OtherWork(const RenderTexture* current) const {
	return (current == work_.get()) ? customWork_.get() : work_.get();
}
```
⑤ `RegisterGV` の最後（`ColorAdjust` の後）：
```cpp
	// アンチエイリアス。Mode が None なら掛けない。Subpix 以下は FXAA の調整（初めの値は FXAA 3.11 と同じ）
	// Debug を Edges にすると、FXAA が混ぜた所だけを色で出す（赤＝横向きの縁・緑＝縦向きの縁）
	post.Category("AntiAliasing")
		.Add("Mode", GlobalVariables::MakeEnumCombo(antiAliasing_))
		.Add("Subpix", fxaa_.kSubpix)
		.Add("EdgeThreshold", fxaa_.kEdgeThreshold)
		.Add("EdgeThresholdMin", fxaa_.kEdgeThresholdMin)
		.Add("Debug", GlobalVariables::MakeEnumCombo(fxaa_.debugView));
```
⑥ `ApplyGV` の最後（`Saturation` の後）：
```cpp

	antiAliasing_ = GlobalVariables::GetEnumCombo<AntiAliasingMode>(gv->Get<GlobalVariables::ComboItem>(s, "AntiAliasing", "Mode"));
	fxaa_.kSubpix = gv->Get<float>(s, "AntiAliasing", "Subpix");
	fxaa_.kEdgeThreshold = gv->Get<float>(s, "AntiAliasing", "EdgeThreshold");
	fxaa_.kEdgeThresholdMin = gv->Get<float>(s, "AntiAliasing", "EdgeThresholdMin");
	fxaa_.debugView = GlobalVariables::GetEnumCombo<FXAADebugView>(gv->Get<GlobalVariables::ComboItem>(s, "AntiAliasing", "Debug"));
```
- `AntiAliasingMode` は今 2 つなので `if`（3 つ以上になったら `switch`。段階2 で TAA を足すときに `switch` にする）。

### 4.5 vcxproj・filters（パートE）
`HTTEngine.vcxproj`：
```xml
    <ClCompile Include="HTTEngine\Graphics\PostEffect\BloomPass.cpp" />
    <ClCompile Include="HTTEngine\Graphics\PostEffect\FXAAPass.cpp" />
…
    <ClInclude Include="HTTEngine\Graphics\PostEffect\BloomPass.h" />
    <ClInclude Include="HTTEngine\Graphics\PostEffect\FXAAPass.h" />
…
    <None Include="HTTEngine\Shader\Data\Post\Lens.PS.shader" />
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\AntiAliasing.hlsli.shader" />
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAA.hlsli.shader" />
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAA.PS.shader" />
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAAEncode.PS.shader" />
```
`HTTEngine.vcxproj.filters`：フォルダを 1 つ（`Shader\Data\Post` の下）と、6 つのファイル：
```xml
    <Filter Include="HTTEngine\Shader\Data\Post\AntiAliasing">
      <UniqueIdentifier>{e6454e4a-3cd3-4eb8-8dea-30477dee9c76}</UniqueIdentifier>
    </Filter>
…
    <ClCompile Include="HTTEngine\Graphics\PostEffect\FXAAPass.cpp">
      <Filter>HTTEngine\Graphics\PostEffect</Filter>
    </ClCompile>
…
    <ClInclude Include="HTTEngine\Graphics\PostEffect\FXAAPass.h">
      <Filter>HTTEngine\Graphics\PostEffect</Filter>
    </ClInclude>
…
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\AntiAliasing.hlsli.shader">
      <Filter>HTTEngine\Shader\Data\Post\AntiAliasing</Filter>
    </None>
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAA.hlsli.shader">
      <Filter>HTTEngine\Shader\Data\Post\AntiAliasing</Filter>
    </None>
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAA.PS.shader">
      <Filter>HTTEngine\Shader\Data\Post\AntiAliasing</Filter>
    </None>
    <None Include="HTTEngine\Shader\Data\Post\AntiAliasing\FXAAEncode.PS.shader">
      <Filter>HTTEngine\Shader\Data\Post\AntiAliasing</Filter>
    </None>
```

### 4.6 Sandbox のテストシーン（パートF）
`project/Sandbox/Resources/scenes/AntiAliasingTest.scene.json`（全体）：
```json
{
	"version": 5,
	"entities": [
		{
			"id": 1,
			"name": "Main Camera",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 2.5, -9.0],
					"rotation": [12.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Camera": {
					"fovY": 50.0,
					"nearZ": 0.1,
					"farZ": 1000.0,
					"priority": 0,
					"backgroundType": "Skybox"
				}
			}
		},
		{
			"id": 2,
			"name": "Directional Light",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 6.0, 0.0],
					"rotation": [40.0, -50.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Directional Light": {
					"color": [1.0, 1.0, 1.0],
					"intensity": 1.0,
					"castsShadows": true,
					"shadowMapSize": "Size4096",
					"shadowDistance": 30.0,
					"shadowStrength": 1.0,
					"shadowBias": 0.05
				}
			}
		},
		{
			"id": 3,
			"name": "Ground (Checker)",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, -0.05, 10.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [30.0, 0.1, 40.0]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [1.0, 1.0, 1.0, 1.0],
					"texture": "HTTEngine/Resources/Model/simpleSkin/uvChecker.png",
					"uvScale": [8.0, 8.0],
					"shadingType": "Toon"
				}
			}
		},
		{
			"id": 4,
			"name": "Thin Pole 10",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-5.5, 1.6, 0.0],
					"rotation": [0.0, 0.0, 10.0],
					"scale": [0.06, 3.0, 0.06]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Cylinder",
					"color": [0.95, 0.95, 0.95, 1.0],
					"shadingType": "Toon"
				}
			}
		},
		{
			"id": 5,
			"name": "Thin Pole 30",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-4.5, 1.6, 0.0],
					"rotation": [0.0, 0.0, 30.0],
					"scale": [0.06, 3.0, 0.06]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Cylinder",
					"color": [0.95, 0.95, 0.95, 1.0],
					"shadingType": "Toon"
				}
			}
		},
		{
			"id": 6,
			"name": "Thin Pole 60",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-3.5, 1.6, 0.0],
					"rotation": [0.0, 0.0, 60.0],
					"scale": [0.06, 3.0, 0.06]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Cylinder",
					"color": [0.95, 0.95, 0.95, 1.0],
					"shadingType": "Toon"
				}
			}
		},
		{
			"id": 7,
			"name": "Thin Pole 85",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-3.0, 2.8, 0.0],
					"rotation": [0.0, 0.0, 85.0],
					"scale": [0.06, 3.0, 0.06]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Cylinder",
					"color": [0.95, 0.95, 0.95, 1.0],
					"shadingType": "Toon"
				}
			}
		},
		{
			"id": 8,
			"name": "Walker (Toon Outline)",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-0.5, 0.0, 0.0],
					"rotation": [0.0, 200.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Animator": {
					"enabled": true,
					"animation": "HTTEngine/Resources/Model/human/walk.gltf",
					"clip": "Armature|mixamo.com|Layer0",
					"speed": 1.0,
					"loop": true,
					"playOnStart": true,
					"previewTime": 0.3
				},
				"Model Renderer": {
					"enabled": true,
					"model": "HTTEngine/Resources/Model/human/walk.gltf",
					"texture": "",
					"shadingType": "Toon",
					"rimColor": [1.0, 0.95, 0.85],
					"rimIntensity": 1.5,
					"rimWidth": 0.25,
					"rimSoftness": 0.02,
					"outlineWidth": 0.003
				}
			}
		},
		{
			"id": 9,
			"name": "Sphere (Toon Hard)",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [1.5, 1.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [2.0, 2.0, 2.0]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Sphere",
					"color": [0.85, 0.15, 0.2, 1.0],
					"shadingType": "Toon",
					"toonShadeColor": [0.55, 0.45, 0.8],
					"toonThreshold": 0.65,
					"toonSoftness": 0.0,
					"outlineWidth": 0.004
				}
			}
		},
		{
			"id": 10,
			"name": "Dark Wall",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [4.5, 1.6, 1.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [3.4, 3.2, 0.1]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.03, 0.03, 0.04, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 11,
			"name": "Emissive Bar 8 (15)",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [4.5, 2.4, 0.8],
					"rotation": [0.0, 0.0, 15.0],
					"scale": [2.6, 0.05, 0.05]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.1, 0.1, 0.1, 1.0],
					"shadingType": "HalfLambert",
					"emissive": [1.0, 0.6, 0.2],
					"emissiveIntensity": 8.0
				}
			}
		},
		{
			"id": 12,
			"name": "Emissive Bar 8 (40)",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [4.5, 1.2, 0.8],
					"rotation": [0.0, 0.0, -40.0],
					"scale": [2.6, 0.05, 0.05]
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.1, 0.1, 0.1, 1.0],
					"shadingType": "HalfLambert",
					"emissive": [0.3, 0.7, 1.0],
					"emissiveIntensity": 8.0
				}
			}
		}
	]
}
```
- 左：細い円柱 4 本（10°・30°・60°・85°。形の縁）。真ん中：歩くトゥーンの人（輪郭線・リム）と、影の境目が硬いトゥーンの球（ポリゴンの中のギザギザ）。右：暗い壁の前に、自己発光 8 の細い棒 2 本（HDR の縁）。床：チェッカーのテクスチャ（Subpix でぼやけすぎないか・遠くのちらつき）。
- エディタは前回開いたシーンから始まるので、`Parameters/Editor/LastScene.json`（git に入れない）の `scene` を `AntiAliasingTest` にして開く。

### 4.7 Reference（パートG）
`Docs/Reference/08-Rendering.md` の「色の調整」と「自分のポストエフェクト」の間に節を 1 つ、`Docs/Reference.md` の 08 の行に「**アンチエイリアス（FXAA）**」を足す。
```markdown
## アンチエイリアス（Settings → PostEffect → AntiAliasing）

形の縁・トゥーンの影の境目・輪郭線のギザギザをなめらかにする。シーン全体に1つ（`Parameters/PostEffect/AntiAliasing.json`）。今は FXAA（1 枚の絵の明るさの差から縁を探し、縁を横切る向きに隣と混ぜる）。

| 項目 | 中身 |
|---|---|
| Mode | **None**：掛けない／**FXAA**（初めの値） |
| Subpix | 細かいギザギザ（1 ピクセルの点・細い線）をぼかす強さ（0〜1。初めは 0.75）。下げるとテクスチャ・細い線がくっきり残り、上げるとなめらかだがぼやける |
| EdgeThreshold | 縁とみなす明るさの差（近くの一番明るい所に対する割合。初めは 0.166）。0.125 で多く拾う・0.25 で少し |
| EdgeThresholdMin | 暗い所で、これより小さい差は縁としない（初めは 0.0833）。暗い所の細かい模様を残す |
| Debug | **Edges** にすると、混ぜた所だけを色で出す（赤＝横向きの縁・緑＝縦向きの縁。濃いほど多く混ぜた）。縁でない所は暗くした元の絵 |

- 掛けるのは **自分のポストエフェクトの後・レンズ（歪み・露出・トーンマップ）の前**。HDR の絵を、ゲームの解像度のまま、明るさで割って 0〜1 に縮めてから掛け、後で戻す（明るく光る物の縁もなめらかになる）。
- Game ビュー・製品版・Scene ビューに掛かる。View → Scene View → Post Effects を切ると、Scene ビューは外れる。
- ギズモの線・2D（Sprite・Text・UI）は後に重ねるので掛からない（ぼけない）。
- 作り：`../Tasks/AntiAliasing.md`。
```

## 5. 作るファイル・直すファイル

| ファイル | 中身 |
|---|---|
| `Graphics/PostEffect/FXAAPass.h・.cpp`（新） | 4.2 |
| `Graphics/PostEffect/PostProcess.h・.cpp` | `AntiAliasingMode`・`fxaa_`・`ApplyAntiAliasing`・`OtherWork`・調整項目 |
| `Graphics/Pipeline/RootSignatureManager.h・.cpp` | `RootBind::FXAA`・`"gFXAA"` |
| `Shader/Data/Post/AntiAliasing/`（新） | `AntiAliasing.hlsli`・`FXAA.hlsli`・`FXAAEncode.PS`・`FXAA.PS`（4 つ。4.1） |
| `HTTEngine.vcxproj`・`.filters` | `FXAAPass.h・.cpp` と 4 つの `.shader`（今の `.shader` の入れ方に合わせる） |
| `Docs/Reference/08-Rendering.md`・`Docs/Reference.md` | アンチエイリアスの節（調整項目・掛かる場所・ギズモの線と UI には掛からない）と、08 の行の言葉 |

Sandbox：テストシーン `AntiAliasingTest`。
- 斜めに置いた細い円柱を何本か（形の縁）。
- トゥーンの陰と輪郭線のあるモデル（`ToonShadingTest` の物。ポリゴンの中のギザギザ・細い線）。
- 暗い背景に、自己発光を強くした細い棒（HDR の縁。3.2 の工夫が効いているか）。
- 模様のあるテクスチャの床（Subpix でぼやけすぎないか）。
- カメラは止めたまま（FXAA は 1 フレームの絵だけで直すので、動かさなくても比べられる）。

## 6. 決めたこと（12-07 に、4つとも案のとおり）
1. **掛ける場所**：HDR の最後・レンズの前（3.1）。レンズは分けない。
2. **Scene ビューにも掛ける**（3.5）。ポストエフェクトを全部外したビュー（`None`）だけ掛けない。
3. **初めの Mode は FXAA**（3.6）。TD2_2・AL4_01 のサブモジュールを上げると、見た目が変わる（縁がなめらかになり、少しやわらかくなる）。
4. **Subpix の初めの値は FXAA と同じ 0.75**。くっきりさせたくなったら、テストシーンで見比べて下げる。

## 7. 確かめること（入れた後）
| 確かめること | やり方 | 写しでの結果（12-07） |
|---|---|---|
| Debug・Release でビルドが通る（エラー 0・警告 0） | — | どちらもエラー 0。警告 28 は全部 DirectXTex（外部ライブラリ。前からある C4865）で、エンジンは 0 |
| 起動してシェーダーのコンパイルで止まらない | Debug・Release で Sandbox を起動 | どちらも 30 秒動いて落ちない。ログに `FXAAPass::Initialize`・`AntiAliasing=1`。Release は実行のフォルダへ 4 つの `.shader` が写されている |
| 縁がなめらかになる | Mode を None ⇔ FXAA に切り替えて比べる（円柱の縁・輪郭線・トゥーンの影の境目） | 手で |
| HDR の縁もなめらか | 自己発光の棒の縁（3.2 の工夫が無いと、ここだけギザギザが残る） | 手で |
| 混ぜた所が見える | Debug を Edges にする（縁に沿って赤・緑が出る。平らな所は暗い元の絵） | 手で |
| 3 つの調整項目が効く | Subpix・EdgeThreshold・EdgeThresholdMin を動かす | 手で |
| Scene ビュー・Game ビューの両方に掛かる・ポストエフェクトを外したビューには掛からない | エディタで見る | 手で |
| ギズモの線・UI がぼけない | Collider のギズモ・Text を出して見る | 手で |
| 重さ | GPU の計測の画面で FXAA の時間を見る | 手で |

- 本体へ直接入れたので、上の「手で」は本体の `generated/outputs/Debug/Sandbox.exe` で確かめる（本体の `LastScene.json` も `AntiAliasingTest` にしてある）。写し（`answer-anti-aliasing`）は要らなくなったので、後で消す。

## 8. 気づいたこと（今回はやらない）
- `ShaderCompiler` はいつも `-Od`（最適化なし）でコンパイルしている。FXAA の 6 の探すループも最適化なしで回る。重かったら、Release だけ最適化するかを別に考える（エンジンの全部の Shader にかかわるので、この作業には入れない）。
- 段階2 の TAA は別の md にする。この md で決めた「AA の段（`AntiAliasingMode`・`ApplyAntiAliasing`）」に `TAA` を足し、`AntiAliasing.hlsli` の縮める・戻すを使い回す。要る物：投影行列のジッター、モーションベクトルの絵（深度プリパスで一緒に書く。スキニング・インスタンシング・粒は前のフレームの行列も要る）、ビューごとの前のフレームの絵（Scene ビューと Game ビューで別）、近くの色で前の色を抑える（neighborhood clamp）。TAA はブルーム・被写界深度の前に掛ける。
- いったん SMAA で設計した（12-07）。SMAA は表のテクスチャ（AreaTex・SearchTex）を外から持ってくるか自分で作る必要があり、FXAA にした。SMAA を後で足すなら、`AntiAliasingMode` に足し、同じ「縮めて掛けて戻す」の形に乗せられる。
