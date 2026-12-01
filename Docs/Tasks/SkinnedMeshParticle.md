参考：
- Unreal の Niagara の Skeletal Mesh Location（表面・骨から粒を出すモジュール。Sampling Mode：Surface・Skeleton の Bones / Sockets）：https://dev.epicgames.com/documentation/en-us/unreal-engine/skeletal-mesh-location-module-in-niagara-for-unreal-engine
- Unity の Particle System の Shape Module（Skinned Mesh Renderer の形。Vertex・Edge・Triangle から出す）：https://docs.unity3d.com/Manual/PartSysShapeModule.html
- 三角形の中から一様に1点を選ぶ式（平方根を取る理由）：Osada ほか「Shape Distributions」（2002）の 4.2 節。式は 1.4
- `std::upper_bound`（小さい順に並んだ範囲から「値より大きい最初の要素」を二分探索で探す）：https://cpprefjp.github.io/reference/algorithm/upper_bound.html
- `std::unordered_map::insert_or_assign`（無ければ足す・あれば上書き）：https://cpprefjp.github.io/reference/unordered_map/unordered_map/insert_or_assign.html
- 前の md：なし（Particle System の手順書は消した。`git show bb99f61:Docs/Tasks/ParticleSystem.md`）
- この作業のきっかけ：TD2_2（feature/PlayerParticle）で、ダッシュの無敵の間と、幻影が出る・消えるときに、体の形に沿って粒を出したい

# パーティクルを、骨で動くモデルの表面・骨から出す（Shape：Skinned Mesh）

Particle System の **Shape** に **Skinned Mesh** を足す。アニメで動いているモデルの「今のポーズ」の表面（か骨の線）から粒を出す。Unreal の Niagara の Skeletal Mesh Location と同じ使い方。

- **パートA Component**（`ParticleSystemComponent.h`）：`ParticleShape::SkinnedMesh`、enum `ParticleMeshSource`（Surface・Bone）、`meshSource`・`surfaceOffset` を足す
- **パートB RandomEngine・ParticleSpawn**（`RandomEngine.h`・`.cpp`・`ParticleSpawn.cpp`）：長さ1のランダムな向きを `RandomEngine::GetDirection` に移す。switch に Skinned Mesh を足す
- **パートC SkinnedMeshSampler**（`Systems/Effects/SkinnedMeshSampler.h`・`.cpp`。新しく作る）：表面・骨から1点を選ぶ
- **パートD ParticleSystem**（`ParticleSystem.cpp`）：粒を出すときに Skinned Mesh を使う。Inspector に項目を出す
- **パートE vcxproj**：C の2つのファイルを `HTTEngine.vcxproj`・`.filters` に足す
- **パートF `Docs/Reference.md`（15章）**：Shape の表に Skinned Mesh を書く
- **パートG TD2_2 で使う**：ダッシュの無敵・幻影が出る・消える

**A → B → C → D → E の順に写す。** A を写すと、B を写すまでは switch に Skinned Mesh の case が無い。それでも警告 C4062 は既定で出ないので、ビルドは通る。C は A・B を、D は C を使う。

2026-11-27 に HTTEngine のリポジトリ（`repos/HTTEngine`）の `develop` に直接入れた（まだコミットしていない）。TD2_2 で使うのは（パートG）、エンジンを上げた後。

## 0章 全体の形

### 0.1 何が困っていたか

1. **体の形に沿って粒を出せない**：今の Shape は Point・Sphere・Circle・Cone・Box だけ。キャラの体に Sphere を重ねても、腕・足・頭の形にならない
2. **アニメに付いていかない**：箱や球を骨の位置に置いても、ポーズに合わせて形は変わらない。走っている腕の上から光が出る、といった表現ができない
3. **ゲームで埋めると、決まりを破る**：Script で放出用 Entity の `worldMatrix` を書き換えてから `Emit` すれば、見た目は作れる（`Emit` はその場でワールド行列を読むので）。でもこれは、エンジンが毎フレーム計算する値をゲームが書き換える回避策。Unity・Unreal でもエンジン側の形になっている物なので、エンジンに足す

### 0.2 作る物・直す物

| パート | ファイル | すること |
|---|---|---|
| A | `Components/Effects/ParticleSystemComponent.h` | `ParticleShape::SkinnedMesh`、enum `ParticleMeshSource`、`meshSource`・`surfaceOffset` |
| B | `Math/RandomEngine.h`・`.cpp`・`Systems/Effects/ParticleSpawn.cpp` | `RandomDirection` を `RandomEngine::GetDirection` に移す。`Sample`・`PushShapeGizmo` の switch に Skinned Mesh |
| C | `Systems/Effects/SkinnedMeshSampler.h`・`.cpp`（新しい） | モデルを探す・面積の表・3頂点だけ曲げる・表面 / 骨の1点を選ぶ |
| D | `Systems/Effects/ParticleSystem.cpp` | `EmitParticles` で Skinned Mesh の点を使う・見つからなければ1回だけ警告・Inspector の項目・`Release` で表を捨てる |
| E | `HTTEngine.vcxproj`・`HTTEngine.vcxproj.filters` | C の2つ |
| F | `Docs/Reference/15-ParticleTrail.md` | Shape の表・注意 |
| G | TD2_2 の `Player.prefab`・`PlayerIllusion.prefab`・Script | 放出用の子を置き、無敵の間・幻影が出る・消えるときに流す |

### 0.3 使い方

1. 粒を出したい **モデル（Model Renderer）の Entity の子**に、Particle System の Entity を作る（自分に Model Renderer があれば自分でもよい）
2. **Shape** を **Skinned Mesh** にする
3. **Mesh Source** を選ぶ

| Mesh Source | 出る場所 | 飛ぶ向き | 向いている物 |
|---|---|---|---|
| Surface（既定） | 骨で曲がるメッシュの表面（面積に比例して均等に） | 面の外向き（法線） | シルエットが光る・体が崩れて散る・体へ集まって現れる |
| Bone | 「骨」と「その親の骨」を結ぶ線の上 | 骨の線から離れる向き（線に垂直） | 手足の線に沿った軽い光。三角形が多いモデルでも軽い |

4. **Surface Offset**（m）：表面（骨の線）から外へ、この距離だけ離した所に出す。0 なら表面ちょうど
5. **Converge** と合わせると、**離れた所から表面へ集まる**（集まる先が Entity の位置ではなく、その粒を選んだ表面の点になる）

- モデルは「自分 → 親 → 親の親 …」の順に探し、最初に見つかった **Enabled で、モデルを選んである Model Renderer** を使う
- ポーズは、そのモデルの Entity の **Animator** の今の形。Animator が無ければ、モデルに入っている形（バインドポーズ）
- 出せない（Model Renderer が見つからない・骨で曲がるメッシュが無い・Bone なのに親も骨の骨が無い）ときは、何も出さずに**ログに1回だけ警告**を出す。出せるようになったら、次に出せなくなったときにまた知らせる
- **Radius・Cone Angle・Box Size・From Surface は使わない**（形はモデルそのもの）。Show Gizmo を入れても線は出ない（骨は View → Skeletons で見える）
- **Space**：World（既定）なら、出た所に残る（残像・散る物）。Local なら、粒の Entity と一緒に動く。ただし**ポーズには付いていかない**（腕を振っても、出た粒は腕に付いてこない。1.8）
- 停止中の **▶ Preview** でも出る（Animator の Preview Time のポーズから）

```cpp
// ゲームから使うのは、前からの Play・Stop・Emit だけ（新しい関数は無い）
GameObject aura = model.FindChild("DashAura"); // Shape が Skinned Mesh の子
ParticleSystem::Play(aura.handle);   // 無敵が始まった
ParticleSystem::Stop(aura.handle);   // 無敵が終わった（出ている粒は寿命まで残る）
ParticleSystem::Emit(aura.handle, 40); // 今のポーズの表面から、40 個まとめて
```

### 0.4 決めたこと（2026-11-26）

