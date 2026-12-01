参考：
- Unreal の Skeletal Mesh Sockets（骨に付ける所を作って、武器などを付ける）：https://dev.epicgames.com/documentation/en-us/unreal-engine/skeletal-mesh-sockets-in-unreal-engine
- Unreal の AttachToComponent（親の部品＋ソケットの名前で付ける。位置・回転・大きさの付け方を選ぶ）：https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/Components/USceneComponent/AttachToComponent
- Unity の Parent Constraint（親子にせずに、別の物に付いて動く）：https://docs.unity3d.com/Manual/class-ParentConstraint.html
- glTF 2.0 の skins（骨はノード。骨の行列は根からノードをたどって掛けた物）：https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins
- 前の md：Docs/Tasks/UIWorldFollow.md（ワールド行列の手直し TransformAdjuster）・Docs/Tasks/AnimationBlend.md（ポーズとノードの行列）

# 骨に付けて動かす（Bone Attach）

モデルの骨（ノード）の位置・向きに、別の Entity を付けて動かす Component「**Bone Attach**」をエンジンに足す。

例：手に持たせる剣・頭の上のマーク・武器の先に付ける当たり（Collider・Hitbox）・頭に付ける一人称のカメラ。

- **パートA 付け先の窓口**（`ECS/EntityManager`・`TransformComponent.h`・`SceneGizmo.cpp`）：ワールド行列を「ローカル × **付け先** × 親のワールド」にできるようにする。ワールドの値を Transform に直す所（ギズモ・TranslateWorld・SetWorldRotation・SetParentKeepWorld）も付け先を入れて計算する
- **パートB 骨の名前を選ぶ欄**（`ECS/ComponentUI.h`・`.cpp`）：`ClipField` と同じ作りの `NodeField`。Inspector では、モデルのノードを木の形で並べて選ぶ
- **パートC Bone Attach**（新しい Component と System）：親のモデルの骨の行列を、付け先として渡す
- **パートD 組み込む**（`EngineSystems.cpp`・`HTTEngine.vcxproj`・`.filters`）
- **パートE Sandbox と Reference**：テストシーン BoneAttachTest、Reference の 7章・23章

パートは **A → B → C → D → E の順に写す**。A の後・B の後はビルドできる（見た目は何も変わらない）。C は D の vcxproj に足すまでビルドに入らないので、C と D は続けて写す。

ブランチは `feature/BoneAttach`（develop `43dc1be` から）。

2026-12-01 に、写経ではなく本体へ直接入れた（このブランチ）。確かめたこと：Debug・Development・Release の3つのビルドでエラーと警告が 0。Debug の Sandbox で BoneAttachTest を開き、停止中のポーズ（Preview Time）で、剣・頭の球・左手の小さな箱・棒の先の球が付き、骨の名前が無い球は付かずに止まっているのを Scene ビューで見た。まだ確かめていないこと：Play 中の動き（E-4 の 2）、Inspector の Bone の欄・注意（4・5）、ギズモ（6）、Hierarchy（7）、保存（8）、ほかのシーン（9）。

コードを写すときに1か所だけ md から直した：BoneAttachSystem.cpp に `#include "HTTEngine/ECS/GameComponent.h"` が要る（`DescribedComponentEditor` がそこにある）。下のコードは直した後の物。

## 0章 全体の形

### 0.1 何が困っていたか

- 骨の行列はもうある（`AnimationSystem::GetNodeMatrices`。骨のギズモも「ノードの行列 × Entity のワールド行列」で骨の位置を出している）。でも、Entity の親にできるのは Entity だけで、「この骨に付ける」を決める所が無い
- **Script で毎フレーム書き写すと、1フレーム遅れる**。1フレームの順番が「Script の Update・LateUpdate → … → `AnimationSystem::Update`（アニメを進める）→ `UpdateTransforms`」なので、Script が読めるのは**前のフレームのポーズ**。剣が手から少し遅れて付いてくる。アニメの後にワールド行列を作る所でしか、遅れずに付けられない
- `TransformAdjuster`（UI World Follow が使う、ワールド行列を作った後の手直し）だけで付けると、ワールド行列はできるが、**ワールドの値を Transform に直す所が骨を知らない**。骨に付けた剣をギズモで動かすと、親から見た量で動いてずれる。物理の `TranslateWorld`・カメラの `SetWorldRotation` も同じ

### 0.2 作る物・直す物

| パート | ファイル | すること |
|---|---|---|
| A | `Components/Core/TransformComponent.h` | 行列から回転を取り出す `GetRotationOf` を分ける（`GetWorldRotation` はそれを呼ぶ） |
| A | `ECS/EntityManager.h`・`.cpp` | `AttachProvider`・`AddAttachProvider`・`GetParentSpace`。`UpdateTransforms`・`CalcWorldMatrix`・`SetParentKeepWorld`・`TranslateWorld`・`SetWorldRotation` が付け先を掛ける |
| A | `Editor/Gizmos/SceneGizmo.cpp` | 親のワールド行列の代わりに `GetParentSpace` を使う |
| B | `ECS/ComponentUI.h` | `NodeField`・`NodeSourceScope` |
| B | `ECS/ComponentUI.cpp` | Inspector の `NodeField`（ノードを木の形で並べるコンボ）。赤の色の名前を `kMissingNameColor` に変える |
| C | `Components/Animation/BoneAttachComponent.h`（新しい） | `ModelNodeName`・`BoneAttachComponent` |
| C | `Systems/Animation/BoneAttachSystem.h`・`.cpp`（新しい） | 骨を名前で探す・付け先を渡す・Inspector |
| D | `Systems/EngineSystems.cpp` | Initialize・Release・Update（`UpdateTransforms` の前） |
| D | `HTTEngine.vcxproj`・`HTTEngine.vcxproj.filters` | C の3つを足す |
| E | `Sandbox/Resources/scenes/BoneAttachTest.scene.json`（新しい） | テストシーン |
| E | `Docs/Reference/23-Animation.md`・`07-Transform.md`・`Docs/Reference.md` | 使い方 |

### 0.3 使い方

**Inspector**：付けたい物（剣など）を、モデル（Model Renderer）を持つ Entity の**子**にする。Add Component → Animation → **Bone Attach**。

| 項目 | 意味 |
|---|---|
| Enabled | false の間は付けない（ふつうの子として、Transform のとおりに置く） |
| Bone | 付ける骨（親のモデルのノード）の名前。Inspector では親のモデルのノードが木の形で並ぶ（骨には「(骨)」が付く）。モデルに無い名前は赤で出す |
| Use Bone Scale | 骨の大きさも掛けるか（既定 false：位置と回転だけ） |

- **Transform の位置・回転・大きさは「骨から見た値」**（骨からのずれ）。0・0・1 なら骨の付け根にぴったり付く。持ち方（剣の角度・握る位置）は Transform で合わせる
- 子・孫も骨と一緒に動く（剣の子に Collider を付ければ、剣の当たりになる）
- 停止中も付く（Animator の Preview Time のポーズ）。親に Animator が無い・止めているときは、モデルに入っている形の骨の位置
- ギズモで動かすと、骨から見た値として Transform に入る（骨に付けたまま持ち方を直せる）
- 骨でないノード（Blender で骨の子に置いた空のオブジェクトなど）も選べる。武器ごとに「持つ所」を Blender で置いておくと、Transform を 0 のまま使える

**Script から**：骨は名前を書くだけ（そのフレームの `UpdateTransforms` から効く）。

```cpp
#include "HTTEngine/Components/Animation/BoneAttachComponent.h"

// 右手から左手へ持ち替える
if (BoneAttachComponent* attach = EntityManager::Get<BoneAttachComponent>(sword)) {
	attach->bone = "mixamorig:LeftHand";
}
```

### 0.4 決めたこと

