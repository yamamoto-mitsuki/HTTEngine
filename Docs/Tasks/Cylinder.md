参照：[PrimitiveRendererComponent.h](../../project/HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h)・[PrimitiveRenderSystem.h](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h)・[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)・[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)・[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)（`GenerateSphereGeometry`・`MakeBoxGeometry`・`PushMesh`）・[RenderStates.cpp](../../project/HTTEngine/Graphics/Pipeline/RenderStates.cpp)（裏面カリング・`FrontCounterClockwise = FALSE`）・[HitShape.cpp](../../project/HTTEngine/Math/Geometry/HitShape.cpp)（円の半径に Scale が掛かる所）・[8章 描画](../Reference/08-Rendering.md#モデル無しで形を出すprimitive-renderer)・[25章 当たり](../Reference/25-HitDamage.md)・TD2_2 の [Boss.md](../../../TD2_2/docs/Boss/Boss.md)・[BossShockwave.cpp](../../../TD2_2/project/Source/Scripts/Boss/BossProjectiles/BossShockwave.cpp)・[BossShockwave.prefab](../../../TD2_2/project/Resources/prefabs/BossShockwave.prefab)・[Unity：Primitive and placeholder objects（Cylinder）](https://docs.unity3d.com/Manual/PrimitiveObjects.html)

# Primitive Renderer に円柱（Cylinder）と筒（Tube）を足す

ブランチ：`feature/Cylinder`（`develop` 27a3eed から）。2026-11-27 にユーザーの指示で、5 章の写経の分を本体に直接入れた（6 章の終わりの「確かめたこと」）。7 章（TD2_2）はまだ。

## 1. 頼まれたこと
- TD2_2 のボスの衝撃波の見た目を作りたい。そのためにシリンダー（円柱）を足す。
- 衝撃波の当たりの輪が、広がるほど太くなるのも直したい（7 章）。

## 2. 解説：円柱とは

### 2.1 形の作り
円柱は「上のふた」「下のふた」「側面」の 3 つでできている。

- **側面**：円を N 等分して（分割数。ここでは `subdivision`）、細長い四角を丸く並べた物。四角 1 つは三角形 2 つ。分割数が少ないと角ばって見える（8 なら八角柱）。32 あれば、ふつうの距離では丸く見える。
- **ふた**：真ん中の点と、周りの点 N 個を結んだ、ピザのように切った三角形 N 個。
- 角度 θ の点の位置は `(cos θ, y, sin θ)`。球を作る `GenerateSphereGeometry` も、横の角度は同じ式（`x = cos(lon)`・`z = sin(lon)`）。

### 2.2 頂点に持たせる 3 つ
エンジンの頂点（`Vertex3dData`）は「位置・UV・法線」の 3 つを持つ。

| 持つ物 | 側面 | ふた |
|---|---|---|
| 位置 | `(cos θ, ±1, sin θ)` | 真ん中 `(0, ±1, 0)` と周り `(cos θ, ±1, sin θ)` |
| 法線（光を受ける向き） | 中心から外へ、横向き `(cos θ, 0, sin θ)` | まっすぐ上 `(0, 1, 0)` か下 `(0, -1, 0)` |
| UV（絵のどこを貼るか） | U ＝ 周りの角度（0〜1 で一周）、V ＝ 高さ（上が 0・下が 1） | 絵の真ん中の円 `(x × 0.5 + 0.5, z × 0.5 + 0.5)` |

- **側面とふたのふちは、同じ位置に頂点を 2 つ置く**。位置は同じでも法線が違う（側面は横向き、ふたは上向き）ので、1 つにまとめると、ふちの光が丸まってぼやける。箱の `MakeBoxGeometry` が 8 つの角を 24 頂点にしているのと同じ理由。
- **側面の 1 周は N + 1 個**。U は 0 から 1 まで進むので、最後の点（θ ＝ 360°）は最初の点と同じ位置で、U だけ 1 にする。1 つにまとめると、最後の四角で U が 0.97 → 0 と逆に戻って、絵が 1 周ぶんぎゅっと縮んで貼られる（継ぎ目）。球の `kVertPerRow = subdivision + 1` も同じ理由。

### 2.3 表と裏（巻き順）
三角形には表と裏がある。エンジンは「画面で見て、3 つの頂点が時計回りに並んでいる方が表」（[RenderStates.cpp](../../project/HTTEngine/Graphics/Pipeline/RenderStates.cpp) の `FrontCounterClockwise = FALSE`）とし、裏は描かない（裏面カリング `CULL_MODE_BACK`）。見えない面を描かずに済むので速い。

- 側面は、球と同じ並び `{左下, 左上, 右下, 左上, 右上, 右下}` にすれば、外から見て時計回りになる。
- 上のふたは、上から見て時計回りに並べる。真上から見ると θ が増える向きは反時計回りなので、`{真ん中, 次の点, 今の点}` の順にする。下のふたは下から見るので、向きが反対の `{真ん中, 今の点, 次の点}`。

### 2.4 Scale と大きさ
- 作る形は **半径 1・高さ 2（Y が −1〜1。真ん中が原点）**。球も「半径 1 の球を作って、Scale × 0.5 で描く」ので、それにそろえる。
- Primitive Renderer では Scale 1 で **直径 1・高さ 1**。Unity の Cylinder は高さ 2 だが、このエンジンの球・箱は「Scale 1 で大きさ 1」なので、そちらに合わせる。
- 原点は真ん中（球・箱と同じ）。床に立てたいときは、Position の Y を高さの半分だけ上げる。

## 3. 解説：衝撃波に使うときの形（筒）

衝撃波は「ボスの足元から、光る輪の壁が広がっていく」見た目。円柱のままだと、2 つ困る。

1. **ふたが見える**：上から見ると、輪ではなく光る円盤になる。
2. **奥の壁が消える**：ふたを外すと中が見えるようになるが、奥の壁はこちらに裏を向けている（外向きの面を内側から見ている）。裏面カリングで消えるので、手前の半円しか見えない。

### 3.1 内側の壁を、もう 1 枚作る（両面描きにしない理由）
奥の壁を見せる方法は 2 つある。

| やり方 | 中身 | 困ること |
|---|---|---|
| 両面描き（`RasterizerType::SolidNone`） | 裏も描く | 裏の面の法線は外向きのまま。光を受ける Shading（Half Lambert など）にすると、内側が光の向きと逆の陰になる。エンジンのシェーダーは表か裏かを見ていない（`SV_IsFrontFace` を使っていない） |
| **内向きの壁をもう 1 枚作る（採る）** | 同じ位置に、法線を内向き・巻き順を逆にした壁を足す | 頂点が 2 倍になる（32 分割で 132 頂点。気にならない数） |

内向きの壁なら、Unlit でも、光を受ける Shading でも正しく見える。裏面カリングのまま（`SolidBack`）でよいので、描き方の設定も増えない。

### 3.2 「筒」を別の形（Shape）にする理由
「円柱＋ふたの有無のチェック」ではなく、Shape に `Tube`（筒）を足す。
- ふたを外すときは、いつも内側の壁も要る（中が見えるので）。「ふた無し・内側も無し」は穴の空いた見た目になるだけで、使い道が無い。なので、2 つを別々に選べるようにしない。
- Shape の選択肢 1 つで決まるので、Inspector に「円柱のときだけ出る項目」が増えない。保存も今の `"shape"` のまま（名前で保存されるので、前のシーンはそのまま読める）。

### 3.3 光らせ方
筒の見た目は、今の Primitive Material の項目だけで作れる。

| 項目 | 値 | 理由 |
|---|---|---|
| Surface | `Additive`（加算） | 後ろの絵に色を足す。**黒は「足す物が無い」ので透明と同じ**に見える。なので、アルファの無い画像でも消えていく見た目を作れる |
| Shading | `Unlit` | 光の向きで暗くならない（光る物は自分で光っている） |
| Intensity | 2〜4 | 1 より大きいと HDR の明るさになり、ブルームでにじむ |
| Texture | 縦のグラデーション（上が黒・下が白） | V は上が 0・下が 1 なので、画像の上が筒の上になる。下が明るく、上へ行くほど消えていく壁になる |
| Cast Shadows | 外す | Additive は影を落とさないが、Opaque に戻したときのため |

## 4. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| 置き場所 | `PrimitiveShape` に `Cylinder`・`Tube` を足す。新しい Component は作らない | 「モデル無しで決まった形を描く」は Primitive Renderer の仕事。見た目（`PrimitiveMaterial`）もそのまま使える |
| 筒 | 別の Shape（`Tube`）。ふた無し＋内向きの壁 | 3.1・3.2 |
| 頂点を作る所 | `Renderer::GenerateCylinderGeometry(subdivision, hasCaps)`。`Renderer::DrawCylinder` と `CylinderConfig` を足す | 球（`GenerateSphereGeometry`・`DrawSphere`・`SphereConfig`）と同じ形。Renderer はほかの所からも円柱を描ける |
| キャッシュ | 分割数とふたの有無ごとに 1 回だけ作る（`std::map<std::pair<int, bool>, …>`） | 球と同じ。毎フレーム sin・cos を計算しない |
| キャッシュの型の名前 | `SphereGeometry` を `MeshGeometry` に変える | 円柱にも使うので、球の名前のままだと読み違える（既存の名前を変えてよい決まり） |
| 大きさ | 半径 1・高さ 2 で作り、Scale × 0.5 で描く（Scale 1 で直径 1・高さ 1） | 2.4 |
| 分割数 | 32（Inspector には出さない） | 球も 16 で固定。分割を変えたくなったら、そのとき Component に足す |
| 球と円柱の同じ所 | `FillUnitShapeConfig`（テンプレート）にまとめる | 「ワールド行列を分ける・×0.5・見た目を入れる」の 6 行を 2 つ書かない |
| 描く形の分け方 | `if` を `switch` に変える | 値が 4 つになったので（決まりの「3 つ以上は switch」） |

## 5. 写経

### パート A：形の選択肢（PrimitiveRendererComponent.h）

**[PrimitiveRendererComponent.h](../../project/HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h)** の頭のコメント（10〜13 行目）を直す。
```cpp
// モデルのファイルを使わずに、決まった形（球・箱・円柱・筒）を描く。Entityに付けるComponent（カテゴリ：Rendering3D）
/// モデルのファイルを使わない形の見た目（Primitive Renderer の球・箱・円柱・筒、Elastic Surface の板・支柱、Polygon Renderer の足場で共通）
// 大きさは Transform の Scale（Scale が 1 なら、球は直径1・箱は1辺1・円柱は直径1で高さ1。Collider の初期値と同じ大きさ）
// 描くのは PrimitiveRenderSystem。Unity の「3D Object → Sphere / Cube / Cylinder」の見た目の所と同じ
```

`PrimitiveShape` と `EnumTips` を、まるごと置き換える。
```cpp
/// <summary>
/// 形
/// </summary>
enum class PrimitiveShape {
	Sphere,   // 球
	Box,      // 箱
	Cylinder, // 円柱（上下のふたあり）
	Tube,     // 筒（円柱の上下のふたを外した物。中が見えるので、内側の壁もある）
};

// 選択肢ごとの説明（Inspector で選択肢にマウスを乗せると出る。書き方は EnumTips.h）
constexpr auto EnumTips(PrimitiveShape) {
	using enum PrimitiveShape;
	return MakeEnumTips<PrimitiveShape>({
	    {Sphere, "球（Scale 1 で直径 1）"},
	    {Box, "箱（Scale 1 で 1 辺 1）"},
	    {Cylinder, "円柱（Scale 1 で直径 1・高さ 1。真ん中が原点）"},
	    {Tube, "筒。円柱の上下のふたを外し、内側の壁も描く（広がる輪・光の柱など。Surface を Additive にすると黒が透ける）。Scale 1 で直径 1・高さ 1"},
	});
}
```

### パート B：Renderer の宣言（Renderer.h）

**[Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h)** の include に `<map>` と `<utility>` を足す（キャッシュの鍵に使う）。
```cpp
#pragma once
#include <array>
#include <cstddef>
#include <span>
#include <list>
#include <map>
#include <memory>
#include <vector>
#include <string>
#include <cstdint>
#include <utility>
#include <unordered_map>
```

`SphereConfig` の下（`Rect3dConfig` の上）に足す。
```cpp
	// --- 3D円柱の描画設定 ---
	// 形は半径 1・高さ 2（Y が -1〜1。真ん中が原点）。大きさは transform.scale で変える（DrawSphere と同じ）
	struct CylinderConfig : DrawTarget {
		Transform transform;                                       // 拡縮、回転、移動
		Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f};                  // 色
		float alphaCutoff = 0.0f;                                  // これ以下のアルファのピクセルを捨てる
		Transform uvTransform;                                     // UVの拡縮、回転、移動（側面は U が周り・V が高さ。上が 0）
		uint32_t textureHandle = 0;                                // テクスチャハンドル
		int subdivision = 32;                                      // 周りの分割数（円を何等分するか。3 より少ないと描かない）
		bool hasCaps = true;                                       // true：上下のふたを作る（円柱）／false：ふたを作らず、内向きの壁を作る（筒。中から見える）
		ShadingType shadingType = ShadingType::Unlit;              // シェーディング設定
		BlendMode blendMode = BlendMode::Normal;                   // ブレンド設定
		RasterizerType rasterizerType = RasterizerType::SolidBack; // ラスタライザ設定（筒の内側は内向きの壁を作るので、両面にしなくてよい）
		DepthMode depthMode = DepthMode::TestWrite;                // 深度設定
		const MaterialParams* material = nullptr;                  // 光沢・金属感・自己発光など（nullptr なら既定の値。切り抜きは alphaCutoff の方を使う）
		IBLEnvironment* env = nullptr;                             // 環境光（PBR に要る。無ければ PBR の代わりに Half Lambert で描く）
		Camera* camera = nullptr;                                  // カメラ設定
		bool receivesDecals = true;                                // false：デカールを受けない（不透明なときだけ効く）
		bool castsShadows = true;                                  // false: 影を落とさない
		bool isBillboard = false;                                  // 使わない（円柱をカメラに向けても意味が無い）。PushMesh が読むので置いてある
	};
```

`DrawSphere` の宣言の下に足す。
```cpp
	/// <summary>
	/// 3D円柱（hasCaps が false なら筒）の描画リクエストを追加する
	/// </summary>
	static void DrawCylinder(const CylinderConfig& config);
```

private の、球のキャッシュの所（`struct SphereGeometry` から `sphereGeometryCache_` まで）を置き換える。
```cpp
	// コードで作る形の頂点・番号（球・円柱のキャッシュで共通）
	struct MeshGeometry {
		std::vector<Vertex3dData> vertices;
		std::vector<uint32_t> indices;
	};
	std::unordered_map<int, MeshGeometry> sphereGeometryCache_; // 球（分割数ごと）
	// 円柱・筒（分割数とふたの有無ごと）。std::pair には std::hash が無いので unordered_map ではなく map（鍵の大小で並べて探す。数個しか入らないので速さは変わらない）
	std::map<std::pair<int, bool>, MeshGeometry> cylinderGeometryCache_;
```

一番下の `GenerateSphereGeometry` の宣言を置き換えて、円柱の宣言を足す。
```cpp
	/// <summary>
	/// 球のジオメトリを生成する（頂点・インデックス）
	/// subdivision: 経線・緯線の分割数
	/// </summary>
	static MeshGeometry GenerateSphereGeometry(int subdivision);

	/// <summary>
	/// 円柱のジオメトリを生成する（半径 1・高さ 2。Y が -1〜1）
	/// <para>hasCaps が false なら、ふたの代わりに内向きの壁を作る（筒）。法線を内向き・巻き順を逆にした壁なので、裏面カリングのまま中から見え、光も正しく当たる</para>
	/// </summary>
	/// <param name="subdivision">周りの分割数（3 以上）</param>
	/// <param name="hasCaps">上下のふたを作るか</param>
	static MeshGeometry GenerateCylinderGeometry(int subdivision, bool hasCaps);
```

### パート C：Renderer の中身（Renderer.cpp）

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)** の `DrawSphere` の中、1 行だけ型の名前を変える。
```cpp
	const MeshGeometry& geo = it->second;
```

