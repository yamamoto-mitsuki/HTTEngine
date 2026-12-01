参照：[VertexFormat.h](../../project/HTTEngine/Graphics/Pipeline/VertexFormat.h)・[ModelImporter.cpp](../../project/HTTEngine/Graphics/Model/ModelImporter.cpp)・[Renderer.cpp（球・円柱・箱の形）](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)・[SkinCache.cpp](../../project/HTTEngine/Graphics/Renderer/SkinCache.cpp)・[Skinning.CS.shader](../../project/HTTEngine/Shader/Data/Compute/Skinning.CS.shader)・[Object3dWorld.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/Object3dWorld.hlsli.shader)・[ModelOutline.VS.shader](../../project/HTTEngine/Shader/Data/Model/ModelOutline.VS.shader)・[VertexFormat.cpp（InputLayout の作り方）](../../project/HTTEngine/Graphics/Pipeline/VertexFormat.cpp)・[8章 描画](../Reference/08-Rendering.md)・前の作業 [Outline.md](Outline.md)（3章「分かっている弱い所」の1つ目を直す）

# 輪郭線の向き（角で線が割れない背面法）

ブランチ：`develop`（592cd80）の上。答え合わせの写しは scratchpad の worktree（ブランチ `answer-outline-normal`）。
写しでは、この md のコードのまま Debug のビルドが通り（エラー・エンジンの警告なし）、Sandbox の ToonShadingTest で見た目まで確かめた。
- 箱（Primitive）・円柱（Primitive）・角で頂点の分かれたモデル（AnimatedCube.gltf）に Width 0.01 の線を付けた。前は辺の所で線が切れて板が浮いていたが、後はどれも角でつながった線になる。
- 骨で動く Walker も、Width を 0.012 まで上げて、歩いてもつながった線のまま。

12-01：頼まれて、写経せずに本体（`feature/ToonShading`）へ直接入れた（ToonShadingTest の箱・円柱・AnimatedCube も）。Debug のビルドは通った（本体での起動・見た目は未確認）。Reference の 8章の「輪郭線」を書き直した。コミットはまだ。

## 1. 頼まれたこと
- 角の多いモデル（ロボットなど）で輪郭線の Width を上げると、面が1枚ずつ板になって外へ飛び出し、黒い破片が散らばったようになる。これを直したい。
- 直し方は「輪郭線のためだけの、なめらかな向きをエンジンが作る」（MSAA や画面のエッジ検出ではない）。

