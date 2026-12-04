参照：[DrawRequest.h（MeshRequest）](../../project/HTTEngine/Graphics/Renderer/DrawRequest.h)・[RenderQueue.cpp（FlushMeshList）](../../project/HTTEngine/Graphics/Renderer/RenderQueue.cpp)・[Renderer.h（SphereConfig・CapsuleConfig）](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp（MakeMeshRequest・PushStaticMesh）](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[PrimitiveMesh.h（PrimitiveMeshCache）](../../project/HTTEngine/Graphics/Primitive/PrimitiveMesh.h)・[PrimitiveRenderSystem.cpp（kUnitHalfSize）](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[Script.h](../../project/HTTEngine/ECS/Script.h)・[ScriptSystem.cpp（LateUpdate・IsRunning）](../../project/HTTEngine/Systems/Gameplay/ScriptSystem.cpp)・[EngineSystems.cpp（Draw）](../../project/HTTEngine/Systems/EngineSystems.cpp)・[PrimitiveInstancingTest.cpp（今のテスト）](../../project/Sandbox/Source/Scripts/Rendering/PrimitiveInstancingTest.cpp)・[8章 描画](../Reference/08-Rendering.md)・[22章 Script](../Reference/22-Script.md)

# 同じ形を行列の配列で描く（DrawPrimitiveInstances）と Script::Draw

ブランチ：`feature/PrimitiveInstances`（`develop` の 586f800 から）。答え合わせの写しは scratchpad の worktree（ブランチ `answer-primitive-instances`）。
写しでは、この md のコードのまま Debug・Release のビルドが通るのを確かめた（結果は 5章）。Profiler の数字・見た目は手で確かめる（5章の表に書き込む）。

12-04：頼まれて、写経せずに本体（`feature/PrimitiveInstances`）へ直接入れた（Sandbox の PrimitiveInstancingTest も）。本体の Debug のビルドはエラー 0・警告 0。PrimitiveInstancingTest のシーンを開いたまま 25 秒起動して落ちないのを見た（Play はしていない）。コミットはまだ。

## 1. 頼まれたこと
- 同じ形（球・カプセルなど）を数千〜1万個描くと CPU が重い。1個ずつ Entity ＋ Primitive Renderer にしていると、毎フレーム Entity の数だけ次の3つが走るため。
  - `EntityManager::UpdateTransforms`
  - `PrimitiveRenderSystem::Draw`（依頼の作成・マテリアルのハッシュ）
  - Hierarchy の一覧作り
  - 例：約 1 万 1 千 Entity で Update が 53ms、15 FPS。GPU はインスタンシングで数回の描画にまとまっているので問題ない。
- そこで、**Entity にせず「行列の配列を受け取り、1回の依頼でインスタンシングして描く」API** と、**Script から描画の依頼を積む入口**を足す。

## 2. 今の形と、足りない物
- `MeshRequest` は行列を `objectTransformData` の1つしか持てない。1万個描くには依頼が1万個要り、`RenderQueue::Request`（PSO の鍵・`MakeBatchKey` のハッシュ）も1万回走る。
- `RenderQueue::FlushMeshList` は、隣どうしの「同じ形・同じ見た目」の依頼の行列を `transforms` に並べて、1回の `DrawMesh` にしている。**行列を並べる所はここの2か所だけ**（先頭の `req` と、まとめる `other`）。
  - 深度プリパス・色・輪郭線・影・半透明は、全部 `FlushMeshList` を通る（`FlushOpaqueMesh`・`FlushDepthPrepass`・`FlushShadowCaster`・`FlushTransparentMesh`）。`MeshRequest` の行列をほかで読む所は無い（`objectTransformData` を読むのは `FlushMeshList` と、線の `RenderContext::DrawLine` だけ。線は `LineRequest` なので別物）。だから、並べる2か所を直せば全部のパスが配列に対応する。
- `Script` には描画の依頼を積む入口が無い。`Update` で `Renderer` を呼ぶと、一時停止中は `Update` が止まるので、依頼が積まれず絵が消える（依頼は1フレームで捨てられる）。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 行列の配列をどこに持たせるか | `MeshRequest::instanceTransforms`（`std::vector<ObjectTransformData>`）。空なら今までどおり `objectTransformData` の1つ | 依頼1つで何個でも描ける。ふつうの依頼は空のまま（確保しない）なので、今までの依頼の重さは変わらない |
| 行列を並べる所 | `RenderQueue.cpp` の無名 namespace に `AppendTransforms(transforms, req)`。空なら1つ、空でなければ全部足す。`FlushMeshList` の2か所をこれに置き換える | 全部のパスがここを通るので、直すのは1か所でよい。`CanDrawInstanced`・`MakeBatchKey` はそのまま：配列で頼んだ依頼どうしも、ふつうの依頼とも、同じ形・同じ見た目ならまとまる（Primitive Renderer の球と、配列の球が同じ色なら1回の描画） |
| 行列の大きさの決まり | Primitive Renderer の Transform と同じ。Scale 1 で、球は直径 1・円柱と筒は直径 1 高さ 1・カプセルは直径 1 高さ 2・箱は 1辺 1。中で `MakeScaleMatrix(0.5) * world`（行ベクトルなので「大きさ × ワールド」） | GPU に置いた形は半径 1（箱は1辺 2）。Entity を配列に置き換えても、同じ行列で同じ大きさに見えるように（`PrimitiveRenderSystem` の `kUnitHalfSize` と同じ考え） |
| 法線用の行列 | `MakeObjectTransform` を配列の全部で1回ずつ呼ぶ（逆行列の転置を作る） | 伸ばした形（カプセルの Y だけ大きい等）でも陰が正しいように。ふつうの依頼と同じ形の `ObjectTransformData` になるので、シェーダーは何も変えない |
| 作り方 | `PushStaticMesh` と同じ：`MakeMeshRequest`（行列は配列の1つ目。カメラとの距離もそれで測る）→ `isStatic`・`vbv`・`ibv`・`indexCount` → `instanceTransforms` → `RenderQueue::Request` | 見た目（マテリアル・PBR の環境光・デカール・影）の入れ方を、球・カプセルと1か所で共有する |
| Config | `PrimitiveInstancesConfig : DrawTarget`。`shape`（`PrimitiveMeshCache::Shape`）・`worldMatrices`（`std::span<const Matrix4x4>`）・`subdivision` と、`SphereConfig`・`CapsuleConfig` と同じ見た目の項目。`transform`・`isBillboard` は持たない | 見た目の項目の名前が同じなので、`PrimitiveRenderSystem::ApplyMaterial`（`PrimitiveMaterial` を Config に入れる）がそのまま使える。span なので、vector でも array でも渡せる |
| span の持ち主 | 中で `instanceTransforms` に写す。呼んだ後に配列を消してよい（Config のコメントに書く） | 依頼は描き終わるまで残るので、ゲームの配列を指したままにすると、描く前に消されたときに壊れる |
| 何もしないとき | 配列が空・形を作れない分割数（`PrimitiveMeshCache::Get` が nullptr） | `DrawSphere` などと同じ |
| Script の入口 | `virtual void Draw() {}` を Script に足す。`ScriptSystem::Draw()` が、`LateUpdate` と同じ回し方で動いている（`IsRunning`：Start 済み・有効・消す予約なし）Script だけ呼ぶ | `IsRunning` は Start 済みも見ているので、エディタの停止中（Start 前）は呼ばれない。Start の前に Draw が来て、まだ作っていない配列を読むことも無い |
| 一時停止・ポーズ | `ScriptSystem::Draw` は絞り込まない（エディタの一時停止中もゲームのポーズ中も呼ぶ） | 依頼は1フレームで消えるので、止まっていても描かないと消える。値を動かすのは Update の仕事、Draw は「今の値を描くだけ」 |
| 呼ぶ所 | `EngineSystems::Draw` の `PrimitiveRenderSystem::Draw` の次 | 形を描く System と並べる（描く順は RenderQueue が並べ直すので、ここの順で絵は変わらない） |

**分かっている弱い所**
- 半透明（`DepthMode::TestNoWrite`）のとき、依頼どうしは奥から手前に並ぶが、**配列の中は並べ替えない**（距離は配列の1つ目で測る）。重なり方が気になるなら、ゲームが配列をカメラから遠い順に並べてから渡す。
- 画面の外の物も描く（カリングは無い。Entity で並べたときと同じ）。
- 物ごとに色を変えるには、色ごとに配列を分けて呼ぶ（1回の描画が1色）。物ごとの色を GPU に渡す形（インスタンスごとの色）は、要るようになったら `ObjectTransformData` とは別の配列で足す。
- Entity が無いので、エディタでクリックして選ぶ・Hierarchy に出す・Collider を付ける、はできない（それが要る物は Entity のまま）。
- エディタの停止中（Play の前）は Script が動かないので描かれない。

## 4. 写経
順番：**A → B** は続けて入れる（B が A の `instanceTransforms` を読む）。**C** は A の後（C が `instanceTransforms` に入れる）。**D** は A〜C と関係なく、いつ入れてもよい。**E** は Sandbox の確かめで、C・D の後。
ファイルは足さない（vcxproj はそのまま）。

### パート A：MeshRequest に行列の配列を持たせる（DrawRequest.h）

`project/HTTEngine/Graphics/Renderer/DrawRequest.h` の `MeshRequest` の「ShaderとのBind情報」に1行足す。

```cpp
	// --- ShaderとのBind情報として使う構造体 ---
	ObjectTransformData objectTransformData; // 物ごとの行列（まとめて描くときは、まとめた物の分を並べて gObjectTransforms に入れる）
	std::vector<ObjectTransformData> instanceTransforms; // 1つの依頼で同じ形をいくつも描くときの行列（Renderer::DrawPrimitiveInstances が入れる）。空なら objectTransformData の1つだけ   // ← 足す
	Material3dData materialData;
```

- `<vector>` はもう include してある。
- 不透明な依頼は `std::sort` で並べ替えるが、vector はムーブで動くので、配列ごと写すことはない。

### パート B：FlushMeshList で配列を全部並べる（RenderQueue.cpp）

`project/HTTEngine/Graphics/Renderer/RenderQueue.cpp`

**B-1** 上の無名 namespace の最後（`MakeBatchKey` の後、`} // namespace` の前）に足す。

```cpp
// ===== 依頼の行列を、まとめて描く物の行列の後ろに足す =====
// 行列の配列を持つ依頼（instanceTransforms）は全部、持たない依頼は objectTransformData の1つだけ
void AppendTransforms(std::vector<ObjectTransformData>& transforms, const MeshRequest& req) {
	if (req.instanceTransforms.empty()) {
		transforms.push_back(req.objectTransformData);
	} else {
		transforms.insert(transforms.end(), req.instanceTransforms.begin(), req.instanceTransforms.end());
	}
}
```

**B-2** `FlushMeshList` の「続く物のうち、同じ形・同じ見た目の物を1回の描画にまとめる」の所、`push_back` の2か所を置き換える。

```cpp
		transforms.clear();
		AppendTransforms(transforms, req);           // ← transforms.push_back(req.objectTransformData); を置き換える
		size_t next = index + 1;
		while (next < meshes.size()) {
			const MeshRequest& other = meshes[next];
			if (isDrawn(other)) {
				if (!CanDrawInstanced(req, other)) {
					break;
				}
				AppendTransforms(transforms, other); // ← transforms.push_back(other.objectTransformData); を置き換える
			}
			++next;
		}
		RenderContext::DrawMesh(req, transforms);
```

- `CanDrawInstanced`・`MakeBatchKey` は行列を見ないので、そのまま。
- `transforms` は RenderQueue が持つ入れ物の使い回し（`instanceTransforms_`）。1万個を一度入れれば、次のフレームからは確保し直さない。

### パート C：Renderer::DrawPrimitiveInstances（Renderer.h・Renderer.cpp）

**C-1** `project/HTTEngine/Graphics/Renderer/Renderer.h` の `CapsuleConfig` の後（`Rect3dConfig` の前）に足す。

```cpp
	// --- 同じ形をたくさん描く設定（行列の配列を受け取り、1つの依頼にする）---
	// 数千個の物を Entity ＋ Primitive Renderer で並べると、行列の更新・依頼の作成・Hierarchy の一覧が Entity の数だけ走って CPU が重くなる
	// こちらは行列の配列だけを持てばよく、GPU では1回の描画（インスタンシング）になる
	// 行列の大きさは Primitive Renderer の Transform と同じ：Scale 1 で、球は直径 1・円柱と筒は直径 1 高さ 1・カプセルは直径 1 高さ 2・箱は 1辺 1
	// 見た目（色・マテリアルなど）は全部の物で同じ。物ごとに変えたいときは、見た目ごとに配列を分けて呼ぶ
	struct PrimitiveInstancesConfig : DrawTarget {
		PrimitiveMeshCache::Shape shape = PrimitiveMeshCache::Shape::Sphere; // 形
		std::span<const Matrix4x4> worldMatrices;                  // 物ごとのワールド行列。DrawPrimitiveInstances の中で写すので、呼んだ後は消してよい
		int subdivision = 16;                                      // 丸い形の周りの分割数（3 より少ないと描かない。箱では使わない）
		Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f};                  // 色
		float alphaCutoff = 0.0f;                                  // これ以下のアルファのピクセルを捨てる
		Transform uvTransform;                                     // UVの拡縮、回転、移動
		uint32_t textureHandle = 0;                                // テクスチャハンドル
		ShadingType shadingType = ShadingType::Unlit;              // シェーディング設定
		BlendMode blendMode = BlendMode::Normal;                   // ブレンド設定（半透明は、依頼どうしは奥から手前に並ぶが、配列の中は並べ替えない）
		RasterizerType rasterizerType = RasterizerType::SolidBack; // ラスタライザ設定
		DepthMode depthMode = DepthMode::TestWrite;                // 深度設定
		const MaterialParams* material = nullptr;                  // 光沢・金属感・自己発光など（nullptr なら既定の値。切り抜きは alphaCutoff の方を使う）
		IBLEnvironment* env = nullptr;                             // 環境光（PBR に要る。無ければ PBR の代わりに Half Lambert で描く）
		Camera* camera = nullptr;                                  // カメラ設定（半透明の並び順に使う。距離は配列の1つ目で測る）
		bool receivesDecals = true;                                // false：デカールを受けない（不透明なときだけ効く）
		bool castsShadows = true;                                  // false: 影を落とさない
	};
```

- `<span>` と `PrimitiveMesh.h`（`PrimitiveMeshCache`）は、もう include してある。
- `isBillboard` は持たない（`MakeMeshRequest` は向かせ方を引数で受け取るので、要らない。`PushStaticMesh` を使わないため）。

**C-2** 同じファイルの `DrawCapsule` の宣言の後に足す。

```cpp
	/// <summary>
	/// 同じ形を、行列の配列の数だけ描く依頼を1つ追加する（GPU では1回の描画にまとまる）
	/// <para>配列が空・形を作れない分割数のときは何もしない</para>
	/// </summary>
	static void DrawPrimitiveInstances(const PrimitiveInstancesConfig& config);
```

**C-3** `project/HTTEngine/Graphics/Renderer/Renderer.cpp` の `DrawCapsule` の後に足す。

```cpp
// ===== 同じ形をたくさん =====
// PushStaticMesh と同じ作り方で、行列だけを配列の数だけ持たせる（RenderQueue が全部を並べて1回の描画にする）
void Renderer::DrawPrimitiveInstances(const PrimitiveInstancesConfig& config) {
	if (config.worldMatrices.empty()) {
		return;
	}
	const PrimitiveMeshCache::GpuMesh* mesh = instance_->primitiveMeshes_.Get(config.shape, config.subdivision);
	if (mesh == nullptr) {
		return; // 分割数が少なすぎて形にならない
	}
	// GPU に置いた形は半径 1（箱は1辺 2）なので、前から半分の大きさを掛けて、Scale 1 で直径・1辺が 1 になるようにする（Primitive Renderer と同じ）
	// 行ベクトルなので「大きさ × ワールド」の順に掛ける（先に形を縮めてから、物の行列で置く）
	constexpr float kUnitHalfSize = 0.5f;
	const Matrix4x4 unitScale = MakeScaleMatrix({kUnitHalfSize, kUnitHalfSize, kUnitHalfSize});

	// --- 見た目・描き方は1つ目の行列で作る（カメラとの距離もそれで測る）---
	MeshRequest req = MakeMeshRequest(config, unitScale * config.worldMatrices.front(), BillboardMode::None);
	req.isStatic = true;
	req.vbv = mesh->vbv;
	req.ibv = mesh->ibv;
	req.indexCount = mesh->indexCount;
	// --- 物ごとの行列（法線用の逆行列の転置も、ここで1つずつ作る）---
	req.instanceTransforms.reserve(config.worldMatrices.size());
	for (const Matrix4x4& world : config.worldMatrices) {
		req.instanceTransforms.push_back(MakeObjectTransform(unitScale * world));
	}
	RenderQueue::Request(std::move(req));
}
```

- `MakeMeshRequest` は `objectTransformData` も1つ目で作るが、`instanceTransforms` が空でないので `AppendTransforms` はそちらを使わない。
- `MakeMeshRequest` は `config.material` をその場で `Material3dData` に詰める。なので `material` が指す物は、この関数が返った後に消してよい。

**C-4** `project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h` の `ApplyMaterial` のコメントに、使える Config を足す（中身は変えない。`PrimitiveInstancesConfig` は見た目の項目の名前が同じなので、そのまま入る）。

```cpp
	/// 描く Config（MeshConfig・SphereConfig・OBBConfig・CylinderConfig・CapsuleConfig・PrimitiveInstancesConfig）に、見た目の値を入れる
```

### パート D：Script::Draw（Script.h・ScriptSystem.h・ScriptSystem.cpp・EngineSystems.cpp）

**D-1** `project/HTTEngine/ECS/Script.h` の「エンジンが呼ぶ関数」の `LateUpdate` の下に足す。

```cpp
	virtual void LateUpdate() {} // 毎フレーム（SYSTEM(...) の後。カメラの追いかけなど、全部が動いた後にしたいこと）
	virtual void Draw() {}       // 毎フレーム、描画の依頼を積むとき（Renderer::Draw〜 を呼ぶ所）。一時停止中・ゲームのポーズ中も呼ぶ（依頼は1フレームで消えるので、Update で積むと止めた間に消える）。値は変えない   // ← 足す
```

**D-2** `project/HTTEngine/Systems/Gameplay/ScriptSystem.h`

クラスの上の説明の1行を直す。

```cpp
/// <para>呼ぶのは再生中だけ（停止中・一時停止中は呼ばない。Unity と同じ）。Draw だけは描画の依頼なので、一時停止中も呼ぶ</para>
```

`LateUpdate` の宣言の下に足す。

```cpp
	// LateUpdate。SYSTEM(...) の後（filter は Update と同じ）
	static void LateUpdate(EntityFilter filter = nullptr);
	// Draw。描画の依頼を積む所（EngineSystems::Draw から）。動いている（Start を呼んだ）Script だけ呼ぶ
	// 依頼は1フレームで消えるので、一時停止中・ゲームのポーズ中も絞り込まずに呼ぶ（止まっていても描く）。エディタの停止中は Start 前なので呼ばれない
	static void Draw();
```

**D-3** `project/HTTEngine/Systems/Gameplay/ScriptSystem.cpp` の `ScriptSystem::LateUpdate` の後に足す。

```cpp
void ScriptSystem::Draw() {
	// 呼んだ先で Script が増えても大丈夫なように、添字で回す（Update と同じ）
	const size_t count = scripts.size();
	for (size_t i = 0; i < count; ++i) {
		Script& script = *scripts[i];
		if (IsRunning(script)) {
			script.Draw();
		}
	}
}
```

- `IsRunning` は「Start 済み・OnEnable 済み・enabled・消す予約なし・Entity が有効」。エディタで Stop するとシーンを読み直すので Script は Start 前に戻り、呼ばれなくなる。

**D-4** `project/HTTEngine/Systems/EngineSystems.cpp` の `EngineSystems::Draw` で、`PrimitiveRenderSystem::Draw` の次に足す（`ScriptSystem.h` はもう include してある）。

```cpp
	PrimitiveRenderSystem::Draw(gameCamera, gameEnvironment); // 決まった形（球・箱）の描画
	ScriptSystem::Draw();                                     // Script の Draw（Script が自分で積む描画の依頼。一時停止中も呼ぶ）   // ← 足す
```

### パート E：Sandbox の PrimitiveInstancingTest を新しい形に書き換える

`Use Entities` で、今までの「1体ずつ Entity」の形にも切り替えられるようにした（同じシーンで2つを比べるため）。
`Shading`・`Surface`・`Alpha`・`Outline Width`・`Casts Shadows` で、影・輪郭線・半透明も確かめられる（行列の配列の形では、Play 中に変えてもすぐ効く）。
シーン（`PrimitiveInstancingTest.scene.json`）は直さなくてよい（足した項目は、保存に無ければ初めの値になる。初めは `Use Entities` が false）。

**E-1** `project/Sandbox/Source/Scripts/Rendering/PrimitiveInstancingTest.h`（全体を差し替え）

```cpp
#pragma once
#include <vector>

#include <HTTEngine/ECS/Script.h>
#include <HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h>

//=============================================================================
// たくさんの Primitive の確かめ（行列の配列で描く DrawPrimitiveInstances と、Entity で並べる形の比べ）
//=============================================================================
// Capsule の体と Sphere の頭を Rows × Columns 体ぶん並べ、毎フレーム全部を上下に揺らす
// - Use Entities が false（ふつう）：Entity を作らずに行列の配列だけを持ち、Draw で色ごとに Renderer::DrawPrimitiveInstances を1回ずつ呼ぶ
// - Use Entities が true（比べる用）：1体ずつ Entity ＋ Primitive Renderer にする（数千個で CPU が重くなる形）
// 色は Color Count 通りだけにする（同じ形・同じ見た目の物は1回の描画にまとまるので、Draw Calls は「色の数 ＋ 頭の 1」くらいになる）


class PrimitiveInstancingTest : public Script {
public:
	void Start() override;
	void Update() override;
	void Draw() override;
	void Fields(ComponentUI& ui) override;

private:
	// 並べた1体
	struct Member {
		Vector3 basePosition;  // 体の真ん中の位置（揺らす前）
		float phase = 0.0f;    // 揺れのずれ（ラジアン。みんな同じ動きにならないように）
		int colorIndex = 0;    // 体の色の番号（kPalette の何番目か）
		GameObject body;       // 体（Use Entities のときだけ。Capsule）
		GameObject head;       // 頭（Use Entities のときだけ。Sphere。親子にしないのは、体の Scale が頭に掛からないように）
	};

	// 体・頭の見た目（Inspector の Shading・Surface・Outline・Casts Shadows を入れる）
	PrimitiveMaterial MakeMaterial(const Vector4& color) const;

	// ===== Inspector で変える値 =====
	bool useEntities_ = false;                        // true：比べる用に、1体ずつ Entity にする（始まったときだけ読む）
	int rows_ = 40;                                   // 奥行きの列の数
	int columns_ = 50;                                // 横の数
	float spacing_ = 1.0f;                            // 隣との間（m）
	float rowRise_ = 0.25f;                           // 1 列奥へ行くごとに上がる高さ（m。段になった席）
	int colorCount_ = 4;                              // 色の数（1〜kPaletteSize。多いほど描画の回数が増える）
	float bobHeight_ = 0.15f;                         // 上下に揺れる高さ（m）
	float bobSpeed_ = 6.0f;                           // 揺れの速さ（ラジアン/秒）
	ShadingType shadingType_ = ShadingType::Unlit;    // 陰の付け方
	SurfaceType surface_ = SurfaceType::Opaque;       // 透け方（Transparent なら色の A の分だけ透ける）
	float alpha_ = 0.5f;                              // Transparent・Additive のときの色の A
	float outlineWidth_ = 0.0f;                       // 輪郭線の太さ（0 なら無し。Opaque のときだけ）
	bool castsShadows_ = false;                       // 影を落とす（Opaque のときだけ）

	// ===== 実行中のみ使用 =====
	std::vector<Member> members_;                        // 並べた全部
	std::vector<std::vector<Matrix4x4>> bodyMatrices_;   // 色ごとの体の行列（Update で作り、Draw で渡す。一時停止中は前の値のまま描く）
	std::vector<Matrix4x4> headMatrices_;                // 頭の行列
	float elapsedTime_ = 0.0f;                           // 始まってからの秒
};
```

**E-2** `project/Sandbox/Source/Scripts/Rendering/PrimitiveInstancingTest.cpp`（全体を差し替え）

```cpp
#include "PrimitiveInstancingTest.h"

#include <array>
#include <cmath>
#include <format>
#include <algorithm>

#include <HTTEngine/Graphics/Renderer/Renderer.h>
#include <HTTEngine/Scene/SceneManager.h>
#include <HTTEngine/Systems/Camera/CameraSystem.h>
#include <HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h>

SCRIPT(PrimitiveInstancingTest, "Rendering"); // クラス名が保存の名前なので後から変えない

namespace {
// 体の色（sRGB）。同じ色の物は1回の描画にまとまる
constexpr std::array<Vector4, 6> kPalette = {{
    {0.85f, 0.25f, 0.25f, 1.0f}, // 赤
    {0.25f, 0.45f, 0.85f, 1.0f}, // 青
    {0.95f, 0.8f, 0.25f, 1.0f},  // 黄
    {0.3f, 0.75f, 0.4f, 1.0f},   // 緑
    {0.75f, 0.4f, 0.8f, 1.0f},   // 紫
    {0.9f, 0.55f, 0.25f, 1.0f},  // 橙
}};
constexpr int kPaletteSize = static_cast<int>(kPalette.size());
constexpr Vector4 kHeadColor = {0.95f, 0.8f, 0.68f, 1.0f}; // 頭の色（みんな同じ。頭は全部で1回の描画になる）

constexpr Vector3 kBodyScale = {0.55f, 0.45f, 0.55f}; // 体（Capsule は Scale 1 で直径 1・高さ 2 なので、直径 0.55・高さ 0.9）
constexpr float kBodyHalfHeight = 0.45f;              // 体の高さの半分（Capsule の高さ 2 × Scale の Y 0.45 ÷ 2）
constexpr float kHeadDiameter = 0.4f;                 // 頭の直径（Sphere は Scale 1 で直径 1）
constexpr float kHeadOffsetY = kBodyHalfHeight + kHeadDiameter * 0.5f; // 体の真ん中から頭の真ん中まで
constexpr float kPhaseStep = 0.37f;                   // 1 体ごとの揺れのずれ（ラジアン）

// ===== 大きさと位置だけの行列（回さない）=====
// 行ベクトルなので「大きさ × 位置」の順に掛ける
Matrix4x4 MakeScaleTranslate(const Vector3& scale, const Vector3& translation) {
	return MakeScaleMatrix(scale) * MakeTranslateMatrix(translation);
}
} // namespace


//=============================================================================
// 毎フレーム
//=============================================================================
// ===== 始まり：並べる =====
void PrimitiveInstancingTest::Start() {
	const int rows = (std::max)(rows_, 1);
	const int columns = (std::max)(columns_, 1);
	const int colorCount = std::clamp(colorCount_, 1, kPaletteSize);
	members_.clear();
	members_.reserve(static_cast<size_t>(rows) * static_cast<size_t>(columns));

	// 自分を真ん中にして、横は X、奥は +Z へ並べる
	const Vector3 origin = gameObject.transform.translation;
	const float startX = -0.5f * spacing_ * static_cast<float>(columns - 1);
	for (int row = 0; row < rows; ++row) {
		for (int column = 0; column < columns; ++column) {
			const int index = row * columns + column;
			Member member;
			member.basePosition = {startX + spacing_ * static_cast<float>(column), kBodyHalfHeight + rowRise_ * static_cast<float>(row), spacing_ * static_cast<float>(row)};
			member.phase = kPhaseStep * static_cast<float>(index);
			member.colorIndex = index % colorCount;

			// --- 比べる用：1体ずつ Entity ＋ Primitive Renderer にする（自分の子なので、位置は自分から見た位置）---
			if (useEntities_) {
				PrimitiveRendererComponent body;
				body.shape = PrimitiveShape::Capsule;
				body.material = MakeMaterial(kPalette[member.colorIndex]);
				member.body = GameObject::Create(std::format("Body {}", index), gameObject);
				member.body.transform.translation = member.basePosition;
				member.body.transform.scale = kBodyScale;
				member.body.AddComponent(body);

				PrimitiveRendererComponent head;
				head.shape = PrimitiveShape::Sphere;
				head.material = MakeMaterial(kHeadColor);
				member.head = GameObject::Create(std::format("Head {}", index), gameObject);
				member.head.transform.translation = {member.basePosition.x, member.basePosition.y + kHeadOffsetY, member.basePosition.z};
				member.head.transform.scale = {kHeadDiameter, kHeadDiameter, kHeadDiameter};
				member.head.AddComponent(head);
			} else {
				// 行列の配列で描くときは、自分の位置を足してワールドの位置にする（Entity が無いので親の行列は掛からない）
				member.basePosition = member.basePosition + origin;
			}
			members_.push_back(member);
		}
	}

	// --- 行列の入れ物（色ごと）。毎フレーム中身だけ書き換える ---
	bodyMatrices_.assign(static_cast<size_t>(colorCount), {});
	headMatrices_.clear();
}

// ===== 毎フレーム：全部を上下に揺らす =====
void PrimitiveInstancingTest::Update() {
	elapsedTime_ += Time::GetDeltaTime();

	// --- 比べる用：Entity の Transform を動かす ---
	if (useEntities_) {
		for (const Member& member : members_) {
			if (!member.body || !member.head) {
				continue; // 消された物は飛ばす
			}
			// 上にだけ跳ねる（sin の絶対値。床にめり込まない）
			const float bodyY = member.basePosition.y + bobHeight_ * std::abs(std::sin(elapsedTime_ * bobSpeed_ + member.phase));
			member.body.transform.translation.y = bodyY;
			member.head.transform.translation.y = bodyY + kHeadOffsetY;
		}
		return;
	}

	// --- 行列の配列を作り直す（Draw はこれを渡すだけ。一時停止中は Update が止まるので、前の行列のまま描かれる）---
	for (std::vector<Matrix4x4>& matrices : bodyMatrices_) {
		matrices.clear(); // clear は確保した場所を残すので、毎フレーム確保し直さない
	}
	headMatrices_.clear();
	for (const Member& member : members_) {
		const float bob = bobHeight_ * std::abs(std::sin(elapsedTime_ * bobSpeed_ + member.phase));
		const Vector3 bodyPosition = {member.basePosition.x, member.basePosition.y + bob, member.basePosition.z};
		bodyMatrices_[member.colorIndex].push_back(MakeScaleTranslate(kBodyScale, bodyPosition));
		headMatrices_.push_back(MakeScaleTranslate({kHeadDiameter, kHeadDiameter, kHeadDiameter}, {bodyPosition.x, bodyPosition.y + kHeadOffsetY, bodyPosition.z}));
	}
}

// ===== 描画の依頼：色ごとに1回、頭で1回 =====
void PrimitiveInstancingTest::Draw() {
	if (useEntities_) {
		return; // Entity の Primitive Renderer が描く
	}
	// 環境光は PBR のときだけ要る（無ければ Half Lambert で描かれる）。カメラは半透明の並び順に使う
	SceneManager* sceneManager = SceneManager::GetMain();
	IScene* scene = sceneManager ? sceneManager->GetCurrentScene() : nullptr;
	IBLEnvironment* environment = scene ? scene->GetEnvironment() : nullptr;
	Camera* camera = CameraSystem::GetMainCamera();

	// 見た目は Primitive Renderer と同じ PrimitiveMaterial から入れる（material は DrawPrimitiveInstances の中で写すので、ここの変数でよい）
	Renderer::PrimitiveInstancesConfig config;
	config.camera = camera;

	// --- 体（色ごと）---
	config.shape = PrimitiveMeshCache::Shape::Capsule;
	config.subdivision = 24;
	for (size_t color = 0; color < bodyMatrices_.size(); ++color) {
		const PrimitiveMaterial material = MakeMaterial(kPalette[color]);
		PrimitiveRenderSystem::ApplyMaterial(config, material, environment);
		config.worldMatrices = bodyMatrices_[color];
		Renderer::DrawPrimitiveInstances(config);
	}

	// --- 頭 ---
	config.shape = PrimitiveMeshCache::Shape::Sphere;
	config.subdivision = 16;
	const PrimitiveMaterial headMaterial = MakeMaterial(kHeadColor);
	PrimitiveRenderSystem::ApplyMaterial(config, headMaterial, environment);
	config.worldMatrices = headMatrices_;
	Renderer::DrawPrimitiveInstances(config);
}

// ===== 体・頭の見た目 =====
PrimitiveMaterial PrimitiveInstancingTest::MakeMaterial(const Vector4& color) const {
	PrimitiveMaterial material;
	material.color = color;
	material.shadingType = shadingType_;
	material.surface = surface_;
	if (surface_ != SurfaceType::Opaque) {
		material.color.w = alpha_;
	}
	material.params.outline.width = outlineWidth_;
	material.castsShadows = castsShadows_;
	return material;
}


//=============================================================================
// Inspector に出す・保存する値
//=============================================================================
void PrimitiveInstancingTest::Fields(ComponentUI& ui) {
	ui.Field("Use Entities", useEntities_, Tip("比べる用。true なら 1 体ずつ Entity ＋ Primitive Renderer で並べる（始まったときだけ読む）。false なら行列の配列で DrawPrimitiveInstances"));
	ui.Field("Rows", rows_, AtLeast(1.0f).Tip("奥行きの列の数（始まったときに並べる。体と頭で 1 体 2 個）"));
	ui.Field("Columns", columns_, AtLeast(1.0f).Tip("横の数"));
	ui.Field("Spacing", spacing_, AtLeast(0.1f).Tip("隣との間（m）"));
	ui.Field("Row Rise", rowRise_, AtLeast(0.0f).Tip("1 列奥へ行くごとに上がる高さ（m）"));
	ui.Field("Color Count", colorCount_, Range(1.0f, static_cast<float>(kPaletteSize)).Tip("体の色の数。同じ形・同じ色の物は1回の描画にまとまるので、Draw Calls はこの数 ＋ 頭の 1 くらいになる"));
	ui.Field("Bob Height", bobHeight_, AtLeast(0.0f).Tip("上下に揺れる高さ（m）"));
	ui.Field("Bob Speed", bobSpeed_, AtLeast(0.0f).Tip("揺れの速さ（ラジアン/秒）"));
	ui.Field("Shading", shadingType_, Tip("陰の付け方（Use Entities のときは、始まったときだけ読む）"));
	ui.Field("Surface", surface_, Tip("透け方（Transparent・Additive は Alpha の分だけ透ける）"));
	ui.Field("Alpha", alpha_, Range(0.0f, 1.0f).Tip("Transparent・Additive のときの色の A"));
	ui.Field("Outline Width", outlineWidth_, AtLeast(0.0f).Tip("輪郭線の太さ（0 なら無し。Opaque のときだけ。カメラから 1m の所での太さ（m））"));
	ui.Field("Casts Shadows", castsShadows_, Tip("影を落とす（Opaque のときだけ）"));
}
```

- 行列を作るのは `Update`、渡すのは `Draw`。一時停止中は `Update` が止まるので、止めたときの行列のまま描かれ続ける（消えない・動かない）。
- `config` は使い回してよい（`DrawPrimitiveInstances` は呼んだときに全部写す）。
- `MakeScaleTranslate` は回さない物の行列。回すなら `MakeAffineMatrix(scale, rotation（ラジアン）, translation)` を渡す。
- Entity で並べるときは自分（Crowd）の子にするので位置は自分から見た位置、行列の配列は親が無いので自分の位置を足してワールドにしている。

## 5. 確かめる

### 写しのビルド（Claude が確かめた）
- 12-04：写し（`answer-primitive-instances`）で Debug・Release ともビルドが通った（エラー 0。エンジン・Sandbox の警告 0。出るのは DirectXTex の C4865 だけで、前から出ている物）。
- 起動・見た目・Profiler の数字は確かめていない（下の「手で確かめること」）。

### 手で確かめること（Sandbox の `PrimitiveInstancingTest` シーン）
1. Play。Crowd（初めは Rows 40 × Columns 50 = 2000 体、4000 個）が揺れる。Hierarchy に Body・Head が**出ない**こと。
2. Profiler で CPU の Update・GPU の Draw Calls・FPS を見る。次に Stop → Crowd の `Use Entities` を on → Play で同じ物を見る。Rows・Columns を大きくして（例：Rows 75 × Columns 75 = 5625 体、11250 個）同じことをする。

| 並べ方 | 体の数（個数） | Update（ms） | Draw Calls | FPS |
|---|---|---|---|---|
| 配列（Use Entities off） | 2000（4000） | | | |
| Entity（Use Entities on） | 2000（4000） | | | |
| 配列（Use Entities off） | 5625（11250） | | | |
| Entity（Use Entities on） | 5625（11250） | | | |

   - 配列の Draw Calls は「Color Count ＋ 頭の 1」くらい（パスごと。深度プリパス・色でそれぞれ数える）。Entity のときとほぼ同じになるはず（GPU 側は前から1回にまとまっていた）。違いが出るのは CPU の Update。
3. **一時停止**（エディタの Pause）：Crowd が消えずに、止めたときの位置で止まる。ゲームのポーズ（UI Screen）中も同じ。
4. **Stop**：Crowd が消える（Script は Start 前に戻るので Draw は呼ばれない）。
5. **影**：`Shading` を HalfLambert、`Casts Shadows` を on。床に影が落ちる（揺れに合わせて動く）。
6. **輪郭線**：`Shading` を Toon、`Outline Width` を 0.004。全部の体・頭に線が出る。Sample Capsule（Entity の輪郭線つき）と同じ太さに見える。
7. **半透明**：`Surface` を Transparent、`Alpha` 0.5。透けて見える（配列の中は並べ替えないので、重なりの前後が少しおかしく見える所はあってよい。3章の弱い所）。Additive も見る。
8. **大きさ**：`Use Entities` on と off で、体・頭の大きさが同じ（Sample Capsule・Sample Sphere の Scale 1 と、決まりが同じ）。
9. **PBR**：`Shading` を PBR。DefaultScene の環境光で描かれる（環境光が無いシーンなら Half Lambert）。

## 6. ドキュメント
Reference は Claude が直接書いた（このブランチ）。
- [8章 描画](../Reference/08-Rendering.md) の「図形・スプライト」に `DrawPrimitiveInstances` の書き方と良い例・だめな例。「モデル無しで形を出す（Primitive Renderer）」の「たくさん並べても」から、数千個ならこちら、と指した。
- [22章 Script](../Reference/22-Script.md) の「呼ばれる関数」に `Draw`。