`DrawSphere` の下に足す。
```cpp
// ===== Cylinder =====
void Renderer::DrawCylinder(const CylinderConfig& config) {
	// 早期リターン（3 より少ないと円にならない）
	if (config.subdivision < 3) {
		return;
	}
	// ジオメトリキャッシュ（分割数とふたの有無ごとに1回生成）
	const std::pair<int, bool> key = {config.subdivision, config.hasCaps};
	auto it = instance_->cylinderGeometryCache_.find(key);
	if (it == instance_->cylinderGeometryCache_.end()) {
		it = instance_->cylinderGeometryCache_.emplace(key, GenerateCylinderGeometry(config.subdivision, config.hasCaps)).first;
	}
	const MeshGeometry& geo = it->second;
	Matrix4x4 worldMatrix = MakeAffineMatrix(config.transform.scale, config.transform.rotation, config.transform.translation);
	// キャッシュはコピーして渡す（Requestが所有するため）
	PushMesh(config, std::vector<Vertex3dData>(geo.vertices), std::vector<uint32_t>(geo.indices), worldMatrix);
}
```

`GenerateSphereGeometry` の頭の 1 行（戻り値の型）を変える。
```cpp
Renderer::MeshGeometry Renderer::GenerateSphereGeometry(int subdivision) {
```
同じ関数の中の `SphereGeometry geo;` も `MeshGeometry geo;` にする。