## 2. 今の形と、足りない物
- 今の `ModelOutline.VS` は、頂点を **法線の向き** に Width だけ外へ出している。
- 角がはっきりしたモデルは、角の所で **頂点が面ごとに分かれている**（同じ位置に、法線の違う頂点が2〜3個）。陰を角ではっきり分けるには、面ごとに別の法線が要るからで、書き出しの間違いではない。
- 分かれた頂点は、それぞれ自分の面の向きへ動く → 面と面のつなぎ目が割れる → 割れた面は1枚ずつ板になって浮く。Width を上げるほど割れ目が広がる。**MSAA は線の縁のギザギザをなめらかにするだけなので、これは直らない。**
- 頂点の形 `Vertex3dData` は「位置・UV・法線」の3つだけ。陰と輪郭線が同じ法線を使っているので、片方だけ変えられない。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| どこに向きを持つか | `Vertex3dData` に `outlineNormal`（Vector3）を足す。36 → 48 バイト | 陰の `normal` はそのまま（角のはっきりした見た目は変わらない）。輪郭線の VS だけが `outlineNormal` を使う。別の頂点バッファ（スロット）に分けると、Primitive・Model・骨で動く物の3つで結び方が増えるので、1つの頂点に入れる |
| 向きの作り方 | 同じ位置の頂点をまとめ、その位置に触れる三角形の **面の向き × その角の角度** を足して長さ 1 にする（`OutlineNormal::Build`） | 同じ位置の頂点はみんな同じ向きになるので、膨らませてもつながったまま。角度で重み付けすると、細い三角形がたくさん集まった側に向きが引っぱられない（よく使われる作り方） |
| 同じ位置の見分け方 | 位置を細かい格子（モデルの一番長い辺 × 0.00001）のマス目の番号にして、同じ番号なら同じ位置 | 書き出しの丸めで、ほんの少しずれた頂点もまとめられる。表（`unordered_map`）で探すので、頂点が多くても速い |
| 面の表と裏 | 三角形の面の向きを、3つの頂点の法線の側にそろえる | 巻き順（右手系・左手系の向き）に頼らない。読み込みで x を反転しているので、外積の向きは思い込みで決めない |
| 打ち消し合う所 | 足した向きが「角度の合計 × 0.001」より短ければ、その頂点の `normal` を使う | 筒（ふた無し）は外の壁と内の壁が同じ位置にあり、向きが逆なので足すと 0 になる。0 を正規化すると NaN になる |
| いつ作るか | **読み込むとき1回だけ**。モデルは `ModelImporter` の `ParseMesh` の最後、Primitive の円柱は形のキャッシュを作るとき | 毎フレームは作らない（骨で動く物も、骨の行列で回すだけでよい） |
| Primitive の球 | `normal` と同じ値を入れる | 球は継ぎ目・極で分かれた頂点も法線が同じなので、表で探さなくてよい |
| Primitive の箱 | 箱の中心から角への向き | 箱は AABB・OBB で毎フレーム作る形なので、表を作る `Build` は重い。中心から角の向きなら、同じ角の3つの頂点がみんな同じ向きになる |
| 作っていない頂点 | `outlineNormal` は 0 のまま。VS は 0 なら `normal` を使う | 自分で並べた形（DrawMesh・Trail・板など）を全部直さなくてよい。今までと同じ線が出る |
| 骨で動くモデル | Skinning の CS で、`outlineNormal` も法線と同じ行列で回す。同じ計算は `SkinDirection` にまとめる | 回さないと、腕を曲げたとき線が元のポーズの向きへ出る |
| GPU に送る形 | HLSL の `VertexShaderInput` に `outlineNormal : NORMAL1`、Skinning.CS の `Vertex` にも同じ物を足す | InputLayout はシェーダーから作る（`VertexFormat::MakeInputLayout`）ので、C++ の InputLayout は直さなくてよい。頂点の幅は `sizeof(Vertex3dData)` で決まっているので、ここも直さなくてよい |

**分かっている弱い所**
- 角の所の線は少し細くなる。箱の角なら、向きが3つの面の真ん中を向くので、どの面から見ても Width の 0.58 倍くらいしか出ない（線は切れない）。
- 別のメッシュ（マテリアルの違うパーツ）どうしはまとめない。パーツが別々に閉じた形なら困らないが、1枚の面を2つのマテリアルで塗り分けた所は、その境目で線が割れることがある。
- へこんだ所（脇の下・パーツの継ぎ目のくぼみ）に線が食い込むのは、前と同じ。
- 頂点が 12 バイト増える（36 → 48）。頂点の多いモデルは、頂点バッファのメモリが 3 分の 4 倍くらいになる。

## 4. 写経
**パート A と E は同時に入れる**（頂点の幅が変わるので、Skinning の CS の `Vertex` も 48 バイトにしないと、骨で動くモデルが崩れる）。

### パート A：頂点の形（VertexFormat.h）

**[VertexFormat.h](../../project/HTTEngine/Graphics/Pipeline/VertexFormat.h)**。`Vertex3dData` を直し、下に `static_assert` を足す。
```cpp
// 3D頂点データ構造（Object3dWorld.hlsli の VertexShaderInput・Skinning.CS の Vertex と同じ並び）
struct Vertex3dData {
	Vector4 position;
	Vector2 texcoord;
	Vector3 normal;
	Vector3 outlineNormal{}; // 輪郭線で押し出す向き（同じ位置の頂点はみんな同じ向き。OutlineNormal::Build が作る）。0 のままなら輪郭線の VS は normal を使う
};
static_assert(sizeof(Vertex3dData) == 48, "Object3dWorld.hlsli の VertexShaderInput・Skinning.CS の Vertex と大きさが違います");
```
- `{}` を付けておくと、今の `{位置, UV, 法線}` の3つで書いた所は、4つ目が 0 になる。なので、頂点を並べている他の所（板・Trail・DrawMesh など）は直さなくてよい。

### パート B：向きを作る所（OutlineNormal.h・OutlineNormal.cpp。新しいファイル）

`project/HTTEngine/Graphics/Model/` に2つ足す。**`HTTEngine.vcxproj` と `.vcxproj.filters` の両方に足す**（`ModelImporter` の行の下。filters は `HTTEngine\Graphics\Model`）。