| 項目 | 決まり | 理由 |
|---|---|---|
| どこに足すか | Particle System の **Shape の1つ**（新しい Component にしない） | 粒の動き・色・大きさ・Stop Action は全部今のまま使いたい。違うのは「出る場所と向き」だけで、それは Shape が受け持つ物。Unity も Shape の1つ（Skinned Mesh Renderer） |
| モデルの探し方 | 自分 → 親の順に、最初の Model Renderer | Component に Entity の参照（Handle）を持たせると、保存・Prefab・コピーで参照を直す仕組みが要る。「モデルの子に置く」と決めれば、何も持たずに済む。Prefab を何個置いても、それぞれの体から出る |
| 体を曲げる所 | 選んだ三角形の **3頂点だけを CPU で曲げる** | GPU の Skinning.CS は全部の頂点を曲げるが、結果は GPU の中にある。読み戻すと、GPU が終わるまで待つか1フレーム以上遅れる。粒に要るのは選んだ数 × 3 頂点だけなので、CPU で同じ式を計算した方が速くて今のポーズに合う（1.1） |
| 三角形の選び方 | **面積に比例**（累積の表＋二分探索） | 三角形を同じ確率で選ぶと、細かい所（顔・手）に粒が集まり、大きな面（胴・マント）がまばらになる（1.3） |
| 面積の表 | モデルごとに、初めて使ったときに1回だけ作る（**バインドポーズの面積**） | 毎回作ると、三角形の数だけ計算が要る。ポーズで面積は少し変わるが、見た目では分からない |
| 出すメッシュ | **骨で曲がるメッシュ（isSkinned）だけ** | 骨で曲がらないメッシュ（手に持った武器など）は、ノードの行列で動く。計算が違うので今回は出さない（0.5） |
| Bone の向き | 骨の線に**垂直**なランダムの向き | 全部の向きにすると、腕の先へ飛ぶ粒が線からはみ出して、骨の形に見えない |
| Converge の集まる先 | Skinned Mesh では、その粒を選んだ**表面の点** | Entity の位置へ集めると、全部の粒が1点に吸い込まれる。体の形に集まる方が「現れる」に使える |
| Surface Offset | 項目を1つ足す（Radius を使い回さない） | Radius は「球の半径」で、意味が違う。Inspector の説明も別にした方が迷わない |
| ゲームの窓口 | 足さない（前からの Play・Stop・Emit） | 形を変えるのは Inspector だけ。ゲームのコードは今の Particle System と同じ |

### 0.5 今回やらないこと

- **骨で曲がらないメッシュ**（武器・アクセサリ）から出す。足すときは、`Node::meshIndices` からメッシュを持つノードを探し、そのノードの行列で頂点を動かす
- **骨を名前で選ぶ**（「右手だけ」「頭だけ」。Unreal の Filtered Bones・Sockets）。足すときは `FixedString` の骨の名前と `ModelManager::FindNodeIndex` を使い、その骨（と子孫）に重みがある三角形だけで表を作る
- **出た粒をポーズに付いていかせる**（腕に貼り付いて動く）。粒ごとに「どの三角形の、どの重心座標か」を覚えて、毎フレーム曲げ直す。粒の数 × 3 頂点を毎フレーム曲げるので、要るときに重さを測ってから
- **頂点の色・UV で出す量を変える**（Unreal の Vertex Color・Unity の Texture）
- モデルを読み直したとき（同じ番号で中身が変わった）：表は `ModelAsset` のアドレスが変わったら作り直す。同じアドレスのまま中身だけ変わったときは作り直さない（今のエンジンには読み直しが無い）

## 1章 解説

### 1.1 GPU のスキンと、CPU で3頂点だけ曲げる

スキンのあるメッシュは、描く前に Skinning.CS が**全部の頂点**を曲げ、結果を SkinCache の GPU のバッファに置く（23章）。粒を出す場所はこのバッファにあるが、CPU から読むには

- GPU が曲げ終わるのを待つ（フレームが止まる）か
- 読み戻し用のバッファに写して、1〜2フレーム後に読む（ポーズがずれる・仕組みが大きい）

のどちらかになる。

一方、Skinning.CS の計算は「頂点 × 骨の行列 × 重み を4本分足す」だけで、材料（頂点・骨と重み・行列パレット）は全部 CPU にも残っている。

| 材料 | CPU のどこ |
|---|---|
| 頂点（位置・法線） | `ModelManager::SubMesh::vertices` |
| 三角形（頂点の番号3つずつ） | `SubMesh::indices` |
| 頂点ごとの骨と重み | `SubMesh::influences`（`VertexInfluence`：重み4つ・骨の番号4つ） |
| 今のポーズ | `AnimationSystem::GetNodeMatrices(entity)` |
| 行列パレット | `ModelManager::MakeMatrixPalette`（GPU に渡す物と同じ） |

粒1つに要るのは、選んだ三角形の3頂点だけ。1回に 40 個出しても 120 頂点で、何千頂点を GPU で曲げるのと比べれば小さい。だから CPU で同じ式を計算する。

```
曲げた位置 ＝ Σ（k = 0〜3）  頂点の位置 × パレット[骨の番号 k].skeletonSpaceMatrix × 重み k
曲げた法線 ＝ Σ（k = 0〜3）  頂点の法線 × パレット[骨の番号 k].skeletonSpaceInverseTransposeMatrix × 重み k  → 長さ1に
```

`Skinning.CS.shader` の `main` とまったく同じ計算なので、描かれている体と粒の位置がずれない。

### 1.2 行列の掛ける順（行ベクトル）

エンジンの行列は**行ベクトル**（点を左に置いて `点 × 行列`）。だから「先にする方が左」。

```
パレット ＝ 逆バインド行列 × 今の骨の行列        （MakeMatrixPalette）
ワールドの点 ＝ 頂点 × パレット × モデルの Entity のワールド行列
```

- **逆バインド行列**：モデルを作ったときの形（バインドポーズ）の頂点を、骨から見た位置に戻す
- **今の骨の行列**：骨から見た位置を、今のポーズのモデルの空間に置き直す
- 骨で曲がるメッシュの頂点は、曲げた後「モデル全体の空間」にある（`SubMesh::isSkinned` のコメントのとおり、ノードの行列は掛けない）。だから最後に掛けるのは、**Model Renderer を持つ Entity のワールド行列**だけ

`AnimationSystem::DrawGizmos`（骨の線）も「ノードの行列 × Entity のワールド行列」で骨の位置を出している。Bone の骨の位置は、これと同じ式（1.6）。

### 1.3 三角形を面積に比例して選ぶ（累積の表＋二分探索）

三角形が4つ、面積が 1・3・2・4 だとする。面積を前から足していった表（**累積**）を作る。

| 三角形 | 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| 面積 | 1 | 3 | 2 | 4 |
| 累積（`cumulativeAreas`） | 1 | 4 | 6 | 10 |

0〜10 の乱数を1つ引いて、**その値を初めて超える累積**の三角形を選ぶ。

```
乱数 0.0〜1.0 → 0 番（幅 1）
乱数 1.0〜4.0 → 1 番（幅 3）
乱数 4.0〜6.0 → 2 番（幅 2）
乱数 6.0〜10  → 3 番（幅 4）
```

幅が面積なので、大きい三角形ほど当たりやすい。「初めて超える所」は `std::upper_bound`（二分探索）で探すので、三角形が1万あっても 14 回くらい比べるだけで済む。

- 三角形の面積 ＝ 2辺の外積の長さ ÷ 2（外積の長さは、2辺が作る平行四辺形の面積）
- 面積 0 の三角形（つぶれた物）は表に入れない（当たる幅が無いので、入れても選ばれないが、表が短くなる）
- 乱数がちょうど合計と同じだと `upper_bound` が表の外を指すので、最後の三角形に収める

### 1.4 三角形の中で均等に1点を選ぶ（重心座標と平方根）

三角形 A・B・C の中の点は、**重心座標**（A・B・C に掛ける重み。合計 1、どれも 0 以上）で書ける。

```
点 ＝ A × wA ＋ B × wB ＋ C × wC     （wA ＋ wB ＋ wC ＝ 1）
```

0〜1 の乱数 r1・r2 で、こう決める。

```
s  ＝ √r1
wA ＝ 1 − s
wB ＝ s × (1 − r2)
wC ＝ s × r2
```

