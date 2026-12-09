参照：[PrimitiveRendererComponent.h（PrimitiveMaterial）](../../project/HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h)・[RenderStates.h（DissolveParams）](../../project/HTTEngine/Graphics/Pipeline/RenderStates.h)・[Renderer.h（SphereConfig など）](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp（MakeMeshRequest・ApplyDissolve）](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[PrimitiveRenderSystem.h（ApplyMaterial）](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h)・[PrimitiveRenderSystem.cpp（DescribeMaterial）](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[ModelSurface.hlsli（GetModelSurface）](../../project/HTTEngine/Shader/Data/Model/ModelSurface.hlsli.shader)・[ShaderConstants.h（Material3dData）](../../project/HTTEngine/Graphics/Pipeline/ShaderConstants.h)・[EngineComponents.cpp（Model Renderer の保存の名前）](../../project/HTTEngine/Components/EngineComponents.cpp)・[8章 描画](../Reference/08-Rendering.md)

# Primitive Renderer のディゾルブ

ブランチ：`feature/PrimitiveDissolve`（`develop` の d665224 から）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-primitive-dissolve`。`subst W:`）。
写しでは、この md のコードのまま Debug・Release のビルドが通るのを確かめた（結果は 5章）。見た目は手で確かめる（5章の表に書き込む）。

12-09：頼まれて、写経せずに本体（`feature/PrimitiveDissolve`）へ直接入れた（写しの差分をそのまま）。本体の Debug のビルドはエラー 0・警告 0。`PrimitiveDissolveTest` を開いたまま 25 秒起動して落ちず、写しと同じ絵が出るのを見た（Play はしていない。本体の LastScene.json は元の AntiAliasingTest に戻した）。コミットはまだ。

## 1. 頼まれたこと
- Primitive Renderer（球・箱・円柱・筒・カプセル）でも、Model Renderer と同じディゾルブ（ノイズの画像で一部だけ消し、境目を光らせる）を使えるようにする。
- ブルームは頼まれた物から外した（Intensity・Emissive Intensity を 1 より大きくすれば今でも光る。ディゾルブの境目も Edge Intensity で光る）。

## 2. 今の形
- **シェーダーはもう対応している。** 形もモデルと同じ `Object3d` の PS（`GetModelSurface`）で描かれ、ディゾルブはそこで `gMaterial.dissolveAmount` が 0 より大きいときだけ効く。深度プリパス・影（`ModelDepth.PS`）・輪郭線（`ModelOutline.PS`）も `GetModelSurface` を通るので、消えた所は深度・影・線も消える。
- 足りないのは **CPU から値を渡す道だけ**。`Material3dData` の `dissolve〜` は `Renderer::ApplyDissolve` が詰めるが、呼んでいるのは `DrawModel` だけ。形の依頼を作る `MakeMeshRequest` は呼ばないので、形はいつも 0（消えない）。
- 形の見た目は `PrimitiveMaterial` 1つで、Primitive Renderer・Elastic Surface（板・支柱）・Polygon Renderer・Arrow Strip が共有している。`PrimitiveRenderSystem::ApplyMaterial` が Config（`SphereConfig`・`CylinderConfig`・`CapsuleConfig`・`OBBConfig`・`MeshConfig`・`PrimitiveInstancesConfig`）に入れ、`DescribeMaterial` が Inspector と保存を受け持つ。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 値をどこに持つか | `PrimitiveMaterial` に `DissolveParams dissolve`（Model Renderer と同じ型）。並びの一番後ろ | 形の見た目は全部 `PrimitiveMaterial` に入っている（物ごとの値で、mtl のような共有の物は無い）。Component（`PrimitiveRendererComponent`）に置くと、Elastic Surface などが使うときに別の道が要る。後ろに足すので、`= { .color = ... }` の初期化（Elastic Surface・Arrow Strip・Polygon Renderer）はそのまま |
| Config への渡し方 | 6つの Config に `DissolveParams dissolve`（値で持つ）。`ApplyMaterial` が `config.dissolve = material.dissolve` | `ModelConfig` と同じ形。`material`（`MaterialParams` へのポインタ）の中には入れない：`MaterialParams` は「mtl に入っている値」で、ディゾルブは物ごとの値（`ModelRendererComponent` でも別に持っている） |
| GPU へ詰める所 | `MakeMeshRequest` で `if constexpr (requires { config.dissolve; }) ApplyDissolve(...)` | 形の依頼は全部 `MakeMeshRequest` を通る（`PushStaticMesh`・`PushMesh`・`DrawPrimitiveInstances`）。`receivesDecals`・`castsShadows` と同じ書き方で、持たない Config（AABB・Triangle など）は何も変わらない。詰め方は Model と同じ `ApplyDissolve`（色の変換・既定の画像） |
| まとめて描けるか | 何もしない | インスタンシングは `Material3dData` の中身で比べる。ディゾルブの値も入っているので、同じ値の物どうしはまとまり、違えば分かれる（色を変えたときと同じ） |
| 保存の名前 | Model Renderer と同じ（`dissolve`・`dissolveEdgeWidth`・`dissolveEdgeColor`・`dissolveEdgeIntensity`・`dissolveScale`・`dissolveNoise`）。Elastic Surface の支柱は頭に `post`（`postDissolve` など。ほかの項目と同じ決まり） | Timeline の値のトラックが、Model と同じ名前 `dissolve` で Amount を動かせる。前のシーンには無いキーなので、読むと既定のまま（Amount 0 ＝消えない） |
| Inspector | `DescribeMaterial` の輪郭線の後に「Dissolve Amount〜Dissolve Noise Texture」の6つ | ほかの項目（Toon〜、Outline〜）と同じく頭に名前を付けて並べる。`DescribeMaterial` は Elastic Surface から2回呼ばれるので、`Separator` は入れない（今の作りに合わせる） |
| Shader | 変えない | 2章のとおり、もう対応している |

**分かっている弱い所**
- ディゾルブは **元の UV（`texcoord`）** で画像を読む（Model と同じ。UV Scale は掛からない）。形の UV は、球・円柱・筒・カプセルが周り1周で U 0〜1・縦に V 0〜1、箱は1面ごとに 0〜1。球の上下の極は模様が縮む。箱は面の境目で模様がつながらない（面ごとに同じ模様になる）。
- Elastic Surface・Polygon Renderer は UV が m なので、Dissolve Scale 1 で 1m ごとに模様がくり返す。
- Particle System の「From Dissolve Edge」（境目から粒を出す）は Model Renderer のスキンのメッシュだけ。形からは出せない（要るようになったら別に足す）。
- 半透明（Transparent・Additive）でも消える（捨てたピクセルは描かない）。境目の光は加算・半透明でも足される。

## 4. 写経
順番：**A → B → C → D** の順に入れてからビルドする（C が A の `PrimitiveMaterial::dissolve` と B の `config.dissolve` を読む。D は A の物を読む）。
ファイルは足さない（vcxproj はそのまま）。テストシーン（E）は本体に置いてある。

### パート A：PrimitiveMaterial にディゾルブを持たせる（PrimitiveRendererComponent.h・RenderStates.h）

`project/HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h` の `PrimitiveMaterial` の一番後ろに1行足す（`DissolveParams` は、もう include している `RenderStates.h` にある）。

```cpp
	bool receivesDecals = true;                         // false：デカールを受けない（箱の中にあっても塗られない。Opaque のときだけ効く）
	bool castsShadows = true;                           // false：影を落とさない（平行光源の影。Opaque のときだけ落とす）
	DissolveParams dissolve;                            // 一部だけ消す（ノイズの画像で消し、境目を光らせる。Amount 0 なら何もしない。Model Renderer と同じ値）   // ← 足す
};
```

`project/HTTEngine/Graphics/Pipeline/RenderStates.h` の `DissolveParams` の上のコメントを、モデルだけの話でなくする（1行を差し替え）。

```cpp
// ===== ディゾルブ（モデル・形を、ノイズの画像で一部だけ消す。物ごとの値（Model Renderer と、Primitive Renderer などの PrimitiveMaterial が持つ）。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
```

### パート B：形の Config に持たせ、依頼を作るときに詰める（Renderer.h・Renderer.cpp・ShaderConstants.h）

`project/HTTEngine/Graphics/Renderer/Renderer.h` の **6つの Config**（`SphereConfig`・`CylinderConfig`・`CapsuleConfig`・`PrimitiveInstancesConfig`・`MeshConfig`・`OBBConfig`）の `material` の次の行に、同じ1行を足す。6つとも `material` の行は同じ文なので、検索で `const MaterialParams* material = nullptr;` を探すと全部見つかる（`ModelConfig` は前から `dissolve` を持っているので触らない）。

```cpp
		const MaterialParams* material = nullptr;                  // 光沢・金属感・自己発光など（nullptr なら既定の値。切り抜きは alphaCutoff の方を使う）
		DissolveParams dissolve;                                   // 一部だけ消す（Amount 0 なら何もしない。Model Renderer と同じ）   // ← 足す（6つとも）
		IBLEnvironment* env = nullptr;                             // 環境光（PBR に要る。無ければ PBR の代わりに Half Lambert で描く）
```

`project/HTTEngine/Graphics/Renderer/Renderer.cpp` の `MakeMeshRequest`（「メッシュの共通作成部分（形以外）」）で、`MakeMaterial3dData` の次に足す。

```cpp
	req.materialData = MakeMaterial3dData(values, {1.0f, 1.0f, 1.0f, 1.0f}, config.uvTransform, config.alphaCutoff); // 切り抜きは、どの Config にもある alphaCutoff の方を使う
	// --- ディゾルブ：Config が dissolve を持っていれば、その値（Amount 0 なら何もしない。持たない形は消えない）---   // ← ここから足す
	if constexpr (requires { config.dissolve; }) {
		ApplyDissolve(req.materialData, config.dissolve);
	}                                                                                                          // ← ここまで
	req.objectTransformData = MakeObjectTransform(worldMatrix, billboard);
```

- `ApplyDissolve` は `DrawModel` が使っている物と同じ（Amount が 0 以下なら何もしない・色を sRGB → リニア・画像が未選択なら既定の画像）。`MakeMeshRequest` も `Renderer` の中なので、private のまま呼べる。

`project/HTTEngine/Graphics/Pipeline/ShaderConstants.h` の `Material3dData` のディゾルブの見出しのコメントを差し替える（「Model Renderer だけが入れる」が違ってくるので）。

```cpp
	// --- ディゾルブ（DissolveParams を詰めた物。Renderer::ApplyDissolve が入れる。Amount 0 の物・DissolveParams を持たない形は既定の 0 のまま＝消えない）---
```

### パート C：ApplyMaterial で Config に入れる（PrimitiveRenderSystem.h）

`project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h` の `ApplyMaterial` の `castsShadows` の次に1行足す。

```cpp
		config.receivesDecals = material.receivesDecals;
		config.castsShadows = material.castsShadows;
		config.dissolve = material.dissolve; // 一部だけ消す（Amount 0 なら Renderer は何もしない）   // ← 足す
		// --- 透け方：奥行きを書かない（TestNoWrite）物は、Renderer が半透明として、不透明な物の後にカメラから遠い順で描く ---
```

- `ApplyMaterial` を使っている所（Primitive Renderer・Elastic Surface・Polygon Renderer・Arrow Strip・Sandbox の PrimitiveInstancingTest）は、これだけで全部ディゾルブが効くようになる。

### パート D：Inspector と保存（PrimitiveRenderSystem.cpp）

`project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp` の `DescribeMaterial` で、輪郭線の最後（`Outline Keep Screen Width`）の次、デカールの前に足す。

```cpp
	ui.Field(label("Outline Keep Screen Width", "outlineKeepScreenWidth").c_str(), outline.keepScreenWidth, Tip("入れると、遠くても画面の上で同じ太さに見える。外すとワールドの太さで、遠いほど細い"));
	// ===== ディゾルブ（ノイズの画像で一部だけ消す。保存の名前は Model Renderer と同じ。前のシーンには無いキーなので、読むときは既定のまま＝消えない）=====   // ← ここから足す
	DissolveParams& dissolve = material.dissolve;
	ui.Field(label("Dissolve Amount", "dissolve").c_str(), dissolve.amount, Range(0.0f, 1.0f).Tip("消えた割合（0：全部見える 1：全部消える）。画像の暗い所から消える。消えた所は深度・影・輪郭線も消える。Timeline の値のトラックからは dissolve で動かす"));
	ui.Field(label("Dissolve Edge Width", "dissolveEdgeWidth").c_str(), dissolve.edgeWidth, Range(0.0f, 1.0f).Tip("光る境目の幅（画像の値の幅）。0 で光らない"));
	ui.ColorField(label("Dissolve Edge Color", "dissolveEdgeColor").c_str(), dissolve.edgeColor, Tip("境目の色（Unlit でも光る）"));
	ui.Field(label("Dissolve Edge Intensity", "dissolveEdgeIntensity").c_str(), dissolve.edgeIntensity, AtLeast(0.0f).Tip("境目の明るさ（Edge Color に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る"));
	ui.Field(label("Dissolve Scale", "dissolveScale").c_str(), dissolve.scale, Range(1.0f, 64.0f).Tip("画像を UV の 0〜1 に何回並べるか（整数）。UV Scale は掛からない。Primitive Renderer の UV は、球・円柱・筒・カプセルが周り1周で 0〜1・縦に 0〜1、箱は1面ごとに 0〜1。Elastic Surface・Polygon Renderer は 1m が 1、Arrow Strip は矢印1つが 0〜1"));
	ui.AssetField(label("Dissolve Noise Texture", "dissolveNoise").c_str(), dissolve.noiseTextureHandle, AssetType::NoiseTexture,
	              Tip("模様の画像（灰色。暗い所から消える）。Textures/Noise のフォルダ（ゲームの resources とエンジンの Resources）から選ぶ。(none) なら既定の雲の模様"));   // ← ここまで
	// ===== デカール =====
```

- `label("Dissolve Amount", "dissolve")` は `"Dissolve Amount###dissolve"` になり、保存の名前は `dissolve`（Model Renderer と同じ）。Elastic Surface の支柱（keyPrefix `"post"`）は `postDissolve` になる。
- `Dissolve Scale` は `int`。`Range` は float で書くが、`ComponentUI` の int の Field もこの範囲で止まる（Model Renderer の Inspector の 1〜64 と同じ）。

### パート E：テストシーン（本体に置いた。写さなくてよい）

`project/Sandbox/Resources/scenes/PrimitiveDissolveTest.scene.json`。床（消えない）の上に、5つの形を違う描き方で並べた。

| 物 | 形・描き方 | ディゾルブ |
|---|---|---|
| Sphere (HalfLambert) | 球・HalfLambert | 0.45・橙の境目・Scale 2 |
| Box (Toon Outline) | 箱・Toon・輪郭線 | 0.5・水色の境目 |
| Cylinder (Unlit) | 円柱・Unlit | 0.4・赤の境目（強さ 6） |
| Tube (Additive) | 筒・Additive・Unlit | 0.5・Scale 3 |
| Capsule (PBR) | カプセル・PBR（金属） | 0.35・黄緑の境目 |
| Sphere (Amount 0) | 1つ目の球と同じ見た目 | 無し（前と同じに見えるか比べる用） |

## 5. 確かめる

### 写しのビルド（Claude が確かめた）
- Debug・Release とも、エラー 0。エンジン・Sandbox の警告 0（出たのは DirectXTex の C4865 だけ。前から出ている物）。
- Debug の Sandbox を `PrimitiveDissolveTest` で起動して 25〜30 秒、落ちない。Game ビューで、5つの形が穴あきになり境目が光る（ブルームでにじむ）・床の影にも穴が開く・Amount 0 の球は元のまま、を見た（表の 1・3 の一部）。つまむ・Save などの手の操作はしていない。

### 手で確かめること（Sandbox の `PrimitiveDissolveTest` シーン）

| # | やること | 期待 | 結果 |
|---|---|---|---|
| 1 | シーンを開く | 5つの形が穴あきになり、境目が光る（ブルームでにじむ）。Amount 0 の球は前と同じ | |
| 2 | 球の Dissolve Amount を 0〜1 でつまむ | 暗い所から消えていき、1 で全部消える。0 で元に戻る | |
| 3 | 床に落ちる影を見る | 消えた所は影にも穴が開く（Opaque の物） | |
| 4 | 箱（Toon Outline） | 消えた所は輪郭線も消える | |
| 5 | 円柱（Unlit） | Unlit でも境目が光る | |
| 6 | Dissolve Noise Texture を選ぶ・(none) に戻す | 模様が変わる・既定の雲の模様に戻る | |
| 7 | Save してシーンを開き直す | 値が残る（Save の前に、本体の json と比べられるようにしておく） | |
| 8 | Elastic Surface・Polygon Renderer の Inspector | Dissolve〜の6つが出て、効く | |
| 9 | 古いシーン（ToonShadingTest など）を開く | 前と同じに見える（Amount 0 のまま） | |

## 6. ドキュメント
- `Docs/Reference/08-Rendering.md` の Primitive Renderer の表に「Material → Dissolve Amount〜Dissolve Noise Texture」を足した（本体に直接書いた）。