**OutlineNormal.h**
```cpp
#pragma once
#include <vector>
#include <cstdint>

#include "HTTEngine/Graphics/Pipeline/VertexFormat.h"

/// <summary>
/// 輪郭線（背面法）で頂点を押し出す向き（Vertex3dData::outlineNormal）を作る
/// <para>角がはっきりしたモデルは、角の所で頂点が面ごとに分かれている（同じ位置に、法線の違う頂点が2〜3個ある）。
/// 法線のまま押し出すと、分かれた頂点が別の向きへ動いて面のつなぎ目が割れる。
/// 同じ位置の頂点にみんな同じ向きを持たせ、つながったまま膨らむようにする</para>
/// <para>陰の計算は今までどおり normal を使う（角がはっきりした見た目は変わらない）</para>
/// </summary>
namespace OutlineNormal {

/// <summary>
/// 頂点ごとに、同じ位置に触れる三角形の面の向きを、その角の角度で重み付けして平均した向きを outlineNormal に入れる
/// <para>表と裏の面が同じ位置で重なっていて（筒の外と内の壁など）向きが打ち消し合う所は、その頂点の normal を使う</para>
/// </summary>
/// <param name="vertices">頂点（outlineNormal だけを書き換える）</param>
/// <param name="indices">三角形の頂点の番号（3つで1枚）</param>
void Build(std::vector<Vertex3dData>& vertices, const std::vector<uint32_t>& indices);

} // namespace OutlineNormal
```