| 決めたこと | 理由 |
|---|---|
| 付けたい物を**モデルの子**にして、子の側に骨の名前を持つ | Unreal の「親の部品 ＋ ソケットの名前」と同じ。親子なので Hierarchy で見て分かり、Prefab にもそのまま入る。親子の深さの順に行列を作るので、親（モデル）の行列がいつも先にできている |
| ワールド行列は「ローカル × **骨の行列** × 親のワールド」 | 骨の行列はモデルの中での行列（モデルの根から骨まで）。描くとき（`ModelRenderSystem`）も「骨の行列 × Entity のワールド」なので、見た目とぴったり合う |
| 骨の行列は `UpdateTransforms` が呼ぶたびに、今のポーズから読む | `EngineSystems::Update` の `UpdateTransforms` は `AnimationSystem::Update` の後なので、このフレームのポーズで付く（遅れない）。物理・カメラの後にまた `UpdateTransforms` が呼ばれても、骨の位置が消えない |
| EntityManager に「付け先（`AttachProvider`）」の窓口を足す。手直し（`TransformAdjuster`）は使わない | 手直しはワールド行列だけを変える。付け先は「親の空間」そのものを変えるので、ワールドの値を Transform に直す所（ギズモ・`TranslateWorld`・`SetWorldRotation`・`SetParentKeepWorld`）も同じ行列で計算できる。ECS の層（EntityManager）は骨を知らないまま、関数を登録してもらうだけ（手直しと同じ形） |
| 骨は**名前**で持つ | アニメのクリップと同じ。ファイルの中で骨の並び（番号）が変わっても同じ骨に付く。名前から番号は毎フレーム引き直す（Inspector・Script で名前を変えたのが、すぐ映る） |
| **Use Bone Scale の既定は false**（骨の大きさを外す） | Mixamo の glTF は Armature に 0.01 倍が入っていて、骨の行列にも 0.01 倍が入る。そのまま掛けると、大きさ 1 の剣が 1cm になる。Unreal で武器を付けるときも、大きさは付け先に合わせないことが多い。外すのは大きさだけで、骨の位置（0.01 倍した後の位置）はそのまま |
| すぐ上の親のモデルだけを見る（祖先はたどらない） | どのモデルの骨かを迷わない（Unreal もソケットは付ける部品そのものの物）。フォルダの中に置きたいときは、モデルの Entity の子にする |
| 骨が見つからない・親にモデルが無いときは、**付けずにふつうの子**として置く | 消えたり原点へ飛んだりしない。Inspector に注意が出る |
| 親が替わったフレームは、付け先を聞かれたその場で骨を引き直す | Hierarchy でモデルの下へドラッグしたとき（`SetParentKeepWorld`）、新しい親の骨で「見た目を変えない値」に直せる |

### 0.5 1フレームの順番

```
フレームの頭の最後   UpdateTransforms            ← 前のフレームのポーズで付く（Script が読む値）
Script・SYSTEM
EngineSystems::Update
  AttackTableSystem::Update
  AnimationSystem::Update                         ← このフレームのポーズを作る
  UIStateSystem::Update・TimelineSystem::Update
  BoneAttachSystem::Update     ★ここに足す       ← 骨の名前から番号を引き直す・Inspector の結果を書く
  UpdateTransforms                               ← このフレームのポーズで付く（ここから先の当たり・カメラ・描画が使う）
  CharacterController・物理・カメラの追いかけ（UpdateTransforms が何度呼ばれても、骨に付いたまま）
```

Script・SYSTEM が読む骨に付いた物のワールド行列は、ほかの物と同じく「フレームの頭の時点」（前のフレームのポーズ）。描画・当たり判定は、このフレームのポーズ。

### 0.6 今回やらないこと

- 位置だけ・回転だけ付ける（Unreal の Attachment Rules の細かい分け）。今は Use Bone Scale だけ
- 祖先のモデルの骨・別の Entity のモデルの骨に付ける（Unity の Parent Constraint の形）
- 骨のギズモ（View → Skeletons の球）をクリックして骨を選ぶ・骨の一覧の検索欄
- Script から「骨のワールド行列」を直接読む関数（今は、Bone Attach を付けた子を置いて、その子のワールド行列を読む）

## 1章 解説

### 1.1 行列を掛ける順番

エンジンの行列は**行ベクトル**（点 × 行列）なので、先に効く物を左に書く。今のワールド行列は

```
子のワールド ＝ 子のローカル × 親のワールド
```

骨に付けると、真ん中に骨の行列が入る。

```
子のワールド ＝ 子のローカル × 骨の行列 × 親のワールド
                  ↑骨から見たずれ   ↑モデルの根から骨まで   ↑モデルをワールドに置く
```

骨のギズモ（`AnimationSystem::DrawGizmos`）が骨の位置を出すのに使っている「ノードの行列 × Entity のワールド行列」に、子のローカルを左から掛けた物。描くとき（スキンのパレット）も同じ「骨の行列 × Entity のワールド」なので、メッシュの手と剣がずれない。

この真ん中の行列を、エンジンでは**付け先**（attach）と呼ぶことにする。「付け先 × 親のワールド」が、子の Transform が置かれる空間（**親の空間**。`GetParentSpace`）になる。

### 1.2 ワールドの値を Transform に直すとき

Transform は親の空間から見た値なので、ワールドの行列・向き・動かす量を Transform に直すときは、親の空間の**逆**を掛ける。

```
子のローカル ＝ 子のワールド × 逆(付け先 × 親のワールド)
```

今は 4 か所が「親のワールド」で割っている。骨に付けた物では付け先の分だけずれるので、全部 `GetParentSpace`（付け先まで入れた物）に変える。

| 所 | 何をしているか |
|---|---|
| `SceneGizmo.cpp` の `Manipulate` | ギズモでドラッグした行列を Transform に直す |
| `EntityManager::TranslateWorld` | ワールドで動かす量を、親から見た量に直す（物理の押し戻し・カメラの追いかけ） |
| `EntityManager::SetWorldRotation` | ワールドの向きを、親から見た向きに直す（カメラの回り込み） |
| `EntityManager::SetParentKeepWorld` | 親を付け替えた後も、見た目が変わらない値に直す（Hierarchy のドラッグ＆ドロップ） |

### 1.3 骨の大きさを外す

行ベクトルの行列では、1〜3 行目がその物の X・Y・Z の軸の向き、4 行目が位置。軸の長さが大きさなので、1〜3 行目をそれぞれ長さ 1 にすると、回転と位置だけが残る。

```
| Xx Xy Xz 0 |      | Xx/|X| Xy/|X| Xz/|X| 0 |
| Yx Yy Yz 0 |  →   | Yx/|Y| Yy/|Y| Yz/|Y| 0 |
| Zx Zy Zz 0 |      | Zx/|Z| Zy/|Z| Zz/|Z| 0 |
| Px Py Pz 1 |      | Px     Py     Pz     1 |  ← 位置はそのまま
```

Mixamo の walk.gltf では、Armature のノードに 0.01 倍と X 軸 90 度が入っている。手の骨の行列の 1〜3 行目の長さは 0.01 なので、外すと剣の大きさが Transform のとおりになる。位置（4 行目）はもう 0.01 倍した後のメートルなので、外さない。

### 1.4 付け先の窓口（AttachProvider）の考え方

EntityManager（ECS の層）は、骨もアニメも知らない。知っているのは Bone Attach の System だけ。なので UI World Follow の手直しと同じく、**関数を登録してもらい、Entity ごとに聞く**。

```cpp
using AttachProvider = bool (*)(Handle<Entity> handle, Matrix4x4& attach);
```

- 付け先がある Entity なら、`attach` に行列を入れて true。無ければ false（今までどおり「ローカル × 親のワールド」）
- `UpdateTransforms`・`CalcWorldMatrix`・`GetParentSpace` が呼ぶ。`UpdateTransforms` は全部の Entity について聞くので、Bone Attach が1つも無いフレームは、何も探さずに false を返す（`hasAnyAttach`）

手直し（`TransformAdjuster`）との違い：

| | 手直し（TransformAdjuster） | 付け先（AttachProvider） |
|---|---|---|
| 変える物 | できたワールド行列 | 親の空間（子の Transform が置かれる所） |
| ワールドの値を Transform に直す所 | 知らない（UI World Follow は、ギズモを UI 用に分けている） | 同じ行列で直せる |
| 使う物 | UI World Follow（UI を画面の点に置く） | Bone Attach（骨に付ける） |