`GenerateSphereGeometry` の下（`MakeBoxGeometry` の大見出しの上）に足す。
```cpp
//=============================================================================
// 円柱のジオメトリを生成（頂点・インデックス）
// 半径 1・高さ 2（Y が -1〜1）。生成したジオメトリは cylinderGeometryCache_ にキャッシュされる
// 巻き順は球と同じ（外から見て時計回りが表。裏面カリング D3D12_CULL_MODE_BACK と整合）
//=============================================================================
Renderer::MeshGeometry Renderer::GenerateCylinderGeometry(int subdivision, bool hasCaps) {
	const float kAngleEvery = MathUtility::kTwoPi / static_cast<float>(subdivision);
	MeshGeometry geo;

	// --- 側面の壁を 1 枚足す（outward が true なら外向き、false なら内向き）---
	// 角度ごとに「下・上」の 2 頂点を積む。i が subdivision の所は i が 0 の所と同じ位置で、U だけ 1（絵の継ぎ目で U が 1 → 0 と戻らないように）
	const auto addWall = [&geo, subdivision, kAngleEvery](bool outward) {
		const uint32_t base = static_cast<uint32_t>(geo.vertices.size());
		const float normalSign = outward ? 1.0f : -1.0f;
		for (int i = 0; i <= subdivision; ++i) {
			const float angle = kAngleEvery * static_cast<float>(i);
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			const float u = static_cast<float>(i) / static_cast<float>(subdivision);
			const Vector3 normal = {x * normalSign, 0.0f, z * normalSign}; // 中心から外へ（内向きの壁は中心へ）
			geo.vertices.push_back({{x, -1.0f, z, 1.0f}, {u, 1.0f}, normal}); // 下（V = 1。画像の下）
			geo.vertices.push_back({{x, 1.0f, z, 1.0f}, {u, 0.0f}, normal});  // 上（V = 0。画像の上）
		}
		for (int i = 0; i < subdivision; ++i) {
			const uint32_t lb = base + static_cast<uint32_t>(i) * 2; // 左下（今の角度の下）
			const uint32_t lt = lb + 1;                              // 左上（今の角度の上）
			const uint32_t rb = lb + 2;                              // 右下（次の角度の下）
			const uint32_t rt = lb + 3;                              // 右上（次の角度の上）
			if (outward) {
				geo.indices.insert(geo.indices.end(), {lb, lt, rb, lt, rt, rb}); // 外から見て時計回り（球と同じ並び）
			} else {
				geo.indices.insert(geo.indices.end(), {lb, rb, lt, lt, rb, rt}); // 逆回り＝中から見て時計回り
			}
		}
	};

	// --- ふたを 1 枚足す（y が 1 なら上、-1 なら下）---
	// 真ん中の点と、周りの点を結んだ三角形（ピザの形）。ふたには絵の継ぎ目が無いので、周りの点は subdivision 個
	const auto addCap = [&geo, subdivision, kAngleEvery](float y) {
		const uint32_t center = static_cast<uint32_t>(geo.vertices.size());
		const Vector3 normal = {0.0f, y, 0.0f}; // まっすぐ上（下のふたはまっすぐ下）
		geo.vertices.push_back({{0.0f, y, 0.0f, 1.0f}, {0.5f, 0.5f}, normal});
		for (int i = 0; i < subdivision; ++i) {
			const float angle = kAngleEvery * static_cast<float>(i);
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			geo.vertices.push_back({{x, y, z, 1.0f}, {x * 0.5f + 0.5f, z * 0.5f + 0.5f}, normal}); // 絵の真ん中の円を貼る
		}
		for (int i = 0; i < subdivision; ++i) {
			const uint32_t current = center + 1 + static_cast<uint32_t>(i);
			const uint32_t next = center + 1 + static_cast<uint32_t>((i + 1) % subdivision); // 最後は最初の点へ戻る
			if (y > 0.0f) {
				geo.indices.insert(geo.indices.end(), {center, next, current}); // 上のふた：真上から見ると角度は反時計回りに増えるので、逆に並べて時計回り
			} else {
				geo.indices.insert(geo.indices.end(), {center, current, next}); // 下のふた：真下から見ると角度は時計回りに増える
			}
		}
	};

	addWall(true);
	if (hasCaps) {
		addCap(1.0f);
		addCap(-1.0f);
	} else {
		addWall(false); // ふたが無いと中が見えるので、内向きの壁を足す（両面描きにすると、内側の法線が外向きのままで陰が逆になる）
	}
	return geo;
}
```