**OutlineNormal.cpp**
```cpp
#include "HTTEngine/Graphics/Model/OutlineNormal.h"

#include <array>
#include <cmath>
#include <algorithm>
#include <functional>
#include <unordered_map>

namespace {
// ===== 位置の鍵 =====
// 位置を細かい格子のマス目の番号にした物。同じ位置の頂点は同じ鍵になる
struct PositionKey {
	int64_t x = 0;
	int64_t y = 0;
	int64_t z = 0;
	bool operator==(const PositionKey&) const = default;
};

// ===== 位置の鍵の hash =====
// unordered_map の鍵に使うため。3つの番号の hash を順に混ぜる（boost::hash_combine と同じ混ぜ方）
struct PositionKeyHash {
	size_t operator()(const PositionKey& key) const noexcept {
		size_t seed = 0;
		for (const int64_t value : {key.x, key.y, key.z}) {
			seed ^= std::hash<int64_t>{}(value) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
		}
		return seed;
	}
};

// ===== 位置ごとに足した面の向き =====
struct DirectionSum {
	Vector3 direction{}; // 面の向き × 角の角度 の合計
	float weight = 0.0f; // 角の角度の合計
};

constexpr float kCellRatio = 1.0e-5f;   // 格子の細かさ（モデルの一番長い辺に対する割合）。書き出しの丸めの差くらいは同じ位置とみなす
constexpr float kMinCellSize = 1.0e-7f; // 格子の細かさの下限（点が1つしか無いなど、大きさが 0 のとき）
constexpr float kCancelRatio = 1.0e-3f; // 足した向きの長さが「角度の合計 × これ」より短ければ、表と裏が打ち消し合ったとみなす

// ===== 頂点の位置（w を外す）=====
Vector3 PositionOf(const Vertex3dData& vertex) { return {vertex.position.x, vertex.position.y, vertex.position.z}; }

// ===== 格子の細かさ（モデルの一番長い辺 × kCellRatio）=====
float CellSizeOf(const std::vector<Vertex3dData>& vertices) {
	Vector3 min = PositionOf(vertices.front());
	Vector3 max = min;
	for (const Vertex3dData& vertex : vertices) {
		const Vector3 position = PositionOf(vertex);
		// (std::min) と括弧で囲むのは、Windows.h の min・max マクロに置き換えられないようにするため
		min = {(std::min)(min.x, position.x), (std::min)(min.y, position.y), (std::min)(min.z, position.z)};
		max = {(std::max)(max.x, position.x), (std::max)(max.y, position.y), (std::max)(max.z, position.z)};
	}
	const float extent = (std::max)({max.x - min.x, max.y - min.y, max.z - min.z});
	return (std::max)(extent * kCellRatio, kMinCellSize);
}

// ===== 位置 → 鍵 =====
PositionKey KeyOf(const Vector3& position, float cellSize) {
	return {std::llround(position.x / cellSize), std::llround(position.y / cellSize), std::llround(position.z / cellSize)};
}

// ===== 三角形の1つの角の角度（ラジアン）=====
// 細い三角形がたくさん集まった側に向きが引っぱられないよう、面の向きはこの角度で重み付けして足す
float CornerAngle(const Vector3& corner, const Vector3& a, const Vector3& b) {
	const Vector3 toA = a - corner;
	const Vector3 toB = b - corner;
	const float lengths = Length(toA) * Length(toB);
	if (lengths <= 0.0f) {
		return 0.0f;
	}
	return std::acos(std::clamp(Dot(toA, toB) / lengths, -1.0f, 1.0f));
}
} // namespace


//=============================================================================
// 輪郭線の向きを作る
//=============================================================================
void OutlineNormal::Build(std::vector<Vertex3dData>& vertices, const std::vector<uint32_t>& indices) {
	// 早期リターン（頂点が無い）
	if (vertices.empty()) {
		return;
	}
	// --- 頂点ごとの位置の鍵 ---
	const float cellSize = CellSizeOf(vertices);
	std::vector<PositionKey> keys;
	keys.reserve(vertices.size());
	for (const Vertex3dData& vertex : vertices) {
		keys.push_back(KeyOf(PositionOf(vertex), cellSize));
	}

	// --- 位置ごとに、触れる三角形の面の向き × 角の角度 を足す ---
	std::unordered_map<PositionKey, DirectionSum, PositionKeyHash> sums;
	for (size_t first = 0; first + 2 < indices.size(); first += 3) {
		const std::array<uint32_t, 3> triangle = {indices[first], indices[first + 1], indices[first + 2]};
		const std::array<Vector3, 3> positions = {PositionOf(vertices[triangle[0]]), PositionOf(vertices[triangle[1]]), PositionOf(vertices[triangle[2]])};
		Vector3 faceNormal = Cross(positions[1] - positions[0], positions[2] - positions[0]);
		if (LengthSq(faceNormal) <= 0.0f) {
			continue; // 潰れた三角形（面積 0）は向きが無い
		}
		faceNormal = Normalize(faceNormal);
		// 巻き順（右手系・左手系）に頼らず、頂点の法線がある側を面の表にする
		const Vector3 vertexNormals = vertices[triangle[0]].normal + vertices[triangle[1]].normal + vertices[triangle[2]].normal;
		if (Dot(faceNormal, vertexNormals) < 0.0f) {
			faceNormal = -faceNormal;
		}
		for (size_t corner = 0; corner < 3; ++corner) {
			const float angle = CornerAngle(positions[corner], positions[(corner + 1) % 3], positions[(corner + 2) % 3]);
			DirectionSum& sum = sums[keys[triangle[corner]]];
			sum.direction += faceNormal * angle;
			sum.weight += angle;
		}
	}

	// --- 頂点に入れる ---
	for (size_t index = 0; index < vertices.size(); ++index) {
		Vertex3dData& vertex = vertices[index];
		const auto found = sums.find(keys[index]);
		// 三角形に使われていない頂点・表と裏が打ち消し合った所は、その頂点の法線のまま
		if (found == sums.end() || Length(found->second.direction) <= found->second.weight * kCancelRatio) {
			vertex.outlineNormal = vertex.normal;
			continue;
		}
		vertex.outlineNormal = Normalize(found->second.direction);
	}
}
```
- `std::unordered_map<鍵, 値, hash>`：鍵から値を速く探せる表。自分で作った鍵（`PositionKey`）を使うときは、`==` と hash（3つ目の型）を渡す。
- `std::llround`：小数を一番近い整数（`long long`）に丸める。
- `bool operator==(...) const = default;`：中の変数を全部 `==` で比べる関数を、コンパイラに作らせる（C++20）。

**vcxproj**（`ModelImporter` の行の下に1行ずつ）
```xml
    <ClCompile Include="HTTEngine\Graphics\Model\OutlineNormal.cpp" />
```
```xml
    <ClInclude Include="HTTEngine\Graphics\Model\OutlineNormal.h" />
```
**vcxproj.filters**（`ModelImporter` のまとまりの下）
```xml
    <ClCompile Include="HTTEngine\Graphics\Model\OutlineNormal.cpp">
      <Filter>HTTEngine\Graphics\Model</Filter>
    </ClCompile>
```
```xml
    <ClInclude Include="HTTEngine\Graphics\Model\OutlineNormal.h">
      <Filter>HTTEngine\Graphics\Model</Filter>
    </ClInclude>
```