## パートA 付け先の窓口

### A-1 `Components/Core/TransformComponent.h`

行列から回転を取り出す所を、ワールド行列以外にも使えるように分ける（`SetWorldRotation` が親の空間から回転を取り出すのに使う）。

今：

```cpp
// ワールドの向き（親の回転も入る。大きさは入らない）。Unity の transform.rotation と同じ
// 行列から取り出す角度は X → Y → Z の順（ラジアン）で Transform の Z → X → Y（度）と違うので、回転の行列にしてからクォータニオンにする
inline Quaternion GetWorldRotation(const TransformComponent& transform) {
	const Transform world = DecomposeAffineMatrix(transform.worldMatrix);
	return MakeQuaternionFromMatrix(MakeAffineMatrix({1.0f, 1.0f, 1.0f}, world.rotation, {0.0f, 0.0f, 0.0f}));
}
```

こうする：

```cpp
// 行列の回転だけを取り出す（大きさ・位置は外す）
// 行列から取り出す角度は X → Y → Z の順（ラジアン）で Transform の Z → X → Y（度）と違うので、回転の行列にしてからクォータニオンにする
inline Quaternion GetRotationOf(const Matrix4x4& matrix) {
	const Transform decomposed = DecomposeAffineMatrix(matrix);
	return MakeQuaternionFromMatrix(MakeAffineMatrix({1.0f, 1.0f, 1.0f}, decomposed.rotation, {0.0f, 0.0f, 0.0f}));
}

// ワールドの向き（親の回転も入る。大きさは入らない）。Unity の transform.rotation と同じ
inline Quaternion GetWorldRotation(const TransformComponent& transform) { return GetRotationOf(transform.worldMatrix); }
```

### A-2 `ECS/EntityManager.h`

**(1)** 「ワールド行列の手直し」の `AddTransformAdjuster` の下（`private:` の上）に足す。

```cpp
	// ===== 付け先（親の中の、子を付ける所）=====
	// 子のワールド行列を「ローカル × 付け先 × 親のワールド」にする行列を返してもらう関数を登録する
	// 親の中の決まった所に付ける System（Bone Attach：親のモデルの骨）が使う。付け先の無い Entity には false を返す（「ローカル × 親のワールド」のまま）
	// UpdateTransforms・CalcWorldMatrix・GetParentSpace が Entity ごとに呼ぶ。登録した順に聞いて、最初に true を返した物を使う
	using AttachProvider = bool (*)(Handle<Entity> handle, Matrix4x4& attach);
	static void AddAttachProvider(AttachProvider provider);
	// 子の Transform が置かれる空間（付け先 × 親のワールド行列。親が居なければ単位行列）
	// ワールドの値を Transform（親から見た値）に直すときに、親のワールド行列の代わりに使う（ギズモ・TranslateWorld・SetWorldRotation）
	// 親のワールド行列は UpdateTransforms の結果を使う
	static Matrix4x4 GetParentSpace(Handle<Entity> handle);
```

**(2)** `private:` の中、`CalcDepth` の宣言の下に足す。

```cpp
	// 付け先を、登録した関数に順に聞く（どれも false なら false）
	static bool FindAttach(Handle<Entity> handle, Matrix4x4& attach);
```

**(3)** メンバの `transformAdjusters_` の下に足す。

```cpp
	std::vector<AttachProvider> attachProviders_;       // 付け先を返す関数（AddAttachProvider）
```

**(4)** 「親子」の `CalcWorldMatrix`・`TranslateWorld`・`SetWorldRotation` のコメントを直す。

今：

```cpp
	// 親まで掛けたワールド行列を、今の translation / rotation / scale から計算する（UpdateTransforms を待たずに正しい値が欲しいとき）
	static Matrix4x4 CalcWorldMatrix(Handle<Entity> handle);
	// ワールド座標で worldMove だけ動かす（translation は親から見た位置なので、親の下なら、親から見た量に直して足す）
	// 親のワールド行列は UpdateTransforms の結果を使う。物理の押し戻し・カメラの追いかけが使う
	static void TranslateWorld(Handle<Entity> handle, const Vector3& worldMove);
	// ワールドの向きを worldRotation にする（rotation は親から見た向きなので、親の下なら、親の向きを外して入れる）
	// 親の向きは UpdateTransforms の結果を使う。カメラの回り込み（Camera Orbit）が使う
	static void SetWorldRotation(Handle<Entity> handle, const Quaternion& worldRotation);
```

こうする：

```cpp
	// 親まで掛けたワールド行列を、今の translation / rotation / scale から計算する（UpdateTransforms を待たずに正しい値が欲しいとき）
	// 付け先（骨など）も UpdateTransforms と同じに掛ける
	static Matrix4x4 CalcWorldMatrix(Handle<Entity> handle);
	// ワールド座標で worldMove だけ動かす（translation は親から見た位置なので、親の下なら、親の空間から見た量に直して足す）
	// 親の空間は GetParentSpace（UpdateTransforms の結果）。物理の押し戻し・カメラの追いかけが使う
	static void TranslateWorld(Handle<Entity> handle, const Vector3& worldMove);
	// ワールドの向きを worldRotation にする（rotation は親から見た向きなので、親の下なら、親の空間の向きを外して入れる）
	// 親の空間は GetParentSpace（UpdateTransforms の結果）。カメラの回り込み（Camera Orbit）が使う
	static void SetWorldRotation(Handle<Entity> handle, const Quaternion& worldRotation);
```

### A-3 `ECS/EntityManager.cpp`

**(1)** `SetParentKeepWorld` を丸ごと入れ替える。付け先は新しい親で決まる（新しい親のモデルの骨）ので、付け替えた**後**に親の空間を計算する。付け先の無い物は、今までと同じ計算になる。

```cpp
void EntityManager::SetParentKeepWorld(Handle<Entity> child, Handle<Entity> parent) {
	TransformComponent* transform = Get<TransformComponent>(child);
	if (!transform) {
		return;
	}
	// 付け替える前の見た目（ワールド行列）を覚えておく
	const Matrix4x4 world = CalcWorldMatrix(child);

	SetParent(child, parent);
	const Entity* entity = Get(child);
	if (!entity || entity->parent != parent) {
		return; // 輪になるので断られた
	}

	// 新しい親の空間（付け先 × 新しい親のワールド行列）。付け先（骨など）は新しい親で決まるので、付け替えた後に計算する
	// parent が無効（root）なら単位行列
	Matrix4x4 parentSpace = CalcWorldMatrix(parent);
	if (Matrix4x4 attach; FindAttach(child, attach)) {
		parentSpace = attach * parentSpace;
	}
	// 大きさが0の空間は逆行列が作れないので、値は直さずに付け替えるだけにする
	const Vector3 axisX = {parentSpace.m[0][0], parentSpace.m[0][1], parentSpace.m[0][2]};
	const Vector3 axisY = {parentSpace.m[1][0], parentSpace.m[1][1], parentSpace.m[1][2]};
	const Vector3 axisZ = {parentSpace.m[2][0], parentSpace.m[2][1], parentSpace.m[2][2]};
	const bool canInvert = std::abs(Dot(Cross(axisX, axisY), axisZ)) > 1e-8f; // 3つの軸が作る箱の体積（行列式）が0でない
	if (!canInvert) {
		LogManager::Warning("大きさが0の親に付けたので、位置・向き・大きさはそのままにしました");
		return;
	}

	// 自分のワールド = 自分のローカル × 親の空間 なので、ローカル = 自分のワールド × 親の空間の逆
	const Transform local = DecomposeAffineMatrix(world * Inverse(parentSpace));
	transform->translation = local.translation;
	// DecomposeAffineMatrix の角度は X → Y → Z の順（ラジアン）で、Transform の Z → X → Y（度）と違うので、回転の行列にしてからクォータニオンにする
	transform->rotation = MakeQuaternionFromMatrix(MakeAffineMatrix({1.0f, 1.0f, 1.0f}, local.rotation, {0.0f, 0.0f, 0.0f}));
	transform->eulerHint = ToEulerNearest(transform->rotation, transform->eulerHint); // Inspector の数字は、付け替える前に近い表し方で
	transform->scale = local.scale;
	transform->worldMatrix = world; // 見た目は同じなので、次の UpdateTransforms を待たずに読んでも正しい
}
```