**平方根を取る理由**：s は「A からどれだけ離れたか（A → 辺 BC）」の割合。A に近い所ほど幅が狭い（A の所は点、BC の所は辺の長さ）。幅は s に比例するので、面積は s² に比例する。r1 をそのまま使うと、狭い A の近くに同じ数の点が詰まって、A の角に寄って見える。√r1 にすると、s² ＝ r1 が均等になる（Sphere で `std::cbrt`、Circle で `std::sqrt` を使っているのと同じ考え。ParticleSpawn.cpp の `Sample` のコメント）。

位置と同じ重みで、3頂点の曲げた法線も混ぜる。混ぜると長さが 1 でなくなるので、最後に長さ1にする。法線がほとんど 0 になったとき（法線が逆を向いた頂点が混ざった）は、面の向き（2辺の外積）を使う。

### 1.5 Bone：骨の線の上の点と、線に垂直な向き

Bone は、「親も骨の骨」を1つ選んで、**親の骨の位置 → その骨の位置** の線の上に点を置く（腕なら肩 → 肘、肘 → 手首）。

```
骨の位置 ＝ (0, 0, 0) × 今の骨の行列（GetNodeMatrices。Animator が無ければ Node::worldMatrix）
点 ＝ Lerp(親の骨の位置, 骨の位置, 0〜1 の乱数)
```

向きは、ランダムな向き d から、骨の向き a（長さ1）の成分を引いて、線に垂直にする。

```
d' ＝ d − a × Dot(d, a)   → 長さ1に
```

Dot(d, a) は d のうち a の向きの長さ。それを引くと、a と直角な成分だけが残る。d がたまたま a とほぼ同じ向きだと d' がほぼ 0 になるので、そのときは d をそのまま使う。

- 根の骨（親が骨でない骨）は、線が作れないので選ばない
- 骨の長さで選ぶ確率は変えていない（短い指の骨と長い太ももの骨が同じ確率）。指の骨が多いモデルは手に粒が寄る。気になったら、Surface と同じ累積の表を骨の長さで作る

### 1.6 1フレームの中の順番（ポーズは今のフレームの物）

```
Script・SYSTEM（ゲーム。ParticleSystem::Emit を呼ぶと、その場で出る）
AnimationSystem::Update         今のフレームのポーズを作る
EntityManager::UpdateTransforms ワールド行列を作る
ParticleSystem::Update          Rate Over Time・Burst で出す（今のフレームのポーズ・位置）
EntityManager::FlushDestroy
描く（SkinCache が同じポーズで曲げる）
```

- **Play して Rate Over Time・Burst で出る分**は、`ParticleSystem::Update` の中で出るので、今のフレームのポーズと位置。描かれている体とぴったり合う
- **Script から `Emit` した分**は、Script の時点で出るので、**前のフレームのポーズと位置**。速く動いている体だと、1フレーム分後ろに出る。気になる所では `Emit` ではなく、Burst Count を決めて `Play` を使う（Play は「次の Update で出す」予約なので、今のフレームの形になる）

### 1.7 1回の Emit で用意する物（重さ）

`EmitParticles` が1回呼ばれるたびに（Update で毎フレーム・Script の Emit のたびに）、

1. モデルを探す（親をたどる。数段）
2. 行列パレットを作る（**骨の数 × 逆行列1回**。`MakeMatrixPalette`）
3. 粒ごとに：乱数・二分探索・3頂点を曲げる（Surface）か、骨2つの位置（Bone）

2 が一番重いので、**粒ごとではなく1回の呼び出しで1回**にする（`Context` に入れて、粒の間は使い回す）。出す数が 0 のフレーム（Rate Over Time の端数がまだ 1 に届かない）は、何も用意せずに帰る。

パレットの配列は呼ぶたびに作り直さず、SkinnedMeshSampler.cpp の中の1つを使い回す（`resize` は前より大きいときだけメモリを取る）。粒を出すのはメインのスレッドだけなので、1つで足りる。

### 1.8 World と Local・ポーズに付いていかない理由

| Space | 粒の座標 | Skinned Mesh の点 |
|---|---|---|
| World | ワールド | Sample が返したワールドの点をそのまま |
| Local | 粒の Entity から見た座標 | ワールドの点に、粒の Entity のワールド行列の**逆行列**を掛けて戻す |

Local の粒は「粒の Entity」と一緒に動く。モデルの子に置いたなら、モデルの Entity が歩くとついていく。でも**ポーズ（骨）では動かない**ので、腕を振っても、腕から出た粒は腕に付いてこない（0.5 の「出た粒をポーズに付いていかせる」はやらない）。

ダッシュの残像・散る物は World、キャラにまとわりつく物は Local にすると、モデルの移動にはついてくる。

### 1.9 Converge と Surface Offset

今までの Converge は「出た所 → Entity の位置（`center`）」へ、寿命の終わりにちょうど着くように動かしている（ParticleSystem.cpp の `UpdateEmitter`）。Skinned Mesh では `center` に**選んだ表面の点**、出る所に**表面から法線の向きへ Surface Offset 離した点**を入れる。

```
表面の点 P、外向き n、Surface Offset d
出る所     ＝ P ＋ n × d
集まる先   ＝ P
```

だから Converge にすると、体の外側 d の所から、体の表面へ吸い込まれる（幻影が「集まって現れる」）。Converge でなければ、P ＋ n × d に出て、Speed で n の向きへ飛ぶ（Speed を負にすると、体の方へ動く）。

集まる先はワールドの点で、出た瞬間に決まる。集まっている途中で体が動くと、体の元の場所へ集まる（Space を Local にすれば、モデルの移動にはついていく）。

### 1.10 法線とスケール

法線は、曲げるときは逆転置行列（Skinning.CS と同じ）、モデルの空間からワールドへは `TransformNormal(法線, ワールド行列)` で写して、長さ1にする。Entity の Scale が「X だけ 2 倍」のように**軸ごとに違う**と、ワールドへ写すところで面に垂直からずれる。粒の飛ぶ向きなので見た目では分からない。気になるならここも逆転置行列にする。

## パートA `Components/Effects/ParticleSystemComponent.h`

### A-1 Shape に Skinned Mesh を足す

`ParticleShape` の最後に足す。EnumTips にも1行。

```cpp
enum class ParticleShape {
	Point,  // Entity の位置から、全部の向きへ
	Sphere, // 球の中（From Surface なら表面）から、外へ
	Circle, // XY の面の円の中（From Surface なら輪）から、外へ（横から見るゲームで、輪から飛び散る）
	Cone,   // XZ の面の円から、上（+Y）を中心に Cone Angle まで開いて
	Box,    // 箱の中（From Surface なら表面）から、外へ
	SkinnedMesh, // 自分か親の Model Renderer の、骨で曲がるモデルの今のポーズから（Mesh Source で表面・骨の線）
};

// 選択肢ごとの説明（Inspector で選択肢にマウスを乗せると出る。書き方は EnumTips.h）
constexpr auto EnumTips(ParticleShape) {
	using enum ParticleShape;
	return MakeEnumTips<ParticleShape>({
	    {Point, "Entity の位置から、全部の向きへ"},
	    {Sphere, "球の中（From Surface なら表面）から、外へ"},
	    {Circle, "XY の面の円の中（From Surface なら輪）から、外へ（横から見るゲームで、輪から飛び散る）"},
	    {Cone, "XZ の面の円から、上（+Y）を中心に Cone Angle まで開いて"},
	    {Box, "箱の中（From Surface なら表面）から、外へ"},
	    {SkinnedMesh, "自分か親の Model Renderer の、骨で曲がるモデルの今のポーズから（Mesh Source で表面・骨の線）。モデルの子に置く"},
	});
}
```

- 最後に足すのは、保存した JSON が番号ではなく**名前**（magic_enum）で入っていても、並びを変えないでおく方が読む人が迷わないため

### A-2 Mesh Source の enum

`ParticleShape` の EnumTips のすぐ下に足す。