### パート D：Primitive Renderer から描く（PrimitiveRenderSystem.cpp）

**[PrimitiveRenderSystem.cpp](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.cpp)** の、無名の namespace の頭から `DrawSphere` の終わりまで（17〜30 行目）を置き換える。
```cpp
namespace {
constexpr float kUnitHalfSize = 0.5f; // Scale が 1 のときの、球の半径・箱の1辺の半分・円柱の半径と高さの半分（直径・1辺・高さが1になるように）
constexpr float kMinUVScale = 0.01f;  // テクスチャ1枚の大きさの下限（0 にすると UV が無限大になるので）

// ===== 球・円柱で共通：ワールド行列を 大きさ・回転・位置 に分けて、半径1の形を半分の大きさにし、見た目を入れる =====
template<class TConfig> void FillUnitShapeConfig(TConfig& config, const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	config.transform = DecomposeAffineMatrix(transform.worldMatrix);
	config.transform.scale = config.transform.scale * kUnitHalfSize;
	PrimitiveRenderSystem::ApplyMaterial(config, component.material, environment);
	config.camera = camera;
	config.isSceneHidden = isSceneHidden;
}

// ===== 球 =====
void DrawSphere(const TransformComponent& transform, const PrimitiveRendererComponent& component, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	Renderer::SphereConfig config;
	FillUnitShapeConfig(config, transform, component, camera, environment, isSceneHidden);
	Renderer::DrawSphere(config);
}

// ===== 円柱・筒（hasCaps が false なら筒）=====
void DrawCylinder(const TransformComponent& transform, const PrimitiveRendererComponent& component, bool hasCaps, Camera* camera, IBLEnvironment* environment, bool isSceneHidden) {
	Renderer::CylinderConfig config;
	config.hasCaps = hasCaps;
	FillUnitShapeConfig(config, transform, component, camera, environment, isSceneHidden);
	Renderer::DrawCylinder(config);
}
```