**(2)** `CalcWorldMatrix` の中。

今：

```cpp
	// 自分 → 親 → 親の親 … の順に掛けていく（UpdateTransforms と同じ「ローカル × 親のワールド」）
	Matrix4x4 world = MakeIdentity4x4();
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		const Entity* entity = instance_->entities_.Get(current);
		const TransformComponent* transform = Get<TransformComponent>(current);
		if (!entity || !transform) {
			break; // rootの上まで来た（無効なHandle）
		}
		world = world * MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		current = entity->parent;
	}
	return world;
```

こうする：

```cpp
	// 自分 → 親 → 親の親 … の順に掛けていく（UpdateTransforms と同じ「ローカル × 付け先 × 親のワールド」）
	Matrix4x4 world = MakeIdentity4x4();
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		const Entity* entity = instance_->entities_.Get(current);
		const TransformComponent* transform = Get<TransformComponent>(current);
		if (!entity || !transform) {
			break; // rootの上まで来た（無効なHandle）
		}
		world = world * MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		// 付け先（親の骨など）があれば、親の前に掛ける
		if (Matrix4x4 attach; FindAttach(current, attach)) {
			world = world * attach;
		}
		current = entity->parent;
	}
	return world;
```

**(3)** `TranslateWorld` の中。

今：

```cpp
	Vector3 move = worldMove;
	if (const TransformComponent* parent = Get<TransformComponent>(entity->parent)) {
		// 親の向き・大きさを外す（ワールドの向き × 親のワールド行列の逆 ＝ 親から見た向き。位置は足さないので TransformNormal）
		const Vector3 local = TransformNormal(worldMove, Inverse(parent->worldMatrix));
```

こうする：

```cpp
	Vector3 move = worldMove;
	if (Get<TransformComponent>(entity->parent) != nullptr) {
		// 親の空間の向き・大きさを外す（ワールドの向き × 親の空間の逆 ＝ 親から見た向き。位置は足さないので TransformNormal）
		// 骨に付いていれば、骨の向き・大きさも外れる
		const Vector3 local = TransformNormal(worldMove, Inverse(GetParentSpace(handle)));
```

（その下の `isfinite` の所はそのまま）

**(4)** `SetWorldRotation` の中。

今：

```cpp
	Quaternion local = worldRotation;
	if (const TransformComponent* parent = Get<TransformComponent>(entity->parent)) {
		// ワールドの向き ＝ 親のワールドの向き × 親から見た向き（右に掛けた方が先に回る）なので、左から親の逆（長さ1なら共役）を掛ける
		const Quaternion fromParent = Conjugate(GetWorldRotation(*parent)) * worldRotation;
```

こうする：

```cpp
	Quaternion local = worldRotation;
	if (Get<TransformComponent>(entity->parent) != nullptr) {
		// ワールドの向き ＝ 親の空間の向き × 親から見た向き（右に掛けた方が先に回る）なので、左から親の空間の逆（長さ1なら共役）を掛ける
		// 骨に付いていれば、親の空間に骨の向きも入っている
		const Quaternion fromParent = Conjugate(GetRotationOf(GetParentSpace(handle))) * worldRotation;
```

（その下の `isfinite` の所はそのまま）

**(5)** `UpdateTransforms` の中。

今：

```cpp
		// 自分の分（大きさ → 回転 → 位置）
		transform->worldMatrix = MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		// 親がいれば、親のワールド行列を掛ける（親は先に確定している）
```

こうする：

```cpp
		// 自分の分（大きさ → 回転 → 位置）
		transform->worldMatrix = MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		// 付け先（親の骨など）があれば、親の前に掛ける（自分の Transform は、付け先から見た値になる）
		if (Matrix4x4 attach; FindAttach(handle, attach)) {
			transform->worldMatrix = transform->worldMatrix * attach;
		}
		// 親がいれば、親のワールド行列を掛ける（親は先に確定している）
```

`if (Matrix4x4 attach; …)` は C++17 の「初期化付きの if」。`attach` は if の中（else も）だけで使える変数になる。

**(6)** `AddTransformAdjuster` の下に足す。

```cpp
void EntityManager::AddAttachProvider(AttachProvider provider) {
	EnsureInitialized();
	instance_->attachProviders_.push_back(provider);
}

bool EntityManager::FindAttach(Handle<Entity> handle, Matrix4x4& attach) {
	for (const AttachProvider provider : instance_->attachProviders_) {
		if (provider(handle, attach)) {
			return true;
		}
	}
	return false;
}

Matrix4x4 EntityManager::GetParentSpace(Handle<Entity> handle) {
	const Entity* entity = Get(handle);
	const TransformComponent* parent = (entity != nullptr) ? Get<TransformComponent>(entity->parent) : nullptr;
	Matrix4x4 space = (parent != nullptr) ? parent->worldMatrix : MakeIdentity4x4();
	// 付け先（親の骨など）があれば、親のワールドの前に掛ける（UpdateTransforms と同じ）
	if (Matrix4x4 attach; FindAttach(handle, attach)) {
		space = attach * space;
	}
	return space;
}
```

### A-4 `Editor/Gizmos/SceneGizmo.cpp`

**(1)** `ParentWorldOf` を消す（`GetParentSpace` が同じことを、付け先まで入れてする）。

消す物：

```cpp
// ===== 親のワールド行列（親がいなければ単位行列）=====
Matrix4x4 ParentWorldOf(Handle<Entity> handle) {
	const Entity* entity = EntityManager::Get(handle);
	const TransformComponent* parent = entity ? EntityManager::Get<TransformComponent>(entity->parent) : nullptr;
	return parent ? parent->worldMatrix : MakeIdentity4x4();
}
```

**(2)** `Manipulate` の中。

今：

```cpp
	// --- 今のワールド行列（Inspector で変えたばかりでも合うように、Transform の値から作り直す）---
	const Matrix4x4 parentWorld = ParentWorldOf(selected);
```

こうする：

```cpp
	// --- 今のワールド行列（Inspector で変えたばかりでも合うように、Transform の値から作り直す）---
	// 親の空間（骨に付いていれば骨の分も入る。親がいなければ単位行列）
	const Matrix4x4 parentWorld = EntityManager::GetParentSpace(selected);
```

（下の `world * Inverse(parentWorld)` はそのままでよい。変数名は「親の空間」になったが、この関数の中だけなので変えなくてよい）

ここまででビルドできる。付け先を返す関数がまだ無いので、見た目は何も変わらない。

## パートB 骨の名前を選ぶ欄

### B-1 `ECS/ComponentUI.h`

**(1)** `GetClipSource` の下（`// ===== Settings の名前の一覧から選ぶ` の上）に足す。

```cpp
	// ===== モデルのノード（骨）の名前（持つのも保存も名前）=====
	// Inspector では、NodeSourceScope で決めたモデルのノードの名前から選ぶ（決めていなければ、名前を打つ欄）
	// 候補に無い名前も消さずに持つ（Inspector では赤で出す。モデルを作ったソフトで名前を戻せば、そのまま直る）
	// 保存・読み込みの係は、文字の項目と同じに扱う（候補は使わない）
	virtual void NodeField(const char* label, std::string& node, FieldStyle style = {}) { Field(label, node, style); }
	// 決まった長さまでの文字で持つ版（データの Component）
	template<size_t N>
	void NodeField(const char* label, FixedString<N>& node, FieldStyle style = {}) {
		std::string text = node.ToString();
		NodeField(label, text, style);
		// 変わったときだけ書き戻す
		if (node != text) {
			node = text;
		}
	}
	// NodeField の候補を出すモデル（ModelManager の番号。0 なら決まっていない）
	uint32_t GetNodeSource() const { return nodeSource_; }
```

**(2)** 一番下の `private:` に足す。

今：