```cpp
/// <summary>
/// Shape が Skinned Mesh のとき、モデルのどこから出すか（Unreal の Skeletal Mesh Location の Sampling Mode）
/// </summary>
enum class ParticleMeshSource {
	Surface, // 骨で曲がるメッシュの表面から、面の外向きへ（面積に比例して均等に）
	Bone,    // 骨と親の骨を結ぶ線の上から、線から離れる向きへ（三角形が多いモデルでも軽い）
};

// 選択肢ごとの説明（Inspector で選択肢にマウスを乗せると出る。書き方は EnumTips.h）
constexpr auto EnumTips(ParticleMeshSource) {
	using enum ParticleMeshSource;
	return MakeEnumTips<ParticleMeshSource>({
	    {Surface, "骨で曲がるメッシュの表面から、面の外向きへ（大きい面ほど多く出る）"},
	    {Bone, "骨と親の骨を結ぶ線の上から、線から離れる向きへ（手足の線に沿う。軽い）"},
	});
}
```

### A-3 項目を2つ足す

`ParticleSystemComponent` の「出る場所と向き（Shape）」の `fromSurface` の下に足す。

```cpp
	bool fromSurface = false;             // 形の表面（縁）から出す（円の輪から飛び散る）
	ParticleMeshSource meshSource = ParticleMeshSource::Surface; // Skinned Mesh のとき：表面から・骨の線から
	float surfaceOffset = 0.0f;           // Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。Converge なら、ここから表面へ集まる
	bool showGizmo = true;                // Scene ビューに、形を線で出す（エディタだけ。View メニューの Particle Shapes で全部まとめて消せる）
```

- 2つとも `enum`・`float` なので、`static_assert(std::is_trivially_copyable_v<ParticleSystemComponent>)` はそのまま通る
- 保存は D-4 の `ui.Field` で入る（Field に書いた物だけが保存される）。前に保存した Prefab・シーンにはキーが無いので、既定の値（Surface・0）になる

## パートB `Math/RandomEngine`・`Systems/Effects/ParticleSpawn.cpp`

### B-1 長さ1のランダムな向きを `RandomEngine::GetDirection` にする

C の SkinnedMeshSampler も「長さ1のランダムな向き」を使う。同じ関数を2つ書かないように（coding-style の「同じコードを増やさない」）、ParticleSpawn.cpp の無名 namespace にあった `RandomDirection` を、**`RandomEngine::GetDirection`** に移す。乱数で作る物なので、Particle の中ではなく RandomEngine に置く（`GetInsideUnitSphere` の隣）。

**RandomEngine.h**

```cpp
	/// 半径1の球の内部のランダムな点を返す
	static Vector3 GetInsideUnitSphere();

	// 長さ1のランダムな向き
	static Vector3 GetDirection();
```

**RandomEngine.cpp**

```cpp
//=============================================================================
// 長さ1のランダムな向き
//=============================================================================
// 球の中の点を長さ1に伸ばす（立方体の中の点を伸ばすと、角の向きが多くなるので球の中から）。真ん中に近すぎて向きが決まらない点は選び直す
Vector3 RandomEngine::GetDirection() {
	while (true) {
		const Vector3 point = RandomEngine::GetInsideUnitSphere();
		const float lengthSq = LengthSq(point);
		if (lengthSq > 1e-4f) {
			return point * (1.0f / std::sqrt(lengthSq));
		}
	}
}
```

**ParticleSpawn.cpp**：無名 namespace の `RandomDirection` を消し、呼んでいた所（`Sample` の Point・Sphere・Box と最後の `return`）を `RandomEngine::GetDirection()` に直す。定数 `kMinDirectionLengthSq` は Box の向きの判定で使っているので残す。

### B-2 `Sample` の switch

`case ParticleShape::Box: { … }` の後ろに足す。

```cpp
	case ParticleShape::SkinnedMesh:
		// モデルが要るので、ParticleSystem が SkinnedMeshSampler で選ぶ（ここには来ない）。来たら Point と同じにする
		break;
	}
	return {
	    {0.0f, 0.0f, 0.0f},
        RandomEngine::GetDirection()
    };
```

### B-3 `PushShapeGizmo` の switch

`case ParticleShape::Box: { … }` の後ろに足す。

```cpp
	case ParticleShape::SkinnedMesh:
		// 形はモデルそのものなので、線は描かない（骨は View → Skeletons で見える）
		break;
	}
```

- 「描かない」なら case を書かなくても同じ動きになる。それでも書くのは、shape の値を全部書いてあると、次に Shape を足した人が「ここも足す所」と気づけるため

## パートC `Systems/Effects/SkinnedMeshSampler.h`・`.cpp`（新しい）

### C-1 `SkinnedMeshSampler.h`

```cpp
#pragma once
#include <cstdint>
#include <vector>

#include "HTTEngine/Components/Effects/ParticleSystemComponent.h"
#include "HTTEngine/Core/Handle.h"
#include "HTTEngine/ECS/Entity.h"
#include "HTTEngine/Graphics/Model/ModelManager.h"
#include "HTTEngine/Math/Matrix4x4.h"
#include "HTTEngine/Math/Vector3.h"

/// <summary>
/// Particle System の Shape の Skinned Mesh。骨で曲がるモデルの今のポーズの、表面・骨の線から、粒が出る場所と向きを選ぶ
/// <para>GPU の Skinning.CS は全部の頂点を曲げるが、粒に要るのは選んだ三角形の3頂点だけ。その3つだけ CPU で同じ計算をする（GPU から読み戻さない）</para>
/// <para>三角形を面積で選ぶための表は、モデルごとに初めて使ったときに1回だけ作って持つ（Clear で捨てる）</para>
/// <para>使い方：EmitParticles 1回につき MakeContext を1回 → 粒の数だけ Sample</para>
/// </summary>
namespace SkinnedMeshSampler {
struct MeshTable; // モデル1つ分の、選ぶための表（中身は .cpp の中だけ）

/// <summary>
/// 選んだ1点（どちらもワールド座標）
/// </summary>
struct SamplePoint {
	Vector3 position; // 出る場所（表面の点・骨の線の上の点）
	Vector3 normal;   // 外への向き（長さ1。Surface は面の向き、Bone は骨の線から離れる向き）
};

/// <summary>
/// 1回の Emit の間だけ使う材料（MakeContext で作る。フレームをまたいで持たない＝中のポインタは、モデル・Animator が変わると使えなくなる）
/// </summary>
struct Context {
	const ModelManager::ModelAsset* asset = nullptr;          // 出す元のモデル
	const MeshTable* table = nullptr;                         // そのモデルの、選ぶための表
	const std::vector<Matrix4x4>* nodeMatrices = nullptr;     // 今のポーズ（AnimationSystem::GetNodeMatrices。nullptr ならモデルに入っている形）
	Matrix4x4 modelWorld = MakeIdentity4x4();                 // モデルを持つ Entity のワールド行列（モデルの空間 → ワールド）
	ParticleMeshSource source = ParticleMeshSource::Surface;  // 表面から・骨の線から
};

/// <summary>
/// 粒の Entity から親へたどってモデルを探し、今のポーズで選ぶ材料を作る
/// <para>Surface なら、行列パレット（骨の数だけ逆行列）もここで1回だけ作る。粒ごとに作らない</para>
/// </summary>
/// <param name="emitter">Particle System を持つ Entity（自分 → 親 → 親の親 … の順に、最初の Model Renderer を使う）</param>
/// <param name="source">表面から・骨の線から</param>
/// <param name="context">書き込む先</param>
/// <returns>出せるか（Model Renderer が無い・骨で曲がるメッシュが無い・Bone なのに親も骨の骨が無いなら false）</returns>
bool MakeContext(Handle<Entity> emitter, ParticleMeshSource source, Context& context);

// 1点選ぶ（MakeContext が true を返した context だけ渡す）
SamplePoint Sample(const Context& context);

// 持っている表を全部捨てる（ParticleSystem::Release から）
void Clear();
} // namespace SkinnedMeshSampler
```

- `MeshTable` を前方宣言にして中身を .cpp に置くのは、ParticleSystem.h のコメントと同じ理由（ヘッダを軽くする。表の作りを変えても、読む側を作り直さなくてよい）
- `Context` は呼び出しの中だけ。`nodeMatrices` は AnimationSystem の一覧の中を指しているので、Animator を足す・消すと場所が変わる（`GetPlayer` のコメントと同じ）