### パート C：モデルを読むとき（ModelImporter.cpp）

**[ModelImporter.cpp](../../project/HTTEngine/Graphics/Model/ModelImporter.cpp)**。include の最後に1行。
```cpp
#include "HTTEngine/Graphics/Model/ModelNodeImporter.h"
#include "HTTEngine/Graphics/Model/OutlineNormal.h"
```
`ParseMesh` の最後（番号を積んだ for の後、`return subMesh;` の前）に2行。
```cpp
	// 輪郭線で押し出す向き（角で分かれた頂点も、同じ位置なら同じ向きにする）
	OutlineNormal::Build(subMesh.vertices, subMesh.indices);
	return subMesh;
```

### パート D：Primitive の形（Renderer.cpp）

**[Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp)**。include に1行（`ModelManager.h` の下）。
```cpp
#include "HTTEngine/Graphics/Model/OutlineNormal.h"
```
`GenerateSphereGeometry` の `push_back` に、4つ目の値を足す。
```cpp
			geo.vertices.push_back({
			    {x, y, z, 1.0f},
                {u, v},
                {x, y, z},
                {x, y, z} // 輪郭線の向き（球は継ぎ目・極で分かれた頂点も法線が同じなので、法線のまま）
            });
```
`GenerateCylinderGeometry` の最後（`return geo;` の前）に2行。
```cpp
	// 輪郭線で押し出す向き（ふたと壁の境目で頂点が分かれているので、同じ位置なら同じ向きにする）
	OutlineNormal::Build(geo.vertices, geo.indices);
	return geo;
```
`MakeBoxGeometry` の最後（面の for の `}` の後）に足す。
```cpp
	// 輪郭線の向き：箱の中心から角へ（角の3面で分かれた頂点が同じ向きになり、つながったまま膨らむ）
	// 毎フレーム作る形なので、OutlineNormal::Build（位置で探す表を作る）は使わない
	for (Vertex3dData& vertex : outVertices) {
		vertex.outlineNormal = Normalize(Vector3{vertex.position.x - center.x, vertex.position.y - center.y, vertex.position.z - center.z});
	}
}
```

### パート E：骨で動くモデル（Skinning.CS.shader）

**[Skinning.CS.shader](../../project/HTTEngine/Shader/Data/Compute/Skinning.CS.shader)**。`Vertex` に1行。
```hlsl
struct Vertex
{
    float32_t4 position;
    float32_t2 texcoord;
    float32_t3 normal;
    float32_t3 outlineNormal; // 輪郭線で押し出す向き（法線と同じく曲げる）
};
```
`gSkinningInformation` の下（`// 1グループ = 64スレッド` の上）に、向きを曲げる関数を足す。
```hlsl
// ===== 向き（法線など）を骨4本で曲げて、重みで混ぜる =====
// 3x3 で回すだけ（位置の移動は要らない）。混ぜると長さが1でなくなるので戻す
// 長さ 0 の向き（輪郭線の向きを作っていない頂点）は 0 のまま返す（normalize(0) は NaN になる）
float32_t3 SkinDirection(float32_t3 direction, VertexInfluence influence)
{
    float32_t3 skinned;
    skinned  = mul(direction, (float32_t3x3) gMatrixPalette[influence.index.x].skeletonSpaceInverseTransposeMatrix) * influence.weight.x;
    skinned += mul(direction, (float32_t3x3) gMatrixPalette[influence.index.y].skeletonSpaceInverseTransposeMatrix) * influence.weight.y;
    skinned += mul(direction, (float32_t3x3) gMatrixPalette[influence.index.z].skeletonSpaceInverseTransposeMatrix) * influence.weight.z;
    skinned += mul(direction, (float32_t3x3) gMatrixPalette[influence.index.w].skeletonSpaceInverseTransposeMatrix) * influence.weight.w;
    float lengthSq = dot(skinned, skinned);
    return (lengthSq > 0.0f) ? skinned * rsqrt(lengthSq) : skinned;
}
```
`main` の法線の所（`// --- 法線（3x3 で回すだけ…` から `normalize` の行までの6行）を、この3行に置き換える。
```hlsl
    // --- 法線・輪郭線の向き（SkinDirection。同じ曲げ方）---
    skinned.normal = SkinDirection(input.normal, influence);
    skinned.outlineNormal = SkinDirection(input.outlineNormal, influence);
```
- `StructuredBuffer` は、C++ と違って 16 バイトにそろえずに詰めて並ぶ。なので `Vertex` は 16＋8＋12＋12＝48 バイトで、C++ の `Vertex3dData` と同じ大きさになる。
- `rsqrt(x)` は `1 / sqrt(x)`。長さで割る代わりに掛ける。