```cpp
private:
	friend class ClipSourceScope;
	uint32_t clipSource_ = 0; // ClipField の候補を出すアニメーションのファイル（ClipSourceScope だけが変える）
};
```

こうする：

```cpp
private:
	friend class ClipSourceScope;
	friend class NodeSourceScope;
	uint32_t clipSource_ = 0; // ClipField の候補を出すアニメーションのファイル（ClipSourceScope だけが変える）
	uint32_t nodeSource_ = 0; // NodeField の候補を出すモデル（NodeSourceScope だけが変える）
};
```

**(3)** `ClipSourceScope` のクラスの下に足す。

```cpp
/// <summary>
/// この中で描く NodeField の候補を、そのモデルのノードの名前にする（抜けると前の値に戻る）
/// <para>Bone Attach は親のモデルを渡す。何を描いているかを知っているのは描く側なので、候補は NodeField の呼び手ではなく、ここで決める</para>
/// </summary>
class NodeSourceScope {
public:
	NodeSourceScope(ComponentUI& ui, uint32_t modelHandle) : ui_(ui), previous_(ui.nodeSource_) { ui.nodeSource_ = modelHandle; }
	~NodeSourceScope() { ui_.nodeSource_ = previous_; }
	// 写すと、2回戻してしまうので禁止
	NodeSourceScope(const NodeSourceScope&) = delete;
	NodeSourceScope& operator=(const NodeSourceScope&) = delete;

private:
	ComponentUI& ui_;   // 候補を変えた UI
	uint32_t previous_; // 入る前の候補（入れ子にしても戻せるように）
};
```

### B-2 `ECS/ComponentUI.cpp`

**(1)** 赤の色を、クリップとノードの両方で使う名前に変え、ノードの深さを数える関数を足す（`#ifdef USE_IMGUI` の中の namespace）。

今：

```cpp
// ===== クリップの名前の欄 =====
constexpr ImU32 kMissingClipColor = IM_COL32(255, 96, 96, 255); // ファイルに無い名前の色（攻撃表の知らない部品と同じ赤）
```

こうする：

```cpp
// ===== 名前の欄（アニメのクリップ・モデルのノード）=====
constexpr ImU32 kMissingNameColor = IM_COL32(255, 96, 96, 255); // ファイルに無い名前の色（攻撃表の知らない部品と同じ赤）
constexpr size_t kNodeIndentWidth = 2;                          // ノードの一覧で、親を1つたどるごとに下げる字数（木の形に見せる）

// モデルのノードの深さ（根から何回たどるか）
size_t CalcNodeDepth(const ModelManager::ModelAsset& asset, uint32_t index) {
	size_t depth = 0;
	// 回数の上限はノードの数（壊れたファイルで親が輪になっていても止まるように）
	for (uint32_t parent = asset.nodes[index].parent; parent != ModelManager::kInvalidNode && depth < asset.nodes.size(); parent = asset.nodes[parent].parent) {
		++depth;
	}
	return depth;
}
```

`ClipField` の中の `kMissingClipColor`（2か所）も `kMissingNameColor` に直す（Ctrl+H で、このファイルの中だけ置き換える）。

**(2)** `InspectorComponentUI`（ImGui の方）の `ClipField` の下に足す。

```cpp
	// モデルのノード（骨）の名前。NodeSourceScope で決めたモデルのノードから選ぶ
	// モデルが決まっていない（親にモデルが無いなど）なら、名前を打つ欄にする
	void NodeField(const char* label, std::string& node, FieldStyle style) override {
		// GetModelAsset は見つからないとログに警告を出すので、未選択（0）なら呼ばない
		const uint32_t source = GetNodeSource();
		const ModelManager::ModelAsset* asset = (source != 0) ? ModelManager::GetModelAsset(source) : nullptr;
		if (asset == nullptr || asset->nodes.empty()) {
			Field(label, node, style);
			return;
		}
		// --- 欄（モデルに無い名前は、消さずに赤で出す）---
		const bool isMissing = !node.empty() && ModelManager::FindNodeIndex(*asset, node) == ModelManager::kInvalidNode;
		const std::string preview = node.empty() ? "(none)" : (isMissing ? std::format("(無い) {}", node) : node);
		if (isMissing) {
			ImGui::PushStyleColor(ImGuiCol_Text, kMissingNameColor);
		}
		const bool isOpen = ImGui::BeginCombo(label, preview.c_str(), ImGuiComboFlags_HeightLarge); // 骨は数が多いので、一覧を高くする
		if (isMissing) {
			ImGui::PopStyleColor(); // 赤は欄の文字だけ（一覧の中は、いつもの色）
		}
		if (isOpen) {
			// --- 一覧（一番上に、今の無い名前。選び直すまで、そのまま持つ）---
			if (isMissing) {
				ImGui::TextColored(ImColor(kMissingNameColor), "(無い) %s", node.c_str());
				ImGui::Separator();
			}
			if (ImGui::Selectable("(none)", node.empty())) {
				node.clear();
			}
			// ノードはファイルの木の順（親のすぐ後に子）に並んでいるので、深さの分だけ下げると木の形に見える
			for (uint32_t index = 0; index < asset->nodes.size(); ++index) {
				const ModelManager::Node& candidate = asset->nodes[index];
				const std::string text = std::string(CalcNodeDepth(*asset, index) * kNodeIndentWidth, ' ') + candidate.name + (candidate.isJoint ? "  (骨)" : "");
				const bool isSelected = (candidate.name == node);
				ImGui::PushID(static_cast<int>(index)); // 同じ名前のノードが2つあっても、別の行として押せるように
				if (ImGui::Selectable(text.c_str(), isSelected)) {
					node = candidate.name;
				}
				if (isSelected) {
					ImGui::SetItemDefaultFocus(); // 開いたときに今の選択へスクロールする
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		if (isMissing) {
			ImGui::SetItemTooltip("「%s」という名前のノードがモデルにありません（付けずに、ふつうの子として置きます）。名前を戻すか、選び直してください", node.c_str());
		} else {
			DrawTooltip(style);
		}
	}
```

- Release（ImGui の無い方の `InspectorComponentUI`）には足さない。基底の `NodeField` が `Field(std::string)` を呼び、それが何もしない
- 保存・読み込みの係も足さない。基底の `NodeField` が文字の項目として保存する（`ClipField` と同じ）
- 同じ名前のノードが2つあるモデルで、骨でない方を選んでも、付くのは骨の方（`FindNodeIndex` が骨を返す。アニメと同じ決まり）

ここまででビルドできる（まだ誰も `NodeField` を呼ばない）。

## パートC Bone Attach

### C-1 `Components/Animation/BoneAttachComponent.h`（新しい）

```cpp
#pragma once
#include <cstdint>
#include <type_traits>

#include "HTTEngine/String/FixedString.h"

// モデルのノード（骨）の名前。FBX・Mixamo の「mixamorig:LeftHand」の形も入るように、127 バイトまでにする
using ModelNodeName = FixedString<128>;

// 親のモデルの骨（ノード）に付いて動く Component（カテゴリ：Animation）
// 例：手に持たせる剣・頭の上のマーク・武器の先の当たり（Collider）・頭に付けるカメラ
//
// 付け方（Unreal の Socket と同じ考え方）
//   ・モデル（Model Renderer）を持つ Entity の子にして、Bone に骨の名前を入れる
//   ・ワールド行列は「自分の Transform × 骨の行列 × 親のワールド行列」になる（EntityManager::UpdateTransforms が作る）
//     → Transform の位置・回転・大きさは「骨から見た値」（骨からのずれ）。0 なら骨の付け根にぴったり付く
//   ・アニメを進めた後にワールド行列を作るので、遅れずに付いてくる。子・孫も骨と一緒に動く
//   ・親に Animator が無い・止めているときは、モデルに入っている形の骨の位置。停止中は Animator の Preview Time のポーズ
//
// 骨は名前で持つ（アニメのクリップと同じ。ファイルの中で骨の並びが変わっても、同じ骨に付く）
// 骨がモデルに無い・すぐ上の親にモデルが無いときは、付けずにふつうの子として置く（Inspector に注意が出る）
// Script から：GetComponent<BoneAttachComponent>() の bone を書くと、そのフレームの UpdateTransforms から別の骨に付く

struct BoneAttachComponent {
	bool enabled = true;       // false の間は付けない（ふつうの子として、Transform のとおりに置く）
	ModelNodeName bone;        // 付ける骨（親のモデルのノード）の名前。空なら付けない
	bool useBoneScale = false; // 骨の大きさも掛けるか（false なら位置と回転だけ。骨に 0.01 倍などが入っているモデルでも、付けた物の大きさが変わらない）

	// --- 結果（BoneAttachSystem が書く。保存しない）---
	uint32_t modelHandle = 0;        // 骨を探したモデル（すぐ上の親の Model Renderer のモデル。無ければ 0）。Inspector の骨の候補にも使う
	uint32_t nodeIndex = UINT32_MAX; // 見つけた骨の番号（無ければ UINT32_MAX＝ModelManager::kInvalidNode）
};

static_assert(std::is_trivially_copyable_v<BoneAttachComponent>);
```