### C-2 `SkinnedMeshSampler.cpp`

```cpp
#include "SkinnedMeshSampler.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "HTTEngine/Components/Core/TransformComponent.h"
#include "HTTEngine/Components/Rendering3D/ModelRendererComponent.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/Graphics/Pipeline/ShaderConstants.h"
#include "HTTEngine/Graphics/Pipeline/VertexFormat.h"
#include "HTTEngine/Math/RandomEngine.h"
#include "HTTEngine/Systems/Animation/AnimationSystem.h"

namespace SkinnedMeshSampler {
/// <summary>
/// 三角形1つの場所
/// </summary>
struct TriangleRef {
	uint32_t meshIndex = 0;  // ModelAsset::meshes の番号
	uint32_t firstIndex = 0; // SubMesh::indices の何番目から3つが、この三角形の頂点の番号か
};

/// <summary>
/// モデル1つ分の、選ぶための表（初めて使ったときに1回だけ作る）
/// </summary>
struct MeshTable {
	const ModelManager::ModelAsset* asset = nullptr; // 作ったときのモデル（アドレスが変わったら作り直す）
	std::vector<TriangleRef> triangles;              // 骨で曲がるメッシュの三角形（面積 0 の物は入れない）
	std::vector<float> cumulativeAreas;              // triangles と同じ並び。その三角形までの面積の合計（小さい順。二分探索で面積に比例して選ぶ）
	std::vector<uint32_t> bones;                     // 親も骨の骨のノードの番号（Bone で、骨と親の骨を結ぶ線を選ぶ）
};
} // namespace SkinnedMeshSampler

namespace {
using SkinnedMeshSampler::MeshTable;
using SkinnedMeshSampler::SamplePoint;

constexpr uint32_t kMaxModelSearchDepth = 64; // モデルを探して親をたどる回数の上限（万一輪になっても止まるように。EntityManager と同じ数）
constexpr float kMinLengthSq = 1e-8f;         // これより短い向きは、向きが決まらないとみなす

std::unordered_map<uint32_t, MeshTable> tables; // モデルの番号（ModelRendererComponent::modelHandle）→ 表
std::vector<WellForGPU> palette;                // 行列パレット（MakeContext で作り、Sample で読む。配列のメモリを使い回す。出すのはメインのスレッドだけなので1つ）


//=============================================================================
// 小さな道具
//=============================================================================
// 頂点の位置（w は 1）の xyz だけ
Vector3 ToVector3(const Vector4& v) { return {v.x, v.y, v.z}; }

// 長さ1にする。短すぎて向きが決まらないときは fallback（それも短ければ、ランダムな向き）
Vector3 NormalizeOr(const Vector3& v, const Vector3& fallback) {
	if (LengthSq(v) > kMinLengthSq) {
		return Normalize(v);
	}
	if (LengthSq(fallback) > kMinLengthSq) {
		return Normalize(fallback);
	}
	return RandomEngine::GetDirection();
}

// ノードの、今のポーズのモデルの空間の位置（ノードの行列の原点。AnimationSystem::DrawGizmos と同じ）
Vector3 NodePosition(const SkinnedMeshSampler::Context& context, uint32_t nodeIndex) {
	const Matrix4x4& nodeMatrix = context.nodeMatrices ? (*context.nodeMatrices)[nodeIndex] : context.asset->nodes[nodeIndex].worldMatrix;
	return TransformPoint({0.0f, 0.0f, 0.0f}, nodeMatrix);
}


//=============================================================================
// 表を作る
//=============================================================================
// ===== モデル1つ分の表を作る（バインドポーズの面積で）=====
MeshTable BuildTable(const ModelManager::ModelAsset& asset) {
	MeshTable table;
	table.asset = &asset;
	// --- 骨で曲がるメッシュの三角形と、面積の累積 ---
	float totalArea = 0.0f;
	for (uint32_t meshIndex = 0; meshIndex < asset.meshes.size(); ++meshIndex) {
		const ModelManager::SubMesh& mesh = asset.meshes[meshIndex];
		// 骨で曲がらないメッシュ（手に持った物など）はノードの行列で動くので、計算が違う。今回は出さない
		// 骨と重みが頂点と同じ数だけ無いメッシュも、曲げられないので出さない
		if (!mesh.isSkinned || mesh.influences.size() != mesh.vertices.size()) {
			continue;
		}
		for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
			const Vector3 a = ToVector3(mesh.vertices[mesh.indices[i]].position);
			const Vector3 b = ToVector3(mesh.vertices[mesh.indices[i + 1]].position);
			const Vector3 c = ToVector3(mesh.vertices[mesh.indices[i + 2]].position);
			// 2辺の外積の長さ＝2辺が作る平行四辺形の面積。三角形はその半分
			const float area = Length(Cross(b - a, c - a)) * 0.5f;
			if (area <= 0.0f) {
				continue; // つぶれた三角形（当たる幅が無い）
			}
			totalArea += area;
			table.triangles.push_back({meshIndex, static_cast<uint32_t>(i)});
			table.cumulativeAreas.push_back(totalArea);
		}
	}
	// --- 親も骨の骨（根の骨は線が作れないので入れない）---
	for (uint32_t nodeIndex = 0; nodeIndex < asset.nodes.size(); ++nodeIndex) {
		const ModelManager::Node& node = asset.nodes[nodeIndex];
		if (node.isJoint && node.parent != ModelManager::kInvalidNode && asset.nodes[node.parent].isJoint) {
			table.bones.push_back(nodeIndex);
		}
	}
	return table;
}

// ===== 表を探し、無ければ作る =====
const MeshTable& FindOrMakeTable(uint32_t modelHandle, const ModelManager::ModelAsset& asset) {
	auto it = tables.find(modelHandle);
	// 無い・前と違うモデル（アドレスが変わった）なら作る
	// insert_or_assign：無ければ足す・あれば上書きする（返すのは「入れた所」と「足したか」の組）
	if (it == tables.end() || it->second.asset != &asset) {
		it = tables.insert_or_assign(modelHandle, BuildTable(asset)).first;
	}
	return it->second;
}

// ===== 粒の Entity から親へたどって、最初の Model Renderer の Entity を探す =====
Handle<Entity> FindModelOwner(Handle<Entity> emitter) {
	Handle<Entity> current = emitter;
	for (uint32_t i = 0; i < kMaxModelSearchDepth; ++i) {
		const ModelRendererComponent* render = EntityManager::Get<ModelRendererComponent>(current);
		if (render != nullptr && render->enabled && render->modelHandle != 0) {
			return current;
		}
		const Entity* entity = EntityManager::Get(current);
		if (entity == nullptr || !entity->parent.IsValid()) {
			return {}; // 根まで見たが無かった
		}
		current = entity->parent;
	}
	return {};
}


//=============================================================================
// 1点選ぶ
//=============================================================================
// ===== 1頂点だけ曲げる（Skinning.CS の main と同じ計算。結果はモデルの空間）=====
SamplePoint SkinVertex(const ModelManager::SubMesh& mesh, uint32_t vertexIndex) {
	const Vector3 position = ToVector3(mesh.vertices[vertexIndex].position);
	const Vector3& normal = mesh.vertices[vertexIndex].normal;
	const VertexInfluence& influence = mesh.influences[vertexIndex];
	SamplePoint result = {
	    {0.0f, 0.0f, 0.0f},
	    {0.0f, 0.0f, 0.0f}
    };
	// 骨4本それぞれで動かした位置・法線を、重みで混ぜる
	for (size_t k = 0; k < influence.weights.size(); ++k) {
		const float weight = influence.weights[k];
		if (weight <= 0.0f) {
			continue; // 使わない枠（CS は 0 を掛けているが、CPU では飛ばした方が速い）
		}
		const WellForGPU& well = palette[static_cast<size_t>(influence.jointIndices[k])];
		result.position += TransformPoint(position, well.skeletonSpaceMatrix) * weight;
		result.normal += TransformNormal(normal, well.skeletonSpaceInverseTransposeMatrix) * weight; // 法線は逆転置で（伸び縮みしても面に垂直なまま）
	}
	return result;
}

// ===== 表面から（Surface）=====
SamplePoint SampleSurface(const SkinnedMeshSampler::Context& context) {
	const MeshTable& table = *context.table;
	// --- 面積に比例して三角形を選ぶ ---
	// 0〜合計の乱数を引き、累積の表で「それより大きい最初の所」を探す。大きい三角形ほど幅が広いので当たりやすい
	// std::upper_bound：小さい順に並んだ範囲から「値より大きい最初の要素」を二分探索で探す（三角形が何万あっても速い）
	const float pick = RandomEngine::GetFloat(0.0f, table.cumulativeAreas.back());
	const auto found = std::upper_bound(table.cumulativeAreas.begin(), table.cumulativeAreas.end(), pick);
	// 乱数がちょうど合計だと表の外（end）を指すので、最後の三角形に収める
	const size_t triangleIndex = (std::min)(static_cast<size_t>(found - table.cumulativeAreas.begin()), table.triangles.size() - 1);
	const SkinnedMeshSampler::TriangleRef& triangle = table.triangles[triangleIndex];
	const ModelManager::SubMesh& mesh = context.asset->meshes[triangle.meshIndex];

	// --- 3頂点だけ、今のポーズに曲げる ---
	const SamplePoint a = SkinVertex(mesh, mesh.indices[triangle.firstIndex]);
	const SamplePoint b = SkinVertex(mesh, mesh.indices[triangle.firstIndex + 1]);
	const SamplePoint c = SkinVertex(mesh, mesh.indices[triangle.firstIndex + 2]);

	// --- 三角形の中で均等に1点（重心座標）---
	// A からの割合 s は、そのままだと A の角に寄る（A に近いほど幅が狭いのに、同じ数だけ選ばれる）。平方根で、面積に対して均等にする
	const float s = std::sqrt(RandomEngine::GetFloat(0.0f, 1.0f));
	const float r = RandomEngine::GetFloat(0.0f, 1.0f);
	const float weightA = 1.0f - s;
	const float weightB = s * (1.0f - r);
	const float weightC = s * r;
	const Vector3 position = a.position * weightA + b.position * weightB + c.position * weightC;
	// 法線も同じ重みで混ぜる。ほとんど 0 になったら（逆を向いた頂点が混ざった）、面の向き（2辺の外積）
	const Vector3 faceNormal = Cross(b.position - a.position, c.position - a.position);
	const Vector3 normal = NormalizeOr(a.normal * weightA + b.normal * weightB + c.normal * weightC, faceNormal);

	// --- モデルの空間 → ワールド ---
	return {TransformPoint(position, context.modelWorld), NormalizeOr(TransformNormal(normal, context.modelWorld), faceNormal)};
}

// ===== 骨の線から（Bone）=====
SamplePoint SampleBone(const SkinnedMeshSampler::Context& context) {
	const MeshTable& table = *context.table;
	// --- 骨を1つ選び、親の骨 → その骨の線の上に点を置く ---
	const uint32_t bone = table.bones[static_cast<size_t>(RandomEngine::GetInt(0, static_cast<int32_t>(table.bones.size()) - 1))];
	const Vector3 head = NodePosition(context, context.asset->nodes[bone].parent);
	const Vector3 tail = NodePosition(context, bone);
	const Vector3 position = Lerp(head, tail, RandomEngine::GetFloat(0.0f, 1.0f));

	// --- 向き：ランダムな向きから、骨の向きの成分を引いて、線に垂直にする ---
	Vector3 direction = RandomEngine::GetDirection();
	const Vector3 axis = tail - head;
	if (LengthSq(axis) > kMinLengthSq) {
		const Vector3 unitAxis = Normalize(axis);
		direction = NormalizeOr(direction - unitAxis * Dot(direction, unitAxis), direction); // 骨とほぼ同じ向きを引いたら、そのまま
	}

	// --- モデルの空間 → ワールド ---
	return {TransformPoint(position, context.modelWorld), NormalizeOr(TransformNormal(direction, context.modelWorld), direction)};
}
} // namespace


//=============================================================================
// 外から使う
//=============================================================================
// ===== 材料を作る =====
bool SkinnedMeshSampler::MakeContext(Handle<Entity> emitter, ParticleMeshSource source, Context& context) {
	// --- 早期リターン ---
	// モデルを持つ Entity を探す
	const Handle<Entity> owner = FindModelOwner(emitter);
	const ModelRendererComponent* render = EntityManager::Get<ModelRendererComponent>(owner);
	const TransformComponent* transform = EntityManager::Get<TransformComponent>(owner);
	if (render == nullptr || transform == nullptr) {
		return false;
	}
	const ModelManager::ModelAsset* asset = ModelManager::GetModelAsset(render->modelHandle);
	if (asset == nullptr) {
		return false;
	}
	// 表があるか（無ければ作る）。出す物が1つも無ければ出せない
	const MeshTable& table = FindOrMakeTable(render->modelHandle, *asset);
	const bool isSurface = (source == ParticleMeshSource::Surface);
	if (isSurface ? table.triangles.empty() : table.bones.empty()) {
		return false;
	}

	// --- 今のポーズ ---
	// Animator が無い・違うモデルのアニメ（ノードの数が違う）なら、モデルに入っている形
	const std::vector<Matrix4x4>* nodeMatrices = AnimationSystem::GetNodeMatrices(owner);
	if (nodeMatrices != nullptr && nodeMatrices->size() != asset->nodes.size()) {
		nodeMatrices = nullptr;
	}

	// --- 書き込む ---
	context.asset = asset;
	context.table = &table;
	context.nodeMatrices = nodeMatrices;
	context.modelWorld = transform->worldMatrix;
	context.source = source;
	// 行列パレットは表面だけが使う（骨の数だけ逆行列。粒ごとではなく、ここで1回）
	if (isSurface) {
		ModelManager::MakeMatrixPalette(*asset, nodeMatrices, palette);
	}
	return true;
}

// ===== 1点選ぶ =====
SkinnedMeshSampler::SamplePoint SkinnedMeshSampler::Sample(const Context& context) {
	return (context.source == ParticleMeshSource::Surface) ? SampleSurface(context) : SampleBone(context);
}

// ===== 表を捨てる =====
void SkinnedMeshSampler::Clear() {
	tables.clear();
	palette.clear();
}
```