`Initialize` の `ComponentEditorRegistry::Register` の説明の文を直す。
```cpp
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<PrimitiveRendererComponent>>("Primitive Renderer", "Rendering3D", &DescribePrimitiveRenderer, "モデルのファイルを使わずに、球・箱・円柱・筒を描く（仮の見た目・簡単な足場・広がる輪など）。大きさは Transform の Scale"));
```

`Draw` の中の if（`if (component.shape == PrimitiveShape::Sphere) { … } else { … }`）を switch に置き換える。
```cpp
		switch (component.shape) {
		case PrimitiveShape::Sphere:
			DrawSphere(*transform, component, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Box:
			DrawBox(*transform, component, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Cylinder:
			DrawCylinder(*transform, component, true, camera, environment, isSceneHidden);
			break;
		case PrimitiveShape::Tube:
			DrawCylinder(*transform, component, false, camera, environment, isSceneHidden);
			break;
		}
```

**[PrimitiveRenderSystem.h](../../project/HTTEngine/Systems/Rendering3D/PrimitiveRenderSystem.h)** のクラスの説明を直す。
```cpp
/// <summary>
/// PrimitiveRendererComponent を持つ Entity を、その形（球・箱・円柱・筒）で描く
/// <para>形は Renderer の DrawSphere・DrawOBB・DrawCylinder を使う（頂点はエンジンがコードで作る。モデルのファイルは要らない）</para>
/// <para>見た目（PrimitiveMaterial）の見せ方と、描く Config への入れ方も持つ（Elastic Surface も同じ物を使う）</para>
/// </summary>
```
同じファイルの `ApplyMaterial` の説明の `MeshConfig・SphereConfig・OBBConfig` を `MeshConfig・SphereConfig・OBBConfig・CylinderConfig` にする。