### C-2 `Systems/Animation/BoneAttachSystem.h`（新しい）

```cpp
#pragma once
#include "HTTEngine/Components/Animation/BoneAttachComponent.h"

/// <summary>
/// Bone Attach（親のモデルの骨に付いて動く）を受け持つ
/// <para>骨の行列は、EntityManager::UpdateTransforms がワールド行列を作るたびに、ここに聞きに来る（付け先。AddAttachProvider）。
/// アニメを進めた後の UpdateTransforms から効くので、骨より遅れない</para>
/// </summary>
class BoneAttachSystem {
public:
	// 置き場所・保存・Inspector・付け先を登録する。EntityManager::Initialize の後に呼ぶ
	static void Initialize();
	static void Release();

	/// <summary>
	/// 毎フレーム1回、EntityManager::UpdateTransforms の前に呼ぶ（停止中も）
	/// <para>骨の名前から番号を引き直して、結果（Inspector の候補・注意）を書く。
	/// 骨の行列はここでは読まない（UpdateTransforms が呼ぶたびに、今のポーズから読む）</para>
	/// </summary>
	static void Update();
};
```

### C-3 `Systems/Animation/BoneAttachSystem.cpp`（新しい）

```cpp
#include "BoneAttachSystem.h"

#include <format>
#include <memory>
#include <string>
#include <vector>

#include "HTTEngine/Components/Rendering3D/ModelRendererComponent.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/Editor/Inspector/ComponentEditor.h"
#include "HTTEngine/Graphics/Model/ModelManager.h"
#include "HTTEngine/Systems/Animation/AnimationSystem.h"

namespace {
static_assert(ModelManager::kInvalidNode == UINT32_MAX, "BoneAttachComponent::nodeIndex の「無い」と同じ値にする");
constexpr float kMinAxisLength = 1.0e-6f; // 骨の軸の長さがこれより短ければ、大きさを外さない（大きさ 0 の骨。割ると数でなくなる）

// ModelManager::GetModelAsset は、番号が見つからないとログに警告を出す（毎フレーム呼ぶと、ログが埋まる）
// なので、モデルが未選択（0）のときは呼ばずに nullptr にする
const ModelManager::ModelAsset* FindModel(uint32_t modelHandle) { return (modelHandle != 0) ? ModelManager::GetModelAsset(modelHandle) : nullptr; }

// Bone Attach が1つでもあるか（Update で数える）
// UpdateTransforms は全部の Entity について付け先を聞きに来るので、1つも無いフレームは何も探さずに返す
bool hasAnyAttach = false;

//=============================================================================
// 骨を探す
//=============================================================================
// ===== すぐ上の親のモデル（Model Renderer のモデル。無ければ 0）=====
uint32_t ParentModelOf(Handle<Entity> entity) {
	const Entity* owner = EntityManager::Get(entity);
	const ModelRendererComponent* render = (owner != nullptr) ? EntityManager::Get<ModelRendererComponent>(owner->parent) : nullptr;
	if (render == nullptr || FindModel(render->modelHandle) == nullptr) {
		return 0;
	}
	return render->modelHandle;
}

// ===== 骨の名前から番号を引いて、結果に書く =====
void Resolve(BoneAttachComponent& attach, uint32_t modelHandle) {
	attach.modelHandle = modelHandle;
	attach.nodeIndex = ModelManager::kInvalidNode;
	const ModelManager::ModelAsset* asset = FindModel(modelHandle);
	if (asset != nullptr && !attach.bone.Empty()) {
		attach.nodeIndex = ModelManager::FindNodeIndex(*asset, attach.bone.ToString());
	}
}

// ===== 行列から大きさを外す（回転と位置だけ残す）=====
// 行ベクトルの行列なので、1〜3行目が骨の X・Y・Z の軸。軸の長さが大きさなので、長さ 1 にそろえる（4行目の位置はそのまま）
Matrix4x4 RemoveScale(Matrix4x4 matrix) {
	for (int row = 0; row < 3; ++row) {
		const float length = Length(Vector3{matrix.m[row][0], matrix.m[row][1], matrix.m[row][2]});
		if (length < kMinAxisLength) {
			continue;
		}
		for (int column = 0; column < 3; ++column) {
			matrix.m[row][column] /= length;
		}
	}
	return matrix;
}

//=============================================================================
// 付け先（EntityManager の UpdateTransforms・CalcWorldMatrix・GetParentSpace から、Entity ごとに呼ばれる）
//=============================================================================
// 骨に付いていれば、骨の行列（親のモデルの中での行列）を attach に入れて true
bool FindBoneMatrix(Handle<Entity> entity, Matrix4x4& attach) {
	if (!hasAnyAttach) {
		return false; // Bone Attach が1つも無いフレームは、何もしない（探す手間も掛けない）
	}
	BoneAttachComponent* component = EntityManager::Get<BoneAttachComponent>(entity);
	if (component == nullptr || !component->enabled) {
		return false;
	}
	// 親・親のモデルが替わった（このフレームに付け替えた）なら、その場で骨を引き直す
	const uint32_t modelHandle = ParentModelOf(entity);
	if (modelHandle != component->modelHandle) {
		Resolve(*component, modelHandle);
	}
	const ModelManager::ModelAsset* asset = FindModel(modelHandle);
	if (asset == nullptr || component->nodeIndex >= asset->nodes.size()) {
		return false; // 親にモデルが無い・骨が無い：ふつうの子として置く
	}

	// 今のポーズの骨の行列（ModelRenderSystem が描くのと同じ行列。Animator が無い・まだ作っていなければ、モデルに入っている形）
	// 親にモデルがあったので、自分の Entity は居る
	const Handle<Entity> parent = EntityManager::Get(entity)->parent;
	const std::vector<Matrix4x4>* nodeMatrices = AnimationSystem::GetNodeMatrices(parent);
	const bool useAnimated = (nodeMatrices != nullptr && nodeMatrices->size() == asset->nodes.size());
	const Matrix4x4& bone = useAnimated ? (*nodeMatrices)[component->nodeIndex] : asset->nodes[component->nodeIndex].worldMatrix;
	attach = component->useBoneScale ? bone : RemoveScale(bone);
	return true;
}

//=============================================================================
// 見せ方（Inspector・保存）
//=============================================================================
// ===== 今の状態の文字（Inspector の灰色の説明）=====
std::string MakeStatusText(const BoneAttachComponent& attach) {
	if (attach.modelHandle == 0) {
		return "注意：すぐ上の親に Model Renderer（モデル）がありません。モデルを持つ Entity の子にすると、骨に付けられます";
	}
	if (attach.bone.Empty()) {
		return "Bone を選ぶと、その骨に付いて動きます";
	}
	if (attach.nodeIndex == ModelManager::kInvalidNode) {
		return std::format("注意：「{}」という骨（ノード）が親のモデルにありません。ふつうの子として置いています", attach.bone.View());
	}
	if (!attach.enabled) {
		return "今：付けていない（Enabled がオフ）";
	}
	return std::format("今：{} に付いている", attach.bone.View());
}

void DescribeBoneAttach(ComponentUI& ui, BoneAttachComponent& value) {
	ui.Field("Enabled###enabled", value.enabled, Tip("false の間は付けない（ふつうの子として、Transform のとおりに置く）"));
	// --- 骨：名前で持つ・名前で保存する（候補は親のモデルのノード）---
	{
		const NodeSourceScope nodeSource(ui, value.modelHandle);
		ui.NodeField("Bone###bone", value.bone, Tip("付ける骨（親のモデルのノード）の名前。名前で持つので、モデルの中で骨の並びが変わっても同じ骨に付く"));
	}
	ui.Field("Use Bone Scale###useBoneScale", value.useBoneScale, Tip("骨の大きさも掛けるか。オフなら位置と回転だけ（骨に 0.01 倍などが入っているモデルでも、付けた物の大きさが変わらない）"));
	// --- 結果（飾り。保存しない）---
	ui.Label(MakeStatusText(value).c_str());
	ui.Label("Transform の位置・回転・大きさは、骨から見た値（骨からのずれ）");
}
} // namespace


//=============================================================================
// 初期化 / 解放
//=============================================================================
void BoneAttachSystem::Initialize() {
	// 置き場所・保存・Inspector を登録する。見せ方は DescribeBoneAttach 1つで、保存と Inspector の両方に使う
	EntityManager::RegisterComponent<BoneAttachComponent>();
	ComponentSerializer::Register<BoneAttachComponent>("Bone Attach", &DescribeBoneAttach);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<BoneAttachComponent>>("Bone Attach", "Animation", &DescribeBoneAttach, "親のモデルの骨に付いて動く（手に持たせる剣・頭の上のマーク・武器の先の当たり）"));
	// ワールド行列を作るたびに、骨の行列を聞いてもらう
	EntityManager::AddAttachProvider(&FindBoneMatrix);
}

void BoneAttachSystem::Release() { hasAnyAttach = false; }


//=============================================================================
// 更新
//=============================================================================
void BoneAttachSystem::Update() {
	hasAnyAttach = false;
	EntityManager::ForEach<BoneAttachComponent>([](Handle<Entity> entity, BoneAttachComponent& attach) {
		// 毎フレーム引き直す（Inspector・Script で骨の名前を変えた・親のモデルを替えた、をすぐ映す）
		Resolve(attach, ParentModelOf(entity));
		hasAnyAttach = true;
	});
}
```