読むときのポイント：

- **`FindOrMakeTable` が返す参照**：`unordered_map` は、要素を足しても**ほかの要素の場所（参照）は変わらない**（`vector` と違う。変わるのはイテレータだけ）。だから `Context::table` に入れたポインタは、その Emit の間は別のモデルの表を作っても使える
- **`SkinVertex` が `palette` を読む**：Surface の `MakeContext` で作った物。Bone は作らない（読まない）
- **`palette[jointIndices[k]]`**：骨の番号は「ノードの番号」で、パレットもノードの番号で並んでいる（`MakeMatrixPalette` のコメント）。骨で無いノードの枠は単位行列
- **`NormalizeOr` を2回**：曲げて混ぜた法線が 0 → 面の向き、ワールドに写した後も 0（Scale が 0 の軸がある）→ 面の向き、それも 0 → ランダム。粒の向きが NaN になると、粒が描かれずに消えたように見えるので、必ずどれかの向きにする
- `RandomEngine::GetInt(min, max)` は **max も含む**ので、`bones.size() - 1` まで

## パートD `Systems/Effects/ParticleSystem.cpp`

### D-1 include

```cpp
#include "HTTEngine/Diagnostics/LogManager.h"
// …
#include "HTTEngine/Systems/Effects/ParticleSpawn.h"
#include "HTTEngine/Systems/Effects/SkinnedMeshSampler.h"
```

（アルファベット順の所に入れる）

### D-2 EmitterState に1つ足す

```cpp
	float rateCarry = 0.0f;              // Rate Over Time の端数（整数にならなかった分を、次のフレームへ持ち越す）
	bool isMeshWarned = false;           // Skinned Mesh で出せないと警告したか（毎フレーム出さないように。出せるようになったら戻す）
};
```