### パート E：Reference（[08-Rendering.md](../Reference/08-Rendering.md#モデル無しで形を出すprimitive-renderer)）
- 62 行目の「球・箱を描く（Unity の 3D Object → Sphere / Cube の見た目の所）」を「球・箱・円柱・筒を描く（Unity の 3D Object → Sphere / Cube / Cylinder の見た目の所）」にする。
- Shape の行を次のように直す。
  ```
  | Shape | `Sphere`（Scale 1 で直径1）／`Box`（Scale 1 で1辺1。Entity と一緒に回る）／`Cylinder`（円柱。Scale 1 で直径1・高さ1。真ん中が原点）／`Tube`（筒。円柱の上下のふたを外し、内側の壁も描く） |
  ```
- 74 行目の下に足す。
  ```
  - 円柱・筒の側面のテクスチャは、U が周り（1 周で 0〜1）、V が高さ（上が 0・下が 1）。筒を `Additive`・`Unlit` にして、上が黒・下が白の縦のグラデーションを貼ると、下が明るく上へ消えていく光の壁になる（加算では黒が透明と同じに見える）。広がる輪にするときは Scale の X・Z を大きくする。床に立てるときは、真ん中が原点なので Position の Y を高さの半分だけ上げる。
  ```

## 6. 確かめ方（Sandbox）
1. Debug・Development・Release でビルドが通る（新しい警告なし）。ファイルは増えないので vcxproj はそのまま。
2. 縦のグラデーションの画像を作る：8×64 の PNG で、上の端が黒・下の端が白。`project/Sandbox/Resources/Textures/VerticalFade.png` に置く。
3. Sandbox に新しいシーン（`CylinderTest`）を作る。床（Box）・平行光源（影あり）を置く。
   - **A：円柱**：Shape `Cylinder`、Scale (1, 2, 1)、Position Y 1、Shading `HalfLambert`。光の向きで横が丸く陰になる。上のふたが明るく、ふちがぼやけない。床に影が落ちる。
   - **B：分割の継ぎ目**：A に市松などの画像を貼る。1 周のどこにも、絵が縮んだ帯が出ない。
   - **C：筒（光る壁）**：Shape `Tube`、Scale (6, 1, 6)、Position Y 0.5、Surface `Additive`、Shading `Unlit`、Intensity 3、Texture `VerticalFade.png`。外から見ると、手前と奥の両方の壁が見える。下が明るくにじみ、上へ消える。上から見ても円盤にならない。
   - **D：筒の中から**：Scene ビューのカメラを C の中に入れる。周りの壁がぐるりと見える。
   - **E：筒に光を当てる**：C を Opaque・HalfLambert に戻す。中から見た内側の壁が、光の向きに合った陰になる（外側と逆の陰にならない）。