- `hasAnyAttach` は「骨が見つかった物があるか」ではなく「Bone Attach があるか」。見つかっていない物でも、Hierarchy でモデルの下へ動かしたフレームに `FindBoneMatrix` がその場で引き直せるように
- Bone Attach を足したばかりのフレームは、フレームの頭の `UpdateTransforms` ではまだ付かない（`hasAnyAttach` が前のフレームの値）。そのフレームの `EngineSystems::Update` の `UpdateTransforms` からは付くので、描く物はずれない

## パートD 組み込む

### D-1 `Systems/EngineSystems.cpp`

**(1)** include（`// Animation` の所）。

```cpp
// Animation
#include "HTTEngine/Systems/Animation/AnimationSystem.h"
#include "HTTEngine/Systems/Animation/BoneAttachSystem.h"
#include "HTTEngine/Systems/Animation/TimelineSystem.h"
```

**(2)** Initialize（`AnimationSystem::Initialize();` の下）。

```cpp
	AnimationSystem::Initialize();        // Animator
	BoneAttachSystem::Initialize();       // Bone Attach（親のモデルの骨に付いて動く）
```

**(3)** Release（`AnimationSystem::Release();` の上。骨の行列は AnimationSystem から読むので、先に止める）。

```cpp
	BoneAttachSystem::Release();
	AnimationSystem::Release(); // AnimationManager::Release より前にする（AnimationPlayer が中身を見ているので）
```

**(4)** Update（`TimelineSystem::Update` の下、`UpdateTransforms` の上）。

```cpp
	TimelineSystem::Update(isGameRunning);                          // Timeline（Script とアニメーションの後。書いた値を、このフレームのワールド行列・描画に使う。時間は Component ごとに選ぶ）
	BoneAttachSystem::Update();                                     // 骨に付ける（Bone Attach）。骨の名前を引き直す（骨の行列は、すぐ下の UpdateTransforms がこのフレームのポーズから読む）
	EntityManager::UpdateTransforms();      // ワールド行列（親→子）
```

### D-2 `HTTEngine.vcxproj`・`HTTEngine.vcxproj.filters`

`HTTEngine.vcxproj`：`AnimationSystem.cpp` の下と、`AnimatorComponent.h`・`AnimationSystem.h` の下に足す。

```xml
    <ClCompile Include="HTTEngine\Systems\Animation\BoneAttachSystem.cpp" />
```

```xml
    <ClInclude Include="HTTEngine\Components\Animation\BoneAttachComponent.h" />
```

```xml
    <ClInclude Include="HTTEngine\Systems\Animation\BoneAttachSystem.h" />
```

`HTTEngine.vcxproj.filters`：同じく、それぞれの下に足す。

```xml
    <ClCompile Include="HTTEngine\Systems\Animation\BoneAttachSystem.cpp">
      <Filter>HTTEngine\Systems\Animation</Filter>
    </ClCompile>
```

```xml
    <ClInclude Include="HTTEngine\Components\Animation\BoneAttachComponent.h">
      <Filter>HTTEngine\Components\Animation</Filter>
    </ClInclude>
```

```xml
    <ClInclude Include="HTTEngine\Systems\Animation\BoneAttachSystem.h">
      <Filter>HTTEngine\Systems\Animation</Filter>
    </ClInclude>
```

ここでビルドすると、Add Component → Animation に Bone Attach が出て、付く。

## パートE Sandbox と Reference

### E-1 `Sandbox/Resources/scenes/BoneAttachTest.scene.json`（新しい）

歩く人（Mixamo の walk.gltf）に5つ、曲がる棒（AnimationBlendTest.glb）に1つ付ける。