### D-3 `EmitParticles` を差し替える

`EmitParticles` の上に、材料を用意する関数を足す。

```cpp
// ===== Skinned Mesh の材料を用意する（用意できなければ、Entity ごとに1回だけ警告）=====
bool PrepareSkinnedMesh(EmitterState& emitter, const ParticleSystemComponent& component, SkinnedMeshSampler::Context& context) {
	if (SkinnedMeshSampler::MakeContext(emitter.entity, component.meshSource, context)) {
		emitter.isMeshWarned = false; // 出せるようになった。また出せなくなったら知らせる
		return true;
	}
	if (!emitter.isMeshWarned) {
		emitter.isMeshWarned = true;
		const Entity* entity = EntityManager::Get(emitter.entity);
		const std::string name = (entity != nullptr) ? entity->name : std::string("?");
		LogManager::Warning("Particle System（" + name + "）：Shape が Skinned Mesh ですが、自分か親に、骨で曲がるモデルの Model Renderer がありません"
		                    "（Mesh Source が Bone なら、親も骨の骨が要ります）");
	}
	return false;
}
```

`EmitParticles` は全体を差し替える（粒の値を入れる所の後半は前と同じ）。

```cpp
// ===== 粒を count 個出す（Max Particles を超える分は出さない）=====
void EmitParticles(EmitterState& emitter, const ParticleSystemComponent& component, const Matrix4x4& worldMatrix, int count) {
	const int limit = std::clamp(component.maxParticles, 1, ParticleSystem::kMaxParticles);
	const int room = limit - static_cast<int>(emitter.particles.size());
	const int spawnCount = (std::min)(count, room);
	if (spawnCount <= 0) {
		return; // 出す数が無い（Rate Over Time の端数がまだ 1 に届かないフレームも。Skinned Mesh の用意をしないで済む）
	}

	// --- Skinned Mesh：モデルの今のポーズを、この呼び出しで1回だけ用意する（粒ごとには作らない。1.7）---
	const bool isSkinnedMesh = (component.shape == ParticleShape::SkinnedMesh);
	SkinnedMeshSampler::Context skin;
	if (isSkinnedMesh && !PrepareSkinnedMesh(emitter, component, skin)) {
		return;
	}
	const bool isLocal = (component.space == ParticleSpace::Local);
	// Skinned Mesh の点はワールドで来るので、Local のときは Entity から見た座標へ戻す（1.8）
	const Matrix4x4 worldToLocal = (isSkinnedMesh && isLocal) ? Inverse(worldMatrix) : MakeIdentity4x4();

	for (int i = 0; i < spawnCount; ++i) {
		// --- 出る場所・飛ぶ向き・集まる先（Converge）---
		Vector3 position;
		Vector3 direction;
		Vector3 center;
		if (isSkinnedMesh) {
			const SkinnedMeshSampler::SamplePoint sample = SkinnedMeshSampler::Sample(skin);
			const Vector3 surface = isLocal ? TransformPoint(sample.position, worldToLocal) : sample.position;
			direction = isLocal ? Normalize(TransformNormal(sample.normal, worldToLocal)) : sample.normal;
			position = surface + direction * component.surfaceOffset; // 表面から外へ離す（1.9）
			center = surface;                                          // Converge なら、離れた所から表面へ集まる
		} else {
			ParticleSpawn::SpawnPoint point = ParticleSpawn::Sample(component);
			// World：出た瞬間のワールド座標にする（この後 Entity が動いても付いていかない）
			if (!isLocal) {
				point.position = TransformPoint(point.position, worldMatrix);
				point.direction = Normalize(TransformNormal(point.direction, worldMatrix)); // 回転だけ効かせる（Scale で速さは変えない）
			}
			position = point.position;
			direction = point.direction;
			center = isLocal ? Vector3{0.0f, 0.0f, 0.0f} : TransformPoint({0.0f, 0.0f, 0.0f}, worldMatrix);
		}

		// --- 粒の初めの値 ---
		LiveParticle particle;
		particle.position = position;
		particle.startPosition = position;
		particle.center = center;
		particle.velocity = direction * RandomRange(component.speed);
		particle.startColor = Lerp(component.colorA, component.colorB, RandomEngine::GetFloat(0.0f, 1.0f));
		particle.startSize = RandomRange(component.size);
		particle.lifetime = (std::max)(RandomRange(component.lifetime), kMinLifetime);
		// 回転
		const float spinSign = (component.randomSpinDirection && RandomEngine::GetInt(0, 1) == 0) ? -1.0f : 1.0f;
		particle.rotation = RandomRange(component.startRotation) * MathUtility::kDegToRad * spinSign;
		particle.angularVelocity = RandomRange(component.angularVelocity) * MathUtility::kDegToRad * spinSign;
		emitter.particles.push_back(particle);
	}
}
```

前との違い：

| 所 | 前 | 今 |
|---|---|---|
| 出す数が 0 | ループが0回回るだけ | すぐ帰る（Skinned Mesh の用意をしない） |
| World の判定 | `component.space == ParticleSpace::World` | `!isLocal`（enum は World・Local の2つなので同じ） |
| `center` | 粒の値を入れる所で計算 | 場所と一緒に決める（Skinned Mesh は表面の点） |

- `Inverse`（Matrix4x4 の逆行列）・`MakeIdentity4x4` は `Matrix4x4.h`、`MathUtility::kDegToRad` は前からこの関数で使っている物（`GameComponent.h` が `MathUtility.h` を読んでいるので、Release でも通る）
- `worldToLocal` は Local のときだけ逆行列を計算する（World・ほかの Shape では単位行列を作るだけ。逆行列は1回の呼び出しで1回）

### D-4 Inspector の項目

`Fields`（`ui.Separator("Shape")` の所）の、From Surface の下に足す。

```cpp
	ui.Field("From Surface###fromSurface", value.fromSurface, Tip("形の表面（縁）から出す。Circle なら輪から飛び散る"));
	ui.Field("Mesh Source###meshSource", value.meshSource, Tip("Skinned Mesh のとき：モデルの表面から・骨の線から（モデルは、自分か親の Model Renderer）"));
	ui.Field("Surface Offset###surfaceOffset", value.surfaceOffset, AtLeast(0.0f).Tip("Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。Converge と合わせると、離れた所から体へ集まる"));
```

- 前からの「Shape で使わない項目も隠さずに全部出す」（保存されるのは Field に書いた物だけ）に合わせて、Skinned Mesh でないときも出す
- Shape の Tip も「Skinned Mesh はモデルの子に置く」が分かるように、A-1 の EnumTips で書いた

### D-5 `Release` で表を捨てる

```cpp
void ParticleSystem::Release() {
	SkinnedMeshSampler::Clear();
	state.reset();
}
```

- 表はモデルのアドレスを持っている。ModelManager が先に Release されても、表は読まずに捨てるだけなので順番は問わない

## パートE `HTTEngine.vcxproj`・`HTTEngine.vcxproj.filters`

**HTTEngine.vcxproj**：`ClCompile`・`ClInclude` の並びに1行ずつ（実際には `Systems\Combat` の後ろに入った。並びはどこでもビルドは通る）。

```xml
    <ClCompile Include="HTTEngine\Systems\Effects\SkinnedMeshSampler.cpp" />
```

```xml
    <ClInclude Include="HTTEngine\Systems\Effects\SkinnedMeshSampler.h" />
```

**HTTEngine.vcxproj.filters**：

```xml
    <ClCompile Include="HTTEngine\Systems\Effects\SkinnedMeshSampler.cpp">
      <Filter>HTTEngine\Systems\Effects</Filter>
    </ClCompile>
```

```xml
    <ClInclude Include="HTTEngine\Systems\Effects\SkinnedMeshSampler.h">
      <Filter>HTTEngine\Systems\Effects</Filter>
    </ClInclude>
```