4. シーンを保存して開き直す。`"shape": "Tube"` で保存されていて、開き直しても同じ形。前のシーン（SampleScene・ShadowTest）は、開いても見た目が変わらない。

### 確かめたこと（2026-11-27）
- Debug・Development・Release のビルドが通る（新しい警告なし）。
- 確認用に Sandbox へ足した物：
  - `Resources/Textures/ShockwaveJagged.png`：256×128。下が明るく、上がとげ 12 本のギザギザで黒（加算で透明）。横は 1 周でつながる。Blender に入っている Python で作った。
  - `Resources/scenes/ShockwaveTest.scene.json`：床・柱（`Cylinder`・BlinnPhong）・中が見える筒（`Tube`・Opaque・HalfLambert）・衝撃波（`Tube`・Additive・Unlit・Intensity 3・橙・ギザギザの画像・UV Scale X 0.5 で 1 周 24 本）。
  - `Source/Scripts/Effects/ShockwaveLoopTest`：筒を、ほぼ 0 から半径 7 m まで 1.2 秒で広げ（はじめ速く、だんだん遅く）、半分を過ぎたら Intensity を下げて消し、0.4 秒休んでくり返す。Y 軸で回す。
- Debug のエディタ（Scene ビュー）：柱は上のふたが明るく、横は光の向きで陰になり、床に影が落ちる。衝撃波は、手前と奥の両方の壁が見え、上から見ても円盤にならない。
- Release で ShockwaveTest を最初のシーンにして（main.cpp を一時的に変えて、確かめた後で戻した）動きを連続で撮った：足元から輪が広がり、広がるにつれて薄くなって消え、また出る。ギザギザの炎の壁になる。
- 見つけて直したこと：
  - Script で `transform.rotation.y` に角度を足すと回転が壊れて見えなくなる（`rotation` はクォータニオン）。`Rotate(transform, 軸, 角度)` を使う。
  - 筒の上のふちに細い線が出た。テクスチャがくり返し（WRAP）で読まれるので、V ＝ 0（上の端）で画像の一番下の明るい行がにじむ。遠くでは縮小した画像（ミップマップ）でもっとにじむ。画像の下の 4 行を黒へつなげて消した。
- 手で見ていない所：エディタで Play を押したときの見た目（PostMessage のクリックが ImGui に届かないので、Release で見た）、開き直したときの保存、Opaque の筒を中から見たときの陰（D・E）。

## 7. TD2_2 で衝撃波に使う（輪の太さも直す）

### 7.1 輪が太っていく理由
今の [BossShockwave.cpp](../../../TD2_2/project/Source/Scripts/Boss/BossProjectiles/BossShockwave.cpp) は、Entity の Scale の X・Z を 0.001 → 40 にして広げている。Hitbox の円は「Radius × Scale」「Inner Radius × Scale」（[HitShape.cpp](../../project/HTTEngine/Math/Geometry/HitShape.cpp) の `scaleXZ`）なので、

| 広がった半径 | 外側 | 内側（0.95 × Scale） | 輪の太さ |
|---|---|---|---|
| 4 m | 4 m | 3.8 m | 0.2 m |
| 20 m | 20 m | 19 m | 1 m |
| 40 m | 40 m | 38 m | **2 m** |

Scale は「全部の長さに掛ける倍率」なので、太さも一緒に 10 倍になる。これは Unity でも同じで、エンジンの不具合ではない。**大きさを Scale ではなく、形の値（m）で変える**のが正しい直し方。

- Hitbox の Radius・Inner Radius は、もともと m で入れられる。Script が毎フレーム「外側 ＝ 今の半径」「内側 ＝ 今の半径 − 太さ」を入れれば、太さはずっと同じになる。
- 床の予告（Hitbox Telegraph）は Hitbox の形をそのまま読むので、何もしなくても一緒に正しくなる。
- エンジンに足す物は無い（Hitbox の形を m で持つ所は、もうある）。

### 7.2 組み立て（Prefab）
`BossShockwave.prefab` は、仲間（Nemoto-Kotaro さん）が作ったファイル。直す前に声をかける。

```
BossShockwave   … Hitbox・Damage Source・Hitbox Telegraph・BossShockwave（今のまま。Scale は 1・1・1 のまま変えない）
 └ Ring         … Primitive Renderer（新しく足す。見た目の筒）
```