| Entity | 親 | Bone | 見ること |
|---|---|---|---|
| Sword (RightHand) | Walker | `mixamorig:RightHand` | 赤い細い箱が、右手と一緒に振れる（遅れない） |
| Head Marker (HeadTop_End) | Walker | `mixamorig:HeadTop_End`（頭のてっぺんの骨） | 黄色い球が、頭の上で頭と一緒に揺れる（`mixamorig:Head` は首の付け根にあるので、0.35m 上でも大きな頭の中に埋まる） |
| Hand Cube (Use Bone Scale) | Walker | `mixamorig:LeftHand`（Use Bone Scale オン） | 大きさ 5 の箱が、骨の 0.01 倍で 5cm の小さな箱になる |
| Missing Bone | Walker | `NotExist` | 付かずに、Walker の 2.2m 上で止まったまま。Inspector で Bone が赤・注意が出る |
| Tip Ball (Tip) | Bender | `Tip` | 青い球が、曲がる棒の先（Tip から 1.15m 先）に付いて回る。Tip は棒の真ん中の曲がる所にあるので、ずらさないと棒の中に埋まる |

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
					"translation": [0.0, 1.3, -5.0],
					"rotation": [5.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Camera": {
					"fovY": 50.0,
					"nearZ": 0.1,
					"farZ": 1000.0,
					"priority": 0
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
					"translation": [0.0, 3.0, 0.0],
					"rotation": [50.0, -30.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Directional Light": {
					"color": [1.0, 1.0, 1.0],
					"intensity": 1.0,
					"showIcon": true,
					"showRange": true
				}
			}
		},
		{
			"id": 3,
			"name": "Walker",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-1.0, 0.0, 0.0],
					"rotation": [0.0, 180.0, 0.0],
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
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 4,
			"name": "Sword (RightHand)",
			"parent": 3,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.3, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [0.04, 0.6, 0.04]
				},
				"Bone Attach": {
					"enabled": true,
					"bone": "mixamorig:RightHand",
					"useBoneScale": false
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.9, 0.2, 0.2, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 5,
			"name": "Head Marker (HeadTop_End)",
			"parent": 3,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.15, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [0.12, 0.12, 0.12]
				},
				"Bone Attach": {
					"enabled": true,
					"bone": "mixamorig:HeadTop_End",
					"useBoneScale": false
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Sphere",
					"color": [1.0, 0.85, 0.2, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 6,
			"name": "Hand Cube (Use Bone Scale)",
			"parent": 3,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [5.0, 5.0, 5.0]
				},
				"Bone Attach": {
					"enabled": true,
					"bone": "mixamorig:LeftHand",
					"useBoneScale": true
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Box",
					"color": [0.2, 0.8, 0.3, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 7,
			"name": "Missing Bone",
			"parent": 3,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 2.2, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [0.1, 0.1, 0.1]
				},
				"Bone Attach": {
					"enabled": true,
					"bone": "NotExist",
					"useBoneScale": false
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Sphere",
					"color": [0.6, 0.6, 0.6, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 8,
			"name": "Bender",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [1.5, 0.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Animator": {
					"enabled": true,
					"animation": "resources/Model/AnimationBlend/AnimationBlendTest.glb",
					"clip": "BendLeft",
					"speed": 1.0,
					"loop": true,
					"playOnStart": true,
					"blendTime": 0.0,
					"previewTime": 0.5
				},
				"Model Renderer": {
					"enabled": true,
					"model": "resources/Model/AnimationBlend/AnimationBlendTest.glb",
					"texture": "",
					"shadingType": "HalfLambert"
				}
			}
		},
		{
			"id": 9,
			"name": "Tip Ball (Tip)",
			"parent": 8,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 1.15, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [0.25, 0.25, 0.25]
				},
				"Bone Attach": {
					"enabled": true,
					"bone": "Tip",
					"useBoneScale": false
				},
				"Primitive Renderer": {
					"enabled": true,
					"shape": "Sphere",
					"color": [0.2, 0.45, 0.95, 1.0],
					"shadingType": "HalfLambert"
				}
			}
		}
	]
}
```

- Mixamo の手の骨は、Y 軸が指の方を向いている。剣（Sword）は Y に長い箱を Y に 0.3 ずらしたので、手首から指の先の方へ伸びる。持ち方の角度は、写した後に Inspector・ギズモで合わせてよい（値はシーンに保存する）
- 骨の向き・位置が思ったのと違うときは、View → Skeletons で骨を出して見比べる

### E-2 `Docs/Reference/23-Animation.md`

一番下（Timeline の行の上）に足す。

````markdown
## 骨に付ける（Bone Attach）

**Add Component → Animation → Bone Attach**（`BoneAttachComponent`）。モデル（Model Renderer）を持つ Entity の**子**に付けると、親のモデルの骨（ノード）に付いて動く。手に持たせる剣・頭の上のマーク・武器の先の当たり（子に Collider）・頭に付けるカメラに使う（Unreal の Socket と同じ考え方）。

| 項目 | 中身 |
|---|---|
| Enabled | オフなら付けない（ふつうの子として、Transform のとおりに置く） |
| Bone | 付ける骨の**名前**（127 バイトまで）。Inspector では親のモデルのノードが木の形で並ぶ（骨には「(骨)」）。骨でないノード（Blender で骨の子に置いた空のオブジェクト）も選べる |
| Use Bone Scale | 骨の大きさも掛けるか（既定オフ：位置と回転だけ。Mixamo のように骨に 0.01 倍が入っているモデルでも、付けた物の大きさが変わらない） |

- **Transform の位置・回転・大きさは「骨から見た値」**（骨からのずれ）。0 なら骨の付け根にぴったり付く。ギズモで動かすと、骨から見た値として入る
- アニメを進めた後にワールド行列を作るので、骨より遅れない。子・孫も骨と一緒に動く。停止中は Animator の Preview Time のポーズに付く
- 骨が無い・すぐ上の親にモデルが無いときは、付けずにふつうの子として置く（Inspector に注意が出る）。祖先のモデルはたどらない
- Script・SYSTEM が読むワールド行列は、ほかの物と同じく前のフレームのポーズ（[7章](07-Transform.md)の `worldMatrix` の注意）

```cpp
#include "HTTEngine/Components/Animation/BoneAttachComponent.h"

// 右手から左手へ持ち替える（そのフレームの UpdateTransforms から効く）
if (BoneAttachComponent* attach = EntityManager::Get<BoneAttachComponent>(sword)) {
	attach->bone = "mixamorig:LeftHand";
}
```

```cpp
// ✗ だめな例
void LateUpdate() override {
	// ✗ 骨の位置を Script で毎フレーム写す：Script はアニメを進める前に回るので、1フレーム遅れて付いてくる
	//   → 剣をモデルの子にして Bone Attach を付ける
	EntityManager::Get<TransformComponent>(sword)->translation = handWorldPosition;
}
```
````

### E-3 `Docs/Reference/07-Transform.md`・`Docs/Reference.md`

`07-Transform.md`：表の下の「ワールド座標で動かす」の行の下に足す。

```markdown
- **骨に付けた子**（Bone Attach。[23章](23-Animation.md)）は、ワールド行列が「Transform × 骨の行列 × 親のワールド」になり、Transform は骨から見た値になる。ワールドの値を Transform に直すとき（`TranslateWorld`・`SetWorldRotation`・`SetParentKeepWorld`・ギズモ）は、骨の分も入れて直す。直すのに使う行列は `EntityManager::GetParentSpace(entity)`（付け先 × 親のワールド。ふつうの子なら親のワールド行列そのもの）
```

`Docs/Reference.md`：「アニメーションを流す」の行の下に足す。

```markdown
| **骨に付ける（Bone Attach。手に剣を持たせる・骨に当たりを付ける）** | [23 アニメーション](Reference/23-Animation.md) |
```

### E-4 確かめること

ビルド：Debug・Development・Release の3つで、エラーと自分のファイルの警告が 0。

Sandbox で BoneAttachTest を開いて：

1. **停止中**：Walker の Animator の Preview Time をつまむと、剣・頭の球・緑の箱がポーズと一緒に動く
2. **Play**：剣が右手から遅れずに振れる（歩きの速い所で、手と箱の付け根が離れない）。頭の球も揺れる。Bender の棒の先に青い球が付いて回る
3. **Use Bone Scale**：緑の箱が 5cm くらい（大きさ 5 × 0.01）。Inspector でオフにすると、5m の大きな箱になる（確かめたらオンに戻す）
4. **Missing Bone**：Inspector の Bone が赤い「(無い) NotExist」、下に注意。球は Walker の上で止まったまま（歩くと Walker と一緒に動くが、骨には付かない）
5. **Bone を選ぶ**：Sword の Bone を開くと、Walker のノードが木の形で並び、骨に「(骨)」が付く。`mixamorig:LeftHand` を選ぶと、すぐ左手に移る
6. **ギズモ**：停止中に Sword を選んでギズモで動かす・回すと、手から見た向きで動く（手が傾いていても、矢印のとおりに動く）。Ctrl+Z で戻る
7. **Hierarchy**：Sword を Walker の外（一番上）へドラッグすると、その場に残る（骨から外れる）。Walker の下へ戻すと、その場のまま手から見た値に直り、次に動いても手に付いたまま
8. **保存**：Ctrl+S で保存して開き直すと、Bone・Use Bone Scale が残る。シーンファイルに `modelHandle`・`nodeIndex` が書かれていない
9. **ほかのシーン**：ToonShadingTest・CameraOrbitTest（`SetWorldRotation`）・物理のあるシーン（`TranslateWorld`）が今までどおり動く（付け先の無い物は、前と同じ計算）

## 2章 次の候補

- 骨のギズモ（View → Skeletons）の球をクリックして、Bone を選ぶ
- 位置だけ・回転だけ付ける（Unreal の Attachment Rules。足元の影・向きを変えない名札など）
- 付ける・外すを Timeline・攻撃の部品から（剣を抜く・しまうの演出で、背中の骨と手の骨を持ち替える）
- 骨の一覧に検索欄（Mixamo は 60 本を超える）