- Visual Studio で足すと、ファイルが `project\` の直下にできたり、Filter が付かなかったりする。足した後に、2つのファイルで場所と Filter を見る

## パートF `Docs/Reference/15-ParticleTrail.md`

Shape の行を差し替え、表の下の箇条書きに1つ足す。

```markdown
| Shape | Shape・Radius・Cone Angle・Box Size・From Surface・Mesh Source・Surface Offset・Show Gizmo | Point（全部の向き）・Sphere・Circle（**XY の面**。横から見る輪）・Cone（+Y へ開く）・Box・**Skinned Mesh**（自分か親の Model Renderer の、骨で曲がるモデルの今のポーズから。Mesh Source で Surface：表面から面の外へ／Bone：骨の線から外へ。Surface Offset だけ外に離して出す）。From Surface で表面（縁）から。向きは真ん中から外へ。Entity の向きで回る。Show Gizmo で形を Scene ビューに桃色の線で出す（Cone は縁から出た粒の開く向きも。Skinned Mesh は出さない。View → Gizmos → Particle Shapes で全部まとめて消せる） |
```

```markdown
- **Skinned Mesh は、モデル（Model Renderer）の Entity の子に置く**（親をたどって最初のモデルを使う）。アニメのポーズに合わせて表面から出る。出た粒はポーズには付いていかない（World なら出た所に残る・Local なら Entity の移動にだけ付いていく）。Converge にすると、Surface Offset 離れた所から体の表面へ集まる。Script の `Emit` で出した分は、前のフレームのポーズから（`Play` で出る分は今のフレーム）。モデルが見つからないときは、何も出さずにログに1回警告
```

## パートG TD2_2 で使う（ダッシュの無敵・幻影）

エンジンを上げてから（AGENTS.md の「エンジンを新しくするとき」）。ここはエディタで作る物が中心で、Script は少し。

### G-1 Prefab に放出用の子を置く（エディタで）

**Player.prefab** の `Model` の子に（`Model` に Model Renderer と Animator がある）：

| 子 | Shape / Mesh Source | Playback・Emission | 粒 | 使う所 |
|---|---|---|---|---|
| `DashAura` | Skinned Mesh / Surface | Play On Start 外す・Looping・Rate Over Time 80・Burst 0 | Lifetime 0.2〜0.4・Speed 0.1〜0.3・Size 0.04〜0.08・End Size Rate 0・End Color A 0・Intensity 3・Blend Add・**Space World** | 無敵の間（残像がシルエットの形に残る） |
| `DashBurst` | Skinned Mesh / Surface | Play On Start 外す・Looping 外す・Duration 0.1・Rate 0・Burst 40 | Speed 1〜2・Drag 4・Lifetime 0.3〜0.5・Intensity 4 | 無敵が始まった瞬間 |

**PlayerIllusion.prefab** の `Model` の子に：

| 子 | 設定 | 使う所 |
|---|---|---|
| `Appear` | Skinned Mesh / Surface・**Surface Offset 0.4**・**Converge**・Converge Ease InQuad・Burst 60・Looping 外す・Lifetime 0.3〜0.4 | 幻影が出た瞬間（外から体へ集まって現れる） |
| `Vanish` | Skinned Mesh / Surface・Burst 0・Rate 120・Looping・Play On Start 外す・**Gravity (0, 2, 0)**（上へ昇る）・Speed 0.2〜0.5・Drag 1・End Size Rate 0 | 消えかけ（`Vanishing`）の間（体が崩れて上へ散る） |

- 値は目安。Inspector の **▶ Preview** で、停止中に Animator の Preview Time のポーズで流して決める
- 幻影は消える間に Model Renderer のマテリアルを薄くしている（`ApplyVanish`）。粒は Model Renderer の `enabled` を見るだけなので、薄くしても出続ける。**Model Renderer の Enabled を外すと出なくなる**（0.3）ので、消えきるまで外さない

### G-2 Script から流す

`FindChild` は孫を探さないので、`Model` を探してから、その子を探す。

```cpp
// --- 幻影（PlayerIllusion）：Start で探しておく（model_ は前から FindChild("Model") している）---
appear_ = model_.FindChild("Appear");
vanish_ = model_.FindChild("Vanish");
ParticleSystem::Play(appear_.handle); // 出た瞬間（Instantiate した次のフレームに Component が付くが、Play は覚えている）

// --- 消えかけになったとき（StartVanish）---
ParticleSystem::Play(vanish_.handle);
// 自分を Destroy すると、子の Vanish も一緒に消える（出ている粒も消える）。散った粒を残したいなら、Destroy を粒の寿命ぶん遅らせるか、Stop してから消す
```

```cpp
// --- ダッシュ（無敵が始まる所・終わる所）---
// PlayerDash は Script ではない（State）ので、PlayerController が子を探して持っておき、State から呼ぶ形にする
ParticleSystem::Play(dashBurst_.handle); // 無敵の始まり（1回）
ParticleSystem::Play(dashAura_.handle);  // 無敵の間（Looping）
ParticleSystem::Stop(dashAura_.handle);  // 無敵の終わり（出ている粒は寿命まで残る）
```

- 無敵の判定（Hurtbox を切る・Health の無敵）はまだ無い。無敵を作るときに、その始まり・終わりの所で上を呼ぶ
- ゲームの Script を書く前に `rules/coding-style.md`（ゲーム側の形）を読む

## 確かめること

写した後、Debug・Development・Release の3つでビルドし、エラーと自分のファイルの警告が 0 か見る。

1. Sandbox か TD2_2 で、骨のあるモデルの子に Particle System を置き、Shape を Skinned Mesh にする。**▶ Preview** で、体の形に粒が出る
2. Animator の Preview Time を動かすと、出る形がポーズに合わせて変わる
3. Play して歩く・走るアニメの間、粒が体の表面から出る（足・腕の先からも出る。腕が体から離れていても、間の空中には出ない）
4. **面積に比例**：胴（大きい面）の方が、手・顔より多く出る。三角形の細かさが違う所で、粒の密度がほぼ同じ
5. Mesh Source を Bone にすると、骨の線（View → Skeletons で出る線）に沿って出る。向きは線から外へ
6. Surface Offset 0.4 ＋ Converge：体の外から表面へ集まる。Converge を外すと、体から 0.4 離れた所に出て外へ飛ぶ
7. Space を Local にして、モデルの Entity を動かすと粒がついてくる。腕を振っても、腕の粒は付いてこない（1.8 のとおり）
8. 親に Model Renderer が無い所に置くと、粒は出ず、ログに警告が**1回だけ**出る。モデルの子に移すと出て、また外すと警告がもう1回出る
9. Animator が無いモデル（骨はある）：バインドポーズの形で出る
10. 骨の無いモデル（OBJ の箱）の子：Surface も Bone も出ず、警告
11. 前に保存した Prefab・シーン（Mesh Source・Surface Offset のキーが無い）を開いても、ほかの Shape の粒はそのまま出る
12. 重さ：Rate Over Time 200 を Skinned Mesh で出して、Profiler で ParticleSystem の時間が大きく増えていない

### 2026-11-27 に確かめたこと

Sandbox に **SkinnedMeshParticleTest**（`project/Sandbox/Resources/scenes/SkinnedMeshParticleTest.scene.json`）を作り、Release で起動して撮った。モデルは AnimationBlendTest.glb（骨は Root・Tip の2本で曲がる棒。BendLeft を流す）。

- A（Surface）：曲がっていく棒の表面に沿って、粒が出る（3。4 の「面積に比例」は、この棒では面の大きさがほぼ同じなので見分けられない）
- B（Bone）：Surface Offset 0 だと、粒が棒の中（骨の線は棒の真ん中）に出て、外へ出る前に消えるので見えない。0.3 にすると、棒の下半分（Root → Tip の線）のまわりに出る。Tip は末端の骨で先の骨が無いので、上半分には線が無い（1.5 のとおり）
- C（Converge・Surface Offset 0.6）：棒のまわりから、表面へ集まる（6）
- D（モデルの無い所）：粒は出ず、ログに警告が1回だけ（8）
- 3構成（Debug・Development・Release）のビルドで、エラー・警告 0
- まだ見ていない：エディタの Preview（1・2）・Local（7）・Animator の無いモデル（9）・骨の無いモデル（10）・重さ（12）。シーンは手で書いたので、エディタで開いて読めるかも見る