| 物 | 決めること |
|---|---|
| Ring | BossShockwave の子に空の Entity を作り、名前を `Ring`。Position・Scale は Script が毎フレーム入れるので、何でもよい |
| Ring の Primitive Renderer | Shape `Tube`、Surface `Additive`、Shading `Unlit`、Intensity 3、Texture は縦のグラデーション（6 章の 2 と同じ物を TD2_2 の Resources に置く）、Color は衝撃波の色、Cast Shadows を外す |
| BossShockwave の Hitbox | 今のまま（Radius・Inner Radius は Script が上書きする。Height が筒の高さにもなる） |

### 7.3 BossShockwave の書き換え
**BossShockwave.h** の private に足す。
```cpp
	// ===== Inspector で変える値 =====
	float lifeTime_ = 0.65f;  // 最大半径に達するまでの秒
	float maxRadius_ = 8.0f;  // 波の最大外半径
	float thickness_ = 0.5f;  // 輪の太さ（m。広がっても変わらない）

	// ===== 実行中のみ使用 =====
	float elapsedTime_ = 0.0f;
	GameObject ring_; // 子の Ring（見た目の筒。無くても当たりは動く）
```

**BossShockwave.cpp** の `Start` で、`SetRadius` の前に子を探す。
```cpp
	ring_ = gameObject.FindChild("Ring"); // 見た目の筒（無ければ見た目だけ出ない）
	SetRadius(kStartRadius);
	HitSystem::Activate(gameObject.handle);
```

`SetRadius` を置き換える。
```cpp
// ===== 輪の半径 =====
// 当たりの円は m で直接入れる（Scale で広げると、内側の半径にも Scale が掛かって、輪が太っていくので）
void BossShockwave::SetRadius(float radius) {
	HitboxComponent* hitbox = GetComponent<HitboxComponent>();
	if (hitbox == nullptr) {
		return;
	}
	hitbox->shape.radius = radius;
	hitbox->shape.innerRadius = (std::max)(radius - thickness_, 0.0f); // 太さが変わらない内側の半径（広がり始めは穴なし）

	// --- 見た目の筒：直径 ＝ 半径 × 2、高さ ＝ 当たりの高さ。筒は真ん中が原点なので、高さの半分だけ上げて底を床にそろえる ---
	if (ring_) {
		const float height = hitbox->shape.height;
		ring_.transform.translation = {0.0f, height * 0.5f, 0.0f};
		ring_.transform.scale = {radius * 2.0f, height, radius * 2.0f};
	}
}
```

`Fields` に 1 行足す。
```cpp
	ui.Field("Thickness", thickness_, AtLeast(0.0f).Tip("輪の太さ（m）。広がっても変わらない。ジャンプで越えにくいときは細く"));
```

- Prefab の BossShockwave に `Thickness` が出る（保存されていないので既定の 0.5）。
- 見た目の壁は厚みが 0 で、外側の半径の所に立つ。当たりは外側から内へ 0.5 m の帯。太さを大きくしたときに「壁の内側でも当たる」と感じたら、壁を `radius - thickness_ * 0.5f`（帯の真ん中）に立てる。

### 7.4 確かめること（TD2_2）
- 衝撃波が出ると、足元から光る壁の輪が広がる。上から見ても円盤にならず、奥の壁も見える。
- 床の赤い予告の輪が、広がっても同じ太さのまま（前は 40 m で 2 m になっていた）。
- 壁が来たときに地面にいると HP が 1 回だけ減る。ジャンプで越えると減らない。

## 8. 残り
- テクスチャの上下のにじみ：今は画像の作り方（下の数行を黒）でよけている。筒の V は 0〜1 で 1 回だけ貼るので、本当は V だけくり返さない（CLAMP）で読むのが正しい。Primitive Material にサンプラーの選び方（Wrap・Clamp）を足すのが置き場所（UV を流すときに一緒に考える）。
- 広がりきる前に薄くする：`Intensity` を `1 − 進み具合` で下げる（加算なので暗くなる ＝ 消えていく）。Script で書くか、Tween（UI アニメ）を 3D の Primitive にも使えるようにするかは、要るときに決める。
- テクスチャを流す（UV スクロール）：Primitive Material には UV の Scale しか無い。衝撃波の壁に流れる模様を付けたくなったら、`PrimitiveMaterial` に UV Offset（と速さ）を足すのが置き場所。
- 分割数を Inspector で変える：今は 32 で固定。とても大きい輪（半径 40 m）で角が見えたら、`PrimitiveRendererComponent` に足す。
- 太さのある輪（ドーナツの形の厚い壁）が見た目で要るときは、筒ではなく別の形（内側と外側の半径を持つ Ring）として足す。
