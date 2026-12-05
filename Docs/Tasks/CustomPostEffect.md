参照：[PostProcess.h・.cpp](../../project/HTTEngine/Graphics/PostEffect/PostProcess.cpp)・[LensPass.cpp（上乗せを消す所）](../../project/HTTEngine/Graphics/PostEffect/LensPass.cpp)・[BloomPass.cpp（上乗せを消す所）](../../project/HTTEngine/Graphics/PostEffect/BloomPass.cpp)・[SceneRenderer.cpp（RenderToTexture・RenderToWindow）](../../project/HTTEngine/Graphics/Renderer/SceneRenderer.cpp)・[EditorViewport.cpp（Scene → Game の順）](../../project/HTTEngine/Editor/Viewport/EditorViewport.cpp)・[WindowManager.cpp（PostRenderAll）](../../project/HTTEngine/Window/WindowManager.cpp)・[RenderStates.h（DrawCategory）](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[PSOManager.cpp（GetTargetFormat・MakePSO）](../../project/HTTEngine/Graphics/Pipeline/PSOManager.cpp)・[Renderer.cpp（DrawDecal）](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[RenderQueue.cpp（FlushDecal）](../../project/HTTEngine/Graphics/Renderer/RenderQueue.cpp)・[RenderContext.cpp（DrawDecal）](../../project/HTTEngine/Graphics/Renderer/RenderContext.cpp)・[DecalRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/DecalRenderSystem.cpp)・[MaterialManager.cpp（Resolve）](../../project/HTTEngine/Graphics/Material/MaterialManager.cpp)・[Fullscreen.VS.shader](../../project/HTTEngine/Shader/Data/Post/Fullscreen.VS.shader)・[Decal.hlsli.shader](../../project/HTTEngine/Shader/Data/Decal/Decal.hlsli.shader)・[8章 描画](../Reference/08-Rendering.md)・[18章 だめな例](../Reference/18-Pitfalls.md)

# ゲーム側が自分のポストエフェクトを足す（Post Effect Renderer）

ブランチ：`feature/CustomPostEffect`（`develop` の ad5299f から）。
12-06：設計を見てもらい、6章は3つとも案のとおりに決まった。頼まれて本体（`feature/CustomPostEffect`）へ直接入れた（写経ではない）。Debug・Release のビルドはエラー 0・警告 0。Sandbox の `CustomPostEffectTest` を開いた Debug を 20 秒動かし、落ちない・assert が出ない・デバッグレイヤーで止まらない（警告でも止まる設定）のを見た（停止中のエディタ。反転と縞の2つを Weight 1 で掛けた状態）。見た目と Play 中の動き（5章）は手で確かめる。

## 1. 頼まれたこと
- 今のポストエフェクトは 被写界深度 → ブルーム → レンズ（露出・トーンマップ）の決まった3段。ゲームから自分のパスを足す入口が無い。
- ゲームの `resources/shaders/` に置いた `.shader` で、全画面のポストエフェクトを作れるようにする。強さは Script・Timeline が毎フレーム書く。
- 一緒に直す：`LensPass` の上乗せ（`addDistortion` など）が、エディタの Game ビューに効かない。

## 2. 今の形
- `SceneRenderer::RenderToTexture`（エディタ）・`RenderToWindow`（製品版）が、ビューごとに
  `RenderWorldForPost`（3D を HDR の `postRT_` へ。被写界深度もここ）→ `PostProcess::Prepare`（ブルームを `work_` へ。`source_` を決める）→ 描画先を張る → `PostProcess::Composite`（`LensPass::Render` で HDR → 画面）→ ギズモの線 → UI
  の順に描く。
- エディタは1フレームに Scene ビュー → Game ビューの順で2回描く（`EditorViewport::Render`）。
- デカールは「Component → System が `Renderer::DrawDecal` → マテリアルを `MaterialManager::Resolve` → `RenderQueue` に積む → `SceneRenderer` の決まった所で `FlushDecal` → `RenderContext::DrawDecal`」の形。`category: Decal` かどうかは `Renderer::DrawDecal` が確かめ、合わなければ1回だけ警告して描かない。
- 依頼（`RenderQueue`）はフレームの終わり（`WindowManager::PostRenderAll` の `RenderQueue::Clear`）で全部消える。

### 上乗せが効かない原因
- `LensPass::Render` の終わりで `add〜` を 0 に戻している。エディタは Scene ビューを先に描くので、Scene ビューの `Render` で消え、Game ビューには 0 が届く（Scene ビューは `NoLens` なので、上乗せはどのビューにも出ない）。
- **ブルームの `addIntensity`・`addThreshold` も同じ形**（`BloomPass` の合成の終わりで消す）。Scene ビュー（`NoLens`）はブルームを掛けるので、Scene ビューにだけ効いて Game ビューに効かない。頼まれた物ではないが、同じ原因・同じ直し方なので一緒に直したい（6章で聞く）。

## 3. 決めたこと

### 3.1 層の分け方（デカールと同じ流れに乗せる）

| 層 | 持つ物・やること | 足す・直す物 |
|---|---|---|
| Shader | `#PROGRAM` の `category: PostEffect`。`vs: FullscreenVS`。PS だけ書く | `DrawCategory::PostEffect`・`Shader/Data/Post/PostEffect.hlsli.shader`（共通の入口） |
| Component | `PostEffectRendererComponent`（データだけ） | `Components/Rendering3D/PostEffectRendererComponent.h` |
| System | Component を回して `Renderer::DrawPostEffect` を呼ぶ。登録・Inspector・保存 | `Systems/Rendering3D/PostEffectRenderSystem.h・.cpp`、`EngineSystems.cpp` に3行 |
| Renderer | マテリアルを解決し、`category` を確かめて依頼を積む（合わなければ1回だけ警告） | `Renderer::PostEffectConfig`・`Renderer::DrawPostEffect` |
| RenderQueue | 依頼を持ち、Order の順に並べて渡す。フレームの終わりに消す | `PostEffectRequest`（`DrawRequest.h`）・`Request`・`GetPostEffects`・`Clear` に1行 |
| RenderContext | 1つのパスを描く（RootSignature・PSO・定数を結んで、三角形1枚） | `RenderContext::DrawPostEffect` |
| PostProcess | どこで・どの順に掛けるか。作業用の絵を交互に使う | `ApplyCustomEffects`・作業用の `RenderTexture` 1枚・`EndFrame` |
| SceneRenderer | `Prepare` に、深度・カメラ・ウィンドウ名を渡す。フレームの終わりを伝える | `Prepare` の引数・`SceneRenderer::EndFrame` |

- **新しい「描くクラス」（`CustomPostPass` のような物）は作らない。** 1つのパスを描くのは `RenderContext`（デカールと同じ）、順に掛けるのは `PostProcess`。PSO・RootSignature はマテリアルの Shader から `PSOManager` が作る（`GetPSO`・`GetRootSignatureInfo` はそのまま使える）。

### 3.2 Shader の形

```hlsl
#META
stage:   PS
profile: ps_6_0
#META_END

#PROGRAM
category: PostEffect
vs:       FullscreenVS
#PROGRAM_END

#PROPERTIES
color: Color "Color" "混ぜる色" 1, 1, 1, 1
#PROPERTIES_END

#HLSL
#include "Post/PostEffect.hlsli"

struct Material
{
    float32_t4 color;
};
ConstantBuffer<Material> gMaterial : register(b20);

float32_t4 main(PostEffectInput input) : SV_TARGET
{
    float32_t3 source = SampleSource(input.texcoord);  // 前の段までの絵（HDR）
    float32_t3 effected = 1.0f - saturate(source);       // この効果を掛けた色
    return float32_t4(ApplyWeight(source, effected), 1.0f); // Weight で元の絵と混ぜる
}
#HLSL_END
```

`Post/PostEffect.hlsli` が持つ物（`register(b25)`。b24 までは使っている）：

| 名前 | 中身 |
|---|---|
| `PostEffectInput` | VS の出力（`position`・`texcoord`。左上が (0,0)） |
| `gPostEffect.sourceIndex` | 前の段までの絵（HDR。`gTextures[]` の番号） |
| `gPostEffect.depthIndex` | 3D の深度（0〜1。被写界深度を掛けても、ぼかす前の深度） |
| `gPostEffect.screenSize`・`texelSize`・`aspect` | 絵のピクセル数・1ピクセルの UV・横 ÷ 縦 |
| `gPostEffect.time` | 秒（起動からの、スロー・ポーズ・一時停止で止まらない時間） |
| `gPostEffect.weight` | Component の Weight（0〜1） |
| `SampleSource(uv)`・`LoadSource(pixel)` | 前の段の絵を読む（線形・端は CLAMP／ピクセルで） |
| `LoadDepth(uv)` | 深度を読む |
| `ApplyWeight(source, effected)` | `lerp(source, effected, weight)` |

- カメラ（`gCamera`。`inverseViewProj` で深度からワールドの位置へ戻す）を読みたい Shader は、自分で `#include "Buffers/Camera.hlsli"` を書く。使っていれば結ぶ（デカールと同じ `BindConstantIfUsed`）。
- 書く先は HDR の絵。トーンマップの前なので、1 を超える明るさも書ける（この後のレンズで露出・トーンマップが掛かる）。
- **`blend`・`rasterizer`・`depth` は使わない。** 描く先は毎回まっさらな作業用の絵なので、重ね方に意味が無い。いつも `None`・`SolidNone`・`Disable` で描く（マテリアルの上書きも見ない。`#PROGRAM` に書いても無視、と Reference に書く）。Weight で元の絵と混ぜるのは Shader の仕事（`ApplyWeight`）。

### 3.3 Component

```cpp
struct PostEffectRendererComponent {
	uint32_t material = 0; // マテリアル（Shader は category: PostEffect の物。0 なら掛けない）
	float weight = 1.0f;   // 強さ（0〜1。0 なら掛けない。Script・Timeline から毎フレーム書く）
	int order = 0;         // 掛ける順（小さい方から先に掛ける）
};
```

- **Enabled は持たない**（Weight 0 で同じことができる。Entity を Active でなくしても掛からない）。
- **マテリアルの Curve の横軸は Weight にする**（デカールの Progress に当たる物を別に持たない）。Weight を 0 → 1 に動かすと、Curve を付けたマテリアルの値も一緒に動く。
- Order が同じ物は、積んだ順（Entity を作った順）のまま（`std::stable_sort`）。
- Add Component → Rendering3D → **Post Effect Renderer**。シーンに何個でも置ける。Inspector の Tip を付ける。

### 3.4 掛ける場所と、作業用の絵

ブルームの後・レンズの前（HDR のうち）。`PostProcess::Prepare` の終わりで `ApplyCustomEffects` を呼ぶ。

```
source_ ＝ ブルームを掛けたなら work_、掛けていなければ scene（postRT_ か depthOfFieldRT_）
効果ごとに：描く先 ＝ (source_ == work_) ? customWork_ : work_
            描く先->PreDraw() → RenderContext::DrawPostEffect（source_ を読む）→ 描く先->PostDraw()
            source_ ＝ 描く先
```

- 足す絵は **`customWork_`（HDR・深度なし）の1枚だけ**。`work_` と交互に使う（scene には書かない。後のギズモの線が scene の深度を読むため）。`Initialize` で `work_` と同じ大きさで作る。
- 深度は `postRT_` の物（被写界深度の `depthOfFieldRT_` は自分の深度を持たないので、`SceneRenderer` が `postRT_` を渡す）。掛ける前に `BeginShaderRead`、後に `EndShaderRead`（ギズモの線と同じ使い方）。
- **掛ける物が1つも無ければ、何もしない**（`BeginShaderRead` も呼ばない）＝今と同じ道。Weight が 0 の物・Material が 0 の物は System が積まない。

### 3.5 ビューごとの扱い

| ビュー | 掛けるか |
|---|---|
| Game ビュー（`All`） | 掛ける |
| 製品版のウィンドウ（`All`） | 掛ける |
| Scene ビュー（`NoLens`・`None`） | 掛けない（レンズと同じく、ギズモ・クリックの位置とずれる効果があるため） |

- **停止中のエディタ：掛ける**（Game ビューだけ）。Fog・Depth Of Field・Decal と同じく、置いて Inspector の Weight を動かすと、その場で見た目を確かめられるように。Play 中は Script・Timeline が書いた Weight、停止中は保存された Weight で掛かる。`time` は止まらない時間なので、停止中も流れる模様が動く。

### 3.6 上乗せの値の直し方
- `LensPass::Render`・`BloomPass` の合成の中で `add〜` を消すのをやめ、それぞれに `ClearAdditions()` を足す。
- `PostProcess::EndFrame()` が両方の `ClearAdditions()` を呼ぶ。`SceneRenderer::EndFrame()` がそれを呼ぶ。
- `WindowManager::PostRenderAll` の `RenderQueue::Clear()` の隣で `SceneRenderer::EndFrame()` を呼ぶ（全ウィンドウ・全ビューを描いた後に1回）。
- 製品版は1フレームに1回描くので、今と同じく毎フレーム消える。エディタは Scene・Game の両方に同じ値が届く（Scene はレンズを掛けないので、レンズの上乗せは Game だけに見える）。

## 4. 作るファイル・直すファイル

| ファイル | 中身 |
|---|---|
| `Graphics/Pipeline/RenderStates.h` | `DrawCategory::PostEffect` |
| `Graphics/Pipeline/PSOManager.cpp` | `GetTargetFormat` に `PostEffect → HDR`。`PostEffect` は `DSVFormat` を `UNKNOWN`（作業用の絵は深度を持たない） |
| `Graphics/Pipeline/RootSignatureManager.h・.cpp` | `RootBind::PostEffect`（`gPostEffect`） |
| `Graphics/Pipeline/ShaderConstants.h` | `PostEffectFrameData`（HLSL と同じ並び・`static_assert`） |
| `Graphics/Renderer/DrawRequest.h` | `PostEffectRequest : DrawTarget`（programId・order・weight・time・materialConstants） |
| `Graphics/Renderer/Renderer.h・.cpp` | `PostEffectConfig`・`DrawPostEffect` |
| `Graphics/Renderer/RenderQueue.h・.cpp` | 積む・Order で並べて渡す・消す |
| `Graphics/Renderer/RenderContext.h・.cpp` | `DrawPostEffect` |
| `Graphics/PostEffect/PostProcess.h・.cpp` | `customWork_`・`ApplyCustomEffects`・`EndFrame`・`Prepare` の引数 |
| `Graphics/PostEffect/LensPass.h・.cpp`・`BloomPass.h・.cpp` | `ClearAdditions` |
| `Graphics/Renderer/SceneRenderer.h・.cpp` | `Prepare` に深度・カメラ・ウィンドウ名。`EndFrame` |
| `Window/WindowManager.cpp` | `SceneRenderer::EndFrame()` |
| `Shader/Data/Post/PostEffect.hlsli.shader`（新） | 3.2 の共通の入口 |
| `Components/Rendering3D/PostEffectRendererComponent.h`（新） | 3.3 |
| `Systems/Rendering3D/PostEffectRenderSystem.h・.cpp`（新） | 登録・Inspector・保存・Draw・時間を数える |
| `Systems/EngineSystems.cpp` | Initialize・Release・Draw に1行ずつ |
| `HTTEngine.vcxproj`・`.filters` | 新しいファイル（.shader も入れている形に合わせる） |
| `Editor/Windows/ProjectWindowActions.cpp` | Create → Material の Tooltip に Post Effect Renderer を足す |

Sandbox：`resources/shaders/` に色反転・流れる縞の2つの `.shader`、`.material` を2つ、テストシーン `CustomPostEffectTest`、Weight を時間で動かす Script を1つ。

## 5. 確かめること
- Debug・Release でビルドが通る。→ 済み（どちらもエラー 0・警告 0）。
- 手で確かめること（Sandbox の `CustomPostEffectTest`。エディタは前回開いたシーンから始まるので、`Parameters/Editor/LastScene.json` をこのシーンにしてある）：

| 確かめること | やり方 | 結果（12-06 ユーザーが手で確認） |
|---|---|---|
| Game ビューに掛かり、Scene ビューに掛からない | 開いたまま見る（Game は色が反転して水色の縞が流れる。Scene はふつう） | OK |
| 停止中も Game ビューに掛かる | 開いたまま（停止中）。縞は止まらない時間で流れる | OK |
| Weight 0 で消える | `Post Invert`・`Post Stripes` の Weight を 0 にする | OK |
| Order の順に重なる | `Post Stripes` の Order を -1 にする（縞 → 反転になり、縞の色が反転して橙っぽくなる） | OK |
| 深度が読める | `PostStripes.material` の Sky Only を入れる（縞が空だけに出る） | OK |
| Script から Weight を書ける | Play（`Post Invert` の Weight が 0〜1 を行き来する） | OK |
| レンズの上乗せが Game ビューに掛かる | Play（`PostEffectTest` の Radial Blur 0.08 を毎フレーム書く。Game ビューが中心へ流れる。Scene ビューはレンズを掛けないので変わらない） | OK |
- `Docs/Reference/08-Rendering.md` に「自分のポストエフェクト（Post Effect Renderer）」の節、`Docs/Reference.md` の 08 の行に言葉を足す。

## 6. 決めたこと（12-06 に、3つとも案のとおり）
1. **ブルームの上乗せ（`addIntensity`・`addThreshold`）も一緒に直すか。** 同じ原因（Scene ビューで消える）。直さないと「レンズは Game に効くが、ブルームは Scene にだけ効く」ちぐはぐが残る。→ 一緒に直す案。
2. **マテリアルの Curve の横軸を Weight にするか**、デカールのように Progress を別に持つか。→ Weight にする案（項目を増やさず、Weight を動かすだけで色なども一緒に動く）。
3. **`time` は止まらない時間でよいか**（ヒットストップ・ポーズ・エディタの一時停止でも流れる）。ゲームの時間で止めたい効果が要るなら、Component に Time Mode（`TimeMode::Game`／`Real`）を足す。→ まずは止まらない時間だけの案。