### パート F：輪郭線の VS（Object3dWorld.hlsli・ModelOutline.VS）

**[Object3dWorld.hlsli.shader](../../project/HTTEngine/Shader/Data/Model/Object3dWorld.hlsli.shader)**。`VertexShaderInput` に1行。
```hlsl
// ===== VS に入る頂点（C++ の Vertex3dData と同じ並び）=====
struct VertexShaderInput {
    float32_t4 position      : POSITION0;
    float32_t2 texcoord      : TEXCOORD0;
    float32_t3 normal        : NORMAL0;
    float32_t3 outlineNormal : NORMAL1; // 輪郭線で押し出す向き（輪郭線の VS だけが使う。0 なら normal を使う）
};
```
**[ModelOutline.VS.shader](../../project/HTTEngine/Shader/Data/Model/ModelOutline.VS.shader)**。上のコメントの2行目を直す。
```hlsl
// 頂点を輪郭線の向き（outlineNormal）に Outline Width だけ外へ出す。PSO は表の面を描かないので、膨らんだ形の裏の面だけが残り、元の面より外にはみ出た所が線に見える
```
`main` の始めの `ToWorld` の所を、押し出す向きを選んでから呼ぶ形にする。
```hlsl
    // --- 押し出す向き ---
    // 法線ではなく outlineNormal（同じ位置の頂点はみんな同じ向き）。角で分かれた頂点が別々の向きへ動くと、面のつなぎ目が割れて破片のように飛び出す
    // 作っていない頂点（コードで並べた形など。0 のまま）は法線を使う
    float3 direction = (dot(input.outlineNormal, input.outlineNormal) > 0.0f) ? input.outlineNormal : input.normal;

    // ワールドの位置と押し出す向き（色を塗る VS と同じ変換。Object3dWorld.hlsli）
    float4 worldPos;
    float3 worldNormal;
    ToWorld(input.position, direction, worldPos, worldNormal);

    // --- 押し出す向きに膨らませる ---
```
- 色を塗る `Object3d.VS` も同じ `VertexShaderInput` を使うが、`outlineNormal` は読まないので、陰は変わらない。

## 5. 確かめ方
1. Debug でビルドする（エラーが無いこと）。
2. Sandbox の `ToonShadingTest` に、角のある物を足して線を太くする。写しではこの3つを後ろの列（z 3.5）に置いた。
   - 箱：Primitive の Box、Toon、Outline Width 0.01
   - 円柱：Primitive の Cylinder、Toon、Outline Width 0.01
   - 角で頂点が分かれたモデル：Model Renderer に `HTTEngine/Resources/Model/AnimatedCube/AnimatedCube.gltf`、Toon、Outline Width 0.01
3. 辺・角で線が切れず、板が浮かないこと。比べたいときは、`ModelOutline.VS` の `direction` を一時的に `input.normal` にすると前の割れ方に戻る（シェーダーは起動のたびに読み直すので、ビルドし直さなくてよい）。
4. 骨で動く Walker の Width を上げても、歩いている間ずっと線がつながっていること。
5. 前のシーン（球・ビルボードの物・Trail など）の見た目が変わっていないこと。
6. ロボットのモデルで、Width を上げても破片が出ないこと。パーツの継ぎ目のくぼみに線が食い込むのは、背面法のもともとの弱い所（3章）。

## 6. この後
- Reference の 8章「輪郭線」の弱い所の1つ目（角で線が切れる）を、「角で頂点が分かれていても、読み込むときに作る向きで押し出すので切れない。ただ角の所は少し細くなる」に書き直す。
- 内側の線（パーツの継ぎ目）も欲しくなったら、画面のエッジ検出（深度・法線）を足して、背面法と重ねる。
