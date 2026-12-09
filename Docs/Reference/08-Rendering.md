> HTTEngine リファレンスの1章。ほかの章は [索引](../Reference.md) から探す。

# 8. 描画

## モデルを出す

**一番早いのはエディタで置くこと**：Hierarchy の＋で Entity を作り、Add Component → Rendering3D → Model Renderer、Model の欄でファイルを選んで Save。

コードで置くとき（`CreateDefaultEntities` の中。シーンファイルがまだ無いときの最初の配置）：

```cpp
// ① モデルを読む（返るのは番号。同じパスは2回読まれない）
const uint32_t modelHandle = ModelManager::Load("resources/monsterBall/monsterBall.gltf");

// ② Entityに ModelRendererComponent を付ける
ModelRendererComponent renderer;
renderer.modelHandle = modelHandle;
renderer.shadingType = ShadingType::PBR;
const Handle<Entity> ball = EntityManager::Create("MonsterBall");
EntityManager::RequestAdd<ModelRendererComponent>(ball, renderer);
```

あとは `ModelRenderSystem` が毎フレーム描く。**ゲーム側で `Renderer::DrawModel` を呼ぶ必要はない。** 保存するとモデルはパスで書かれ、次の起動で読み直される。

- 読めるファイル：`.obj`・`.gltf`・`.glb`・`.fbx`。テクスチャは、外の画像ファイル（モデルのフォルダからの相対）でも、ファイルに埋め込まれた画像（`.glb`・FBX の埋め込み・`.gltf` の data URI）でもよい。埋め込みの画像は png・jpg など WIC が読める形だけ（読めない形はログに出て、テクスチャ無しで描く）。
- 埋め込みの画像は、Inspector の Model Materials の一覧（マウスを乗せたとき）やログに「モデルのパス/*番号」（`resources/Model/Robot.glb/*0`）の名前で出る。ファイルとしては無いので、Model Renderer の Texture の欄からは選べない。

| 項目 | 意味 |
|---|---|
| `modelHandle` | `ModelManager::Load` の戻り値。0は未選択 |
| `textureHandle` | 0ならモデルのマテリアルのテクスチャを使う（Inspector の Texture 欄で選べる。選ぶと全部のマテリアルのテクスチャを差し替える） |
| `color` | 物ごとの色（`Vector4`。sRGB の RGBA 0〜1）。マテリアルの Base Color とテクスチャに掛ける（白ならマテリアルの色のまま） |
| `intensity` | 明るさの倍率（色はそのまま。1 より大きいと HDR の明るさになり、ブルームで光る） |
| `uvTransform` | テクスチャの UV をずらす（Offset）・くり返す（Tiling） |
| `shadingType` | `Unlit` / `Lambert` / `HalfLambert` / `Phong` / `BlinnPhong` / **`PBR`** / `Toon`（アニメ調の2段の陰。下の「トゥーンの陰」） |
| `blendMode` | `Normal` / `Add` / `Subtract` / `Multiply` / `Screen` |
| `rasterizerType` | `SolidBack`（通常） / `SolidNone`（両面） |
| `depthMode` | `TestWrite`（不透明） / 半透明は書き込みを切る |
| `billboard` | `None` / `Full` / `AxisY`（カメラの方を向く） |
| `receivesDecals` | false ならデカールを受けない（不透明なときだけ効く） |
| `castsShadows` | false なら平行光源の影を落とさない（不透明なときだけ落とす。影を受けるのはそのまま。[9章](09-Light.md#影平行光源)） |
| `enabled` | falseで描かない |
| `material`・`overrideMaterial` | Base Color・Ambient〜Roughness・Alpha Cutoff。**`overrideMaterial` が true のときだけ、読み込んだマテリアル（mtl / glTF）の値の代わりに、全部のメッシュに同じ値を使う**（テクスチャは読み込んだ物のまま）。Inspector の Material で値を触ると自動で入る。Material の「Model Materials」に読み込んだマテリアルの一覧が出て、**Copy** でその値を写せる。Alpha Cutoff・Toon（`material.toon`）・輪郭線（`material.outline`）は Override に関係なくいつも効く |
| `slotOverrides` | **マテリアルの名前ごとの上書き**（8 つまで）。名前が合うマテリアルだけ、Base Color と Emissive（色・強さ）を差し替える（入れた所だけ。`overrideMaterial` の後に掛ける。テクスチャはそのまま）。Inspector の Material → Model Materials の **Slot** で、そのマテリアルの今の値から足せる。同じ名前のマテリアルが2つあれば両方変わる。Timeline の値のトラックからは動かせない。Script は `if (MaterialSlotOverride* slot = FindMaterialSlotOverride(renderer->slotOverrides, "Crystal")) { slot->emissive = {...}; }` |
| `dissolve`（Amount・Edge Width・Edge Color・Edge Intensity・Scale・Noise Texture） | 一部だけ消す。UV の上で Noise Texture（灰色。**`Textures/Noise` のフォルダ**＝ゲームの `resources/Textures/Noise/` とエンジンの `HTTEngine/Resources/Textures/Noise/` から選ぶ。空なら既定の雲の模様）を読み、Amount から決まるしきい値より暗い所を捨て（不透明のまま。深度・影も消える）、境目を Edge Color × Edge Intensity で光らせる（Unlit でも）。Amount 0 で全部見える・1 で全部消える。画像は暗い所から消え、明るさの分布で Amount の効き方が決まる（既定の画像は平坦化してあり、ほぼ一定の速さ）。Scale は画像を UV の 0〜1 に並べる回数（整数）。**UV が要る**（無いと一度に全部消える）。UV の継ぎ目で模様が途切れることがある（筒を開いた u の端は、継ぎ目なしの画像と整数の Scale でつながる）。Script は `renderer->dissolve.amount = rate;`、Timeline の値のトラックは property `dissolve` |

> **PBR のモデルは、シーンが環境光（IBL）を持っていないと描かれない。** `DefaultScene` は持っている。自分で書いたシーンは `IBLEnvironment` を `MakeFromHDR` して、`GetEnvironment()` で返す（2章）。空の光の強さは Environment Light Component で決める（9章「環境光（空の光）」）。

マテリアルのどの値をどのシェーダーが使うか：

| Shading | 使う値 |
|---|---|
| Unlit | Base Color・Color・テクスチャ |
| Lambert・HalfLambert | ＋ Emissive |
| Phong・BlinnPhong | ＋ Specular（ハイライトの色。黒なら無し）・Shininess・Emissive |
| PBR | ＋ Metallic・Roughness・Emissive（Ambient は IBL が無いときだけ） |
| Toon | ＋ Emissive・Toon の Shade Color・Threshold・Softness・Rim〜 |

色は「マテリアルの Base Color（mtl の Kd・glTF の baseColorFactor。`overrideMaterial`・`slotOverrides` で差し替えられる）× `color` × テクスチャ」。

自己発光は「Emissive（mtl の Ke・glTF の emissiveFactor）× Emissive Intensity（glTF の KHR_materials_emissive_strength）× 自己発光のテクスチャ（mtl の map_Ke・glTF の emissiveTexture）」。光の計算の後に足すので、ライトが無くても光る。Emissive Intensity を 1 より大きくすると HDR の明るさになり、ブルームで光る（Blender の Emission Strength がそのまま入る）。`color`・`intensity` は掛からない。自己発光のテクスチャは物の色と同じ UV で読む。

### トゥーンの陰（Shading：Toon）
光の当たり具合を「光の側」と「陰の側」の2段に分ける（アニメ調）。値は `MaterialParams::toon`（`ToonParams`）。Model Renderer は Inspector の **Toon**、Primitive Renderer・Elastic Surface・Polygon Renderer は Material の **Toon Shade Color〜Rim Light Mix**。

| 値 | 中身 |
|---|---|
| Shade Color（`shadeColor`） | 陰の側で物の色に掛ける色（sRGB。白なら陰が無い）。既定は少し青紫で、黒く濁らない陰になる。掛ける色なので、テクスチャの模様は陰の中でも残る |
| Threshold（`threshold`） | 光と陰の境目（0〜1）。光の当たり具合（光に正面 1・真横 0.5・真後ろ 0）がこれより小さい所が陰。大きいほど陰が広い |
| Softness（`softness`） | 境目のぼかしの幅（0 でくっきり） |
| Rim Color（`rimColor`）・Rim Intensity（`rimIntensity`） | リムライト（縁の明るい線）の色と明るさ。**Intensity 0（既定）なら縁は無い**。光の計算の後に足すので、物の色が暗くても光る。1 より大きいと HDR の明るさになり、ブルームで光る |
| Rim Width（`rimWidth`） | 縁の幅（0〜1）。カメラから見て面が横を向いている所ほど縁になる。大きいほど内側まで広がる |
| Rim Softness（`rimSoftness`） | 縁の内側の境目のぼかしの幅（0 でくっきり） |
| Rim Light Mix（`rimLightMix`） | 平行光源に合わせる割合。0：どの向きの縁にも同じ色で出る。1（既定）：光の当たる側の縁だけに出て、光の色と影が掛かる |

- 地面に落ちた影（平行光源の影）の中も、陰の色になる（黒く抜けない）。影の Strength もそのまま効く。
- 点光源・スポットライトも同じ2段で、減衰を掛けて足す。環境光（IBL）は足さない。
- リムライトは平行光源だけに合わせる（点光源・スポットライトでは縁は出ない）。縁は面の向きで決まるので、箱のような平らな面は、斜めから見ると面全体が光ることがある（丸いモデル向け）。
- 保存のキーは `toonShadeColor`・`toonThreshold`・`toonSoftness`・`rimColor`・`rimIntensity`・`rimWidth`・`rimSoftness`・`rimLightMix`（Timeline の値のトラックもこの名前。`rimIntensity` を動かすと縁を光らせる・消すができる）。例は Sandbox の `ToonShadingTest` シーン。

```cpp
renderer.shadingType = ShadingType::Toon;
renderer.material.toon.shadeColor = {0.6f, 0.5f, 0.8f}; // 陰を濃い紫寄りに
renderer.material.toon.softness = 0.0f;                 // 境目をくっきり
renderer.material.toon.rimIntensity = 1.5f;             // 光の当たる側の縁を明るく（Rim Light Mix 既定の 1）
```

### 輪郭線（Outline。背面法）
物を塗った後に、同じメッシュを輪郭線の向き（`Vertex3dData::outlineNormal`）に少し膨らませ、裏の面だけを線の色で描く。元の物より外にはみ出た所が線に見える。**どの Shading でも使える**（Toon でなくてよい）。値は `MaterialParams::outline`（`OutlineParams`）。Model Renderer は Inspector の **Outline**、Primitive Renderer・Elastic Surface・Polygon Renderer は Material の **Outline Width〜Outline Keep Screen Width**。

| 値 | 中身 |
|---|---|
| Width（`width`） | 線の太さ。**0（既定）なら線は無い**。Keep Screen Width のときはカメラから 1m の所での太さ（m。0.003〜0.006 くらい）、外すとワールドの太さ（m） |
| Color（`color`） | 線の色（sRGB）。既定は少し紫寄りの黒 |
| Base Color Mix（`baseColorMix`） | 線の色に物の色をどれだけ掛けるか（0：線の色そのまま 1：線の色 × 物の色＝物の色の濃い線） |
| Keep Screen Width（`keepScreenWidth`） | true（既定）：カメラからの距離を太さに掛け、遠くても画面の上で同じ太さに見える。false：ワールドの太さ（遠いほど細い） |

- 線が出るのは**不透明な物（深度を書く物）だけ**。半透明（Transparent・Additive）には出ない。
- 光は当てない（線の色のまま）。霧は掛かる。切り抜き（Alpha Cutoff）・ディゾルブで消えた所は線も消える。デカールは線に塗られない。線は影を落とさない。スキンのあるモデルも、曲げた後の形に線が付く。
- **角のある形**（Primitive の箱・ローポリの硬い角）も、角で線が切れない。モデルは読み込むとき（`ModelImporter`）に、同じ位置の頂点をまとめて、触れる面の向きを角度で重み付けして平均した向きを `outlineNormal` に入れる（`OutlineNormal::Build`）。陰は今までどおり `normal` で付くので、角のはっきりした見た目は変わらない。Primitive は球・円柱・箱とも作ってある。
  - 角の所は線が少し細くなる（箱の角で Width の 0.58 倍くらい）。
  - マテリアルの違うメッシュどうしはまとめないので、1枚の面を2つのマテリアルで塗り分けた境目では線が割れることがある。
  - へこんだ所（脇の下・パーツの継ぎ目のくぼみ）は、線が内側に食い込むことがある。
- 自分で並べた形（`DrawMesh`・Trail など）は `outlineNormal` が 0 のままで、そのときは法線の向きに膨らむ（角で切れる）。角で切れないようにしたいときは、頂点と番号を作った後に `OutlineNormal::Build(vertices, indices)` を呼ぶ（位置で探す表を作るので、毎フレーム作る形には向かない）。
- 線の付いた物は、メッシュをもう1回描く（`MeshPass::Outline`。GPU のプロファイラでは「Outline/〜」）。
- 保存のキーは `outlineWidth`・`outlineColor`・`outlineBaseColorMix`・`outlineKeepScreenWidth`（Timeline の値のトラックもこの名前）。例は Sandbox の `ToonShadingTest` シーン。

```cpp
renderer.material.outline.width = 0.004f;      // カメラから 1m の所で 4mm の太さ（遠くても画面の上で同じ太さ）
renderer.material.outline.baseColorMix = 1.0f; // 物の色の濃い線にする（線の色 × 物の色）
```

## モデル無しで形を出す（Primitive Renderer）

**Add Component → Rendering3D → Primitive Renderer**（`PrimitiveRendererComponent`）。モデルのファイルを使わずに、球・箱・円柱・筒・カプセルを描く（Unity の 3D Object → Sphere / Cube / Cylinder / Capsule の見た目の所）。

| 項目 | 中身 |
|---|---|
| Shape | `Sphere`（Scale 1 で直径1）／`Box`（Scale 1 で1辺1。Entity と一緒に回る）／`Cylinder`（円柱。Scale 1 で直径1・高さ1。真ん中が原点）／`Tube`（筒。円柱の上下のふたを外し、内側の壁も描く）／`Capsule`（円柱の上下に半球。Scale 1 で直径1・高さ2。真ん中が原点。Scale の Y で半球ごと縦に伸びる） |
| Material → Color | 色（RGBA。0〜1）。テクスチャと掛け合わせる |
| Material → Intensity | 明るさの倍率（色はそのまま。1 より大きいと HDR の明るさになり、ブルームで光る） |
| Material → Surface | `Opaque`（不透明）／`Transparent`（Color の A の分だけ透ける。氷・水）／`Additive`（色を足して光る）。Transparent・Additive は奥行きを書かずに、不透明な物の後でカメラから遠い順に描く |
| Material → Texture・UV Scale | 貼る画像と、1枚の大きさ（1面を1として。0.5 なら1面に2回くり返す） |
| Material → Shading | `Unlit`（色そのまま）／`HalfLambert`（既定）／`BlinnPhong`（ハイライト）／`PBR`（金属感・粗さ）／`Toon`（アニメ調の2段の陰）など。値の使い方は上の表と同じ |
| Material → Specular〜Emissive Intensity | 光沢・金属感・自己発光とその強さ（`MaterialParams`） |
| Material → Toon Shade Color〜Rim Light Mix | Toon の陰の色・境目・ぼかしと、リムライト（上の「トゥーンの陰」） |
| Material → Outline Width〜Outline Keep Screen Width | 輪郭線（上の「輪郭線」。Opaque のときだけ） |
| Material → Dissolve Amount〜Dissolve Noise Texture | 一部だけ消す（ディゾルブ）。値の使い方・保存の名前は Model Renderer の `dissolve` と同じ（上の Model Renderer の表）。Timeline の値のトラックは property `dissolve`、Script は `renderer->material.dissolve.amount = rate;`。画像は元の UV で読む（UV Scale は掛からない）：球・円柱・筒・カプセルは周り1周で U 0〜1・縦に V 0〜1、箱は1面ごとに 0〜1（面ごとに同じ模様）。Elastic Surface・Polygon Renderer は 1m が 1 |

- 大きさは Transform の Scale。Collider の初期値（球の半径 0.5・箱の 1×1×1・カプセルの半径 0.5 で高さ 2）と同じ大きさなので、Scale だけ変えれば見た目と当たりがそろう。
- **たくさん並べても重くなりにくい**。形の頂点は初めて使うときに1回だけ GPU に送り、後は使い回す（毎フレーム送らない）。さらに、**同じ Shape・同じ Material（全部の値が同じ）** の物は、何個あっても1回の描画にまとまる（インスタンシング。違うのは位置・向き・大きさだけでよい）。群衆などで色を何通りかに分けるなら、色の数だけの描画で済む。Stats の Draw Calls で確かめられる。例は Sandbox の `PrimitiveInstancingTest` シーン。
  - まとまらない物：Material の値が1つでも違う物（色を1体ずつ少しずつ変えると、1体ずつの描画になる）・Surface が Transparent・Additive の物は、カメラから遠い順に並べた結果、隣どうしになった物だけまとまる。
  - ただし GPU が1回でも、**CPU は Entity の数だけ重くなる**（行列の更新・描画の依頼・Hierarchy の一覧）。数千個を超える群衆・弾・粒のような物は、Entity にせずに行列の配列で `Renderer::DrawPrimitiveInstances` を呼ぶ（下の「図形・スプライト」）。
- 円柱・筒の側面のテクスチャは、U が周り（1 周で 0〜1）、V が高さ（上が 0・下が 1）。筒を `Additive`・`Unlit` にして、上が黒・下が明るい縦のグラデーション（ギザギザでもよい）を貼ると、下が明るく上へ消えていく光の壁になる（加算では黒が透明と同じに見える）。広がる輪（衝撃波）にするときは Scale の X・Z を大きくする。床に立てるときは、真ん中が原点なので Position の Y を高さの半分だけ上げる。例は Sandbox の `ShockwaveTest` シーン。
- 見た目（`PrimitiveMaterial`）は Elastic Surface の板・支柱と同じ物。PBR は、シーンが環境光を持っていれば（`IScene::GetEnvironment`。DefaultScene は持っている）そのまま、無ければ Half Lambert で描かれる。
- コードで作るなら `PrimitiveRendererComponent renderer; renderer.shape = PrimitiveShape::Sphere; renderer.material.color = {1, 0, 0, 1}; gameObject.AddComponent(renderer);`（`GameComponent.h` に入っている）。何個も作るなら Prefab の方が楽（[3. Entity](03-Entity.md#prefab同じ-entity-を何個でも作る)）。

## 横から見た形の足場（Polygon Shape・Polygon Renderer）

**Hierarchy の ＋ → 3D Object → Polygon** で、形・見た目・当たりの3つが付いた足場ができる（初めは横 4m・高さ 1m の四角）。横から見た形（多角形）を、奥（Z）へ押し出した形。横から見るゲームの、斜め・台形・とがった岩のような足場に使う。

| Component | 中身 |
|---|---|
| **Polygon Shape**（Rendering3D） | 形だけ。外周の点（Entity から見た X・Y。3〜32 個）と Depth（奥行き）。Inspector の **Edit Shape** を押すと、Scene ビューで点を動かせる |
| **Polygon Renderer**（Rendering3D） | 見た目。前の面と横の面を描く（後ろの面は描かない）。Material は Primitive Renderer と同じ。UV Scale は m（2 なら 2m に1枚）。**World Space UV**：テクスチャをワールドの位置で貼る（足場を動かしても伸ばしても絵が伸びず、隣とつながる）。Side Shade：横の面の明るさ |
| **Collider**（Shape：**Polygon**） | 当たり。同じ Entity の Polygon Shape の点を使う。**球・カプセルとだけ当たる**（箱・多角形どうしは当たらない）。へこんだ形もそのまま（三角形に分けないので、つなぎ目で引っかからない） |

**Edit Shape（Scene ビュー）**

| 操作 | 内容 |
|---|---|
| ■ をドラッグ | 点を動かす。0.25m に吸い付く（Ctrl を押している間は吸い付かない）。押しただけでは動かない |
| 辺の真ん中の ＋ を押す | そこに点を足す（そのままドラッグできる。32 個まで） |
| 点を押して Delete | その点を消す（3 個より少なくはできない） |
| Esc・Finish Editing | 編集を終わる（Polygon Shape の無い物を選んでも終わる） |
| Ctrl+Z | ドラッグ・足す・消すを1回ずつ戻す |

- 辺どうしが交差すると、線が赤くなって描かれない（当たりはそのまま）。
- Entity の回転は **Z だけ**使う（X・Y で回すと、見た目は回るが当たりは回らない）。
- 形・置き場所が変わった時だけメッシュを作り直すので、止まっている足場は何個あっても三角形に分け直さない。

## 向きを示す矢印の列（Arrow Strip）

「> > > >」と流れる矢印。線に沿って並ぶ（曲げられる）。Hierarchy の ＋ → 3D Object → **Arrow Strip**、または Add Component → Rendering3D → Arrow Strip。

| 項目 | 中身 |
|---|---|
| 線（Path の Point） | Entity から見た X・Y の点（2〜16 個）。点を順に、なめらかに通る曲線（Catmull-Rom）。2 点ならまっすぐ。初めは右へ 3.4m |
| Edit Path | Scene ビューで点を動かす（操作は Polygon Shape の Edit Shape と同じ。2 個より少なくはできない）。点を結ぶ薄い線と、実際の曲線を描く |
| Start Offset | 線の始まりから、矢印を並べ始めるまでの長さ（m。線に沿って測る。円の外から並べるときなど） |
| Spacing | 矢印の間（m。線に沿って測る）。並べる長さがちょうど割り切れる間に直す（数は長さで決まる。64 個まで） |
| Size・Thickness | 矢印1つの長さ・高さ（m）・線の太さ |
| Scroll Speed | 流れる速さ（m/秒。0 で止まる、マイナスで逆）。端から出た矢印は反対の端から出てくる |
| Fade | 両端で消していく長さ（並べた長さに対する割合。0〜0.5）。**Opaque は小さくして**、Transparent は A を、Additive は RGB を下げて消す |
| Material | Primitive Renderer と同じ（初めは加算・Unlit の緑）。Texture を選ぶと矢印1つに1枚貼る |

- **停止中も流れる**（何も掛けていない時間で動かす）。Inspector・Edit Path で変えると、Scene ビューですぐ見られる。
- 子に置けば親と一緒に回る。
- 線の計算は `PathCurve`（`Math/Geometry/PathCurve.h`）。`ArrowStripSystem::BuildPath(strip, worldMatrix, path)` でワールド座標の線を作り、`path.Evaluate(長さ)` で位置と向きを聞ける。

## 箱の中の床・壁に塗る（Decal Renderer）

**Add Component → Rendering3D → Decal Renderer**（`DecalRendererComponent`）。箱の中にある不透明な物（床・壁・段差）に、マテリアルで塗る（Unity の Decal Projector）。影・血のあと・魔法陣・範囲の印に。

| 項目 | 中身 |
|---|---|
| 箱 | Transform の大きさ（Scale 1 で1辺 1。中心が Entity の位置）。上（ローカルの +Y）から下へ貼り、XZ がテクスチャの UV。Scene ビューに箱が出る |
| Material | マテリアルのファイル（`.material`。Project の Create → Material。Shader は `category: Decal` の物）。選ばなければエンジンの既定（白い画像を貼る） |
| Progress | マテリアルの Curve の横軸（0〜1）。Script・Timeline から動かして、色・大きさを時間で変える |
| Order | 重なったときの順（大きい方が上に塗られる） |

- 塗られたくない物は、Model Renderer・Primitive Renderer の **Receive Decals** を外す（不透明な物だけに塗る。半透明には塗らない）。
- 攻撃の予告を床に塗る Hitbox Telegraph も同じ仕組み（[25章](25-HitDamage.md#床の予告hitbox-telegraph)）。
- マテリアルの欄は Shader の `#PROPERTIES` から作られる。Project でファイルを選ぶと Inspector で直せる。

## 霧（Fog）

**Add Component → Rendering3D → Fog**（`FogComponent`）。シーンに1つ（どの Entity でもよい。2つ以上あれば先に見つかった物）。全部の 3D の物（モデル・Primitive・Polygon・Arrow Strip・Sprite Renderer の板・パーティクル）と空（Skybox）の色に、最後に混ぜる。停止中のエディタでも掛かる。

| 項目 | 中身 |
|---|---|
| Color・Start Distance・Density・Max Opacity | **距離の霧**。カメラから Start Distance（m）より遠い所が、`1 − exp(−Density × 距離)` の割合で Color に近づく（Max Opacity まで） |
| Height Color・Height Base・Height Falloff・Height Max Opacity | **高さの霧**。Height Base（ワールドの Y）より下で一番濃く、上へ `exp(−(Y − Base) × Falloff)` で薄くなる（Height Max Opacity まで）。穴の底を暗くする |

- 空は無限に遠いので、距離の霧はいつも Max Opacity。下を向いた空には高さの霧が一番濃く掛かる（背景の板の下からのぞいても暗い）。
- 色は sRGB で選ぶ（色見本どおりに出る）。混ぜる計算はリニア。

> **色の空間**：Inspector・コードで書く色（Primitive・Sprite・Image・Text・ライト・霧・パーティクル・マテリアルの Ambient〜Emissive）は全部 **sRGB**（見た目の値）。Renderer がシェーダーへ送るときに `Math/Color.h` の `SrgbToLinear` でリニアに直す。画像も sRGB として読むので、色と画像は同じ空間で掛け合わさる。A は直さない。モデルの mtl の値はファイルのまま。
> **色は全部 float の `Vector4`**（Renderer の Config・線の色も。1色8ビットの 0xRRGGBBAA はやめた）。1 より明るくする（光らせる）ときは、色は 0〜1 のまま **Intensity**（倍率）を上げる。Renderer へ渡すときは `ApplyIntensity(色, 倍率)`（リニアで倍にする。sRGB の値にそのまま掛けない）。
- Scene ビューだけ切れる（View → Scene View → Fog）。
- シェーダーでは `#include "Buffers/Camera.hlsli"` の後に `#include "Fog/Fog.hlsli"` を書いて、色が決まった後に `ApplyFog(色, ワールドの位置)`（空は `ApplySkyFog(色, 向き)`）。値はカメラの定数バッファ（b0）の後ろ（C++ の `FogData`）。

## 被写界深度（Depth Of Field）

**Add Component → Rendering3D → Depth Of Field**（`DepthOfFieldComponent`）。シーンに1つ（Fog と同じく、どの Entity でもよい）。ピントの合った奥行きだけはっきり見え、手前と奥がぼける。ポストエフェクト（ブルームより先）。停止中のエディタでも掛かる。

| 項目 | 中身 |
|---|---|
| Focus | **FollowTarget**：メインカメラの Camera Follow・Camera Orbit の Target（遊ぶキャラ）の奥行きにピント（ビューごとに、そのカメラから測る）／**Distance**：カメラから Focus Distance（m） |
| Focus Range | ピントの前後この奥行き（m）までは、ぼけない |
| Far Transition・Near Transition | ピントの範囲の奥・手前から、一番ぼけるまでの奥行き（m）。Near を 0 にすると手前はぼかさない |
| Max Blur | 一番ぼけた所の、ぼけの半径（ピクセル。高さ 720 の画面で。上限 32） |

- ぼけ方は**深度**で決まる。奥行き（深度）を書かない物は、後ろの物と同じだけぼけてしまうので、**半透明（Primitive の Surface が Transparent・Additive）・線・パーティクルは、ぼかした後に描く**（ぼけない）。Particle System は **Use Depth Of Field** に印を付けると、ぼかす前に描いて一緒にぼける（ぼけ方は粒の後ろにある物の距離で決まるので、奥の層の葉・湯気向け）。背景の Sprite Renderer の板は **Alpha Clip を入れる**（入れないと深度を書かず、空と同じだけぼけてしまう）。
- Scene ビューだけ切れる（View → Scene View → Depth of Field。Post Effects を切っていると掛からない）。
- 作り：CS で半分の大きさに縮めてぼけの大きさを作る → CS で黄金角のうずまきに読んでぼかす → PS で元の絵と混ぜる。

## ブルーム（Settings → PostEffect → Bloom）

明るい所をにじませる。シーン全体に1つ（Component ではなく Settings。`Parameters/PostEffect/Bloom.json` に保存）。

| 項目 | 中身 |
|---|---|
| Enabled・Threshold・Knee・Intensity | 掛けるか／これより明るい所だけ光る／しきい値の柔らかさ／合成の強さ |
| Mode | **Dual**：縮めながらぼかし、戻しながら足す（芯の周りに強く）／**Kawase**：川瀬式（MGF）。1/4〜1/32 の段ごとにガウスでぼかして全部足す（外へ広く薄く届く） |
| Weight1〜4 | Kawase の段ごとの重み（1/4・1/8・1/16・1/32）。Weight1 を上げると芯が強く、Weight3・4 を上げると遠くまでにじむ |

- シーンの絵は HDR（float）なので、Threshold 1 なら「1 を超えた所だけ」光る＝ **Intensity を 1 より大きくした物だけ光る**（Additive の物・Add の粒の重なり・強いハイライトは Intensity 1 でも 1 を超えることがある）。

## 露出・トーンマップ（Settings → PostEffect → ToneMap）

3D は HDR（`R16G16B16A16_FLOAT`）の絵に描き、最後のパス（レンズ）で画面の 0〜1 に収める。レンズや Post Effects を切っていても、いつも掛かる（`Parameters/PostEffect/ToneMap.json`）。2D（Sprite・Text・UI）はその後の画面（SDR）に重ねる。

| 項目 | 中身 |
|---|---|
| Mode | **None**：1 で切るだけ（前の見た目。初めの値）／**Reinhard**：x/(1+x)。飛ばないが暗く淡い／**ACES**：映画の標準の近似。明るい所は柔らかく白へ、暗い所は締まる／**GT**：グランツーリスモ（内村式）。真ん中はそのまま、明るい所だけ柔らかく（アニメ調に向く） |
| Exposure | トーンマップの前に掛ける倍率（2 で1段明るい）。ブルームの光り方は変わらない |
| Dither | 1（初めの値）なら、画面の 256 段に丸める前に1段より小さい粒を足して、ビネット・空のようななめらかな明るさが帯（楕円の等高線）に見えないようにする。どのビューでも掛かる。R・G・B に同じ粒なので白黒の絵は灰色のまま |

- 光らせる物：Primitive Renderer（Polygon Renderer・Elastic Surface・Arrow Strip も）・Particle System・Model Renderer・Sprite Renderer・Trail の **Intensity**（Color の下）。
- CS でテクスチャを読み書きするとき：`ComputeTexture`（UAV と SRV を持つ）、`ComputePipeline::SetTextureTable`（`gTextures[]`）・`SetUnorderedAccessTexture`（`RWTexture2D`）。

## 色の調整（Settings → PostEffect → ColorAdjust）

露出の後・トーンマップの前に掛ける（Unity の Color Adjustments と同じ順。`Parameters/PostEffect/ColorAdjust.json`）。UI（Sprite・Text・Image など）には掛からない。

| 項目 | 中身 |
|---|---|
| Saturation | 彩度。1 でそのまま（初めの値）・0 で白黒（同じ明るさの灰色。Rec.709 の重み）・1 より大きいと色が濃くなる |

- Game ビュー・製品版・Scene ビューに掛かる。View → Scene View → Post Effects を切ると、Scene ビューは外れる。
- カメラごとに変えるなら Camera Volume の Color Adjust → Saturation（切り替えで補間する）。作りは `../Tasks/TriggerSaturationScreenPosition.md` のパートB。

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

## 自分のポストエフェクト（Post Effect Renderer）

**Add Component → Rendering3D → Post Effect Renderer**（`PostEffectRendererComponent`）。ゲームの `resources/` の下に置いた `.shader`（`category: PostEffect`）で、画面全体にポストエフェクトを掛ける。掛けるのは **ブルームの後・レンズ（露出・トーンマップ）の前**（HDR の絵）。シーンに何個でも置ける。

| 項目 | 中身 |
|---|---|
| Material | マテリアルのファイル（`.material`。Project の Create → Material。Shader は `category: PostEffect` の物）。(none) なら掛けない |
| Weight | 強さ（0〜1）。**0 なら掛けない**（作業用の絵へ写す手間もかからない）。Shader の `gPostEffect.weight` に入り、マテリアルの **Curve の横軸**にもなる。Script・Timeline から毎フレーム書いて動かす |
| Order | 掛ける順。小さい方から先に掛け、後の物は前の物を掛けた絵に重なる。同じなら Entity を作った順 |

- **掛かるビュー：** Game ビュー・製品版だけ。Scene ビューには掛けない（レンズと同じ。ギズモ・クリックの位置とずれる効果があるため）。停止中のエディタでも Game ビューには掛かる（Inspector で Weight を動かして見た目を確かめられる）。
- 1つも無い（全部 Weight 0・Active でない）ときは、前と同じ道を通る（重さは増えない）。
- UI（Sprite・Text・Image など）・ギズモの線には掛からない（ポストエフェクトの後に重ねるため）。

### Shader のひな形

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
tint: Color "Tint" "反転した色に掛ける色" 1, 1, 1, 1
#PROPERTIES_END

#HLSL
#include "Post/PostEffect.hlsli"

struct Material
{
    float32_t4 tint;
};
ConstantBuffer<Material> gMaterial : register(b20);

float32_t4 main(PostEffectInput input) : SV_TARGET
{
    float32_t3 source = SampleSource(input.texcoord);                  // 前の段までの絵（HDR）
    float32_t3 effected = (1.0f - saturate(source)) * gMaterial.tint.rgb; // この効果を掛けた色
    return float32_t4(ApplyWeight(source, effected), 1.0f);              // Weight で元の絵と混ぜる
}
#HLSL_END
```

`#include "Post/PostEffect.hlsli"` で読める物（`Resources/Texture.hlsli` もここで include される）：

| 名前 | 中身 |
|---|---|
| `PostEffectInput` | PS の入力。`texcoord` は画面の UV（左上が (0,0)）、`position.xy` はピクセルの真ん中 |
| `SampleSource(uv)`・`LoadSource(pixel)` | 前の段までの絵（HDR。ブルーム・Order の小さい効果を掛けた後）。UV で線形に読む（端は CLAMP）／ピクセルで読む |
| `LoadDepth(uv)` | 3D の深度（0 が手前・1 が奥。何も描いていない空は 1）。被写界深度を掛けても、ぼかす前の深度 |
| `ApplyWeight(source, effected)` | `lerp(source, effected, Weight)` |
| `gPostEffect.screenSize`・`texelSize`・`aspect` | 絵のピクセル数・1ピクセルの UV・横 ÷ 縦 |
| `gPostEffect.time` | 秒（起動からの、スロー・ヒットストップ・ポーズ・一時停止で止まらない時間。停止中のエディタでも流れる） |
| `gPostEffect.weight` | Component の Weight |
| `gCamera`（`#include "Buffers/Camera.hlsli"` を自分で書く） | カメラ。`inverseViewProj` で深度からワールドの位置へ戻せる（デカールと同じ） |

- 書く先は HDR の絵。1 を超える明るさも書ける（この後のレンズで露出・トーンマップが掛かる）。A は使わない（1 を返す）。
- `#PROGRAM` の `blend`・`rasterizer`・`depth` と、マテリアルの上書きは**使わない**（描く先は毎回まっさらな作業用の絵なので、いつも重ねずに上書きする）。元の絵と混ぜるのは Shader の仕事（`ApplyWeight`）。
- `gMaterial` は `register(b20)`、`gPostEffect` は `b25`（どちらもエンジンが決めた名前で結ぶ）。

### Script から Weight を書く

```cpp
#include <HTTEngine/Components/Rendering3D/PostEffectRendererComponent.h>

void SpeedEffect::Update() {
	// 速さに合わせて強くする（書いた値は保存されないので、Stop で Inspector の値に戻る）
	if (PostEffectRendererComponent* effect = GetComponent<PostEffectRendererComponent>()) {
		effect->weight = std::clamp(speed_ / maxSpeed_, 0.0f, 1.0f);
	}
}
```

- Timeline なら、値のトラックで `component` を `Post Effect Renderer`、`property` を `weight` にする（[21章](21-CurveTimeline.md)）。
- 色・太さなどもまとめて動かすなら、マテリアルの値に Curve を付ける（横軸が Weight）。

### だめな例

| だめな書き方 | 何が起きるか | 正しくは |
|---|---|---|
| Model・Decal の Shader を選んだマテリアルを入れる | 描かれない（Console に警告が1回） | `#PROGRAM` が `category: PostEffect` の `.shader` を選ぶ |
| 効果を切るのに Weight を 0.001 のように小さくして残す | 見た目はほぼ同じでも、毎フレーム画面全体を写す手間がかかる | 使わない間は Weight を 0 にする（積まれない） |
| `ApplyWeight` を使わず、効果を掛けた色だけを返す | Weight を動かしても強さが変わらない（0 でない間はずっと全開） | `ApplyWeight(source, effected)` を返す（自分で `gPostEffect.weight` を使ってもよい） |
| PostEffect の Shader で `Resources/Texture.hlsli` も include する | 同じ名前が2つになって止まる | `Post/PostEffect.hlsli` だけ include する |
| レンズの上乗せ（`GetLensPass().addRadialBlur` など）を1回だけ書く | 次のフレームで 0 に戻る | 掛けたい間は毎フレーム書く（全部のビューを描いた後に消える。エディタの Game ビューにも届く） |

## 図形・スプライト

Entityにしないその場限りの描画は `Renderer` を直接呼ぶ（シーンの `Draw()`・Script の `Draw()` の中で。[22章](22-Script.md)）。

```cpp
Renderer::SphereConfig config;
config.transform.translation = {0.0f, 1.0f, 0.0f};
config.transform.scale = {0.5f, 0.5f, 0.5f};
config.color = {1.0f, 0.0f, 0.0f, 1.0f}; // RGBA（0〜1）
config.shadingType = ShadingType::Lambert;
config.camera = GetCamera().get();
Renderer::DrawSphere(config);
```

どの `***Config` も `transform`（拡縮・回転・移動）・`color`・`textureHandle`・`shadingType`・`blendMode` を同じ名前で持つ。

`DrawModel` / `DrawSprite` / `DrawSprite3d` / `DrawTriangle` / `DrawSphere` / `DrawCylinder` / `DrawCapsule` / `DrawPrimitiveInstances` / `DrawAABB` / `DrawOBB` / `DrawLines` / `DrawRect3d` / `DrawQuad2d` / `DrawQuad3d` / `DrawParticle` / **`DrawMesh`** がある（ほかに Text・UI・デカール用の `DrawText2d` / `DrawVectorShape` / `DrawPolyline` / `DrawDecal` もあるが、ふつうは Component で描く）。

- `Renderer::DrawLines` の線は、3D の絵（HDR）に描くので、ブルーム・トーンマップ・色の調整を受ける。デバッグの線を**選んだ色のまま**見たいときは `config.isGizmo = true`（ポストエフェクトの後に描く。物の後ろは描かない。`depthMode = DepthMode::Disable` なら物の後ろでも見える）。エンジンのギズモ（Collider・Hit Shape など）は全部 `isGizmo`。

`DrawMesh` は頂点と番号を自分で並べる形（毎フレーム形が変わる物。軌跡の帯は Trail がこれで描いている）。頂点はワールド座標、既定は両面描き。

- `DrawSphere` / `DrawCylinder` / `DrawCapsule` / `DrawAABB` / `DrawOBB` の形は GPU に置いたまま使い回すので、毎フレーム何千個呼んでもよい。同じ形・同じ見た目（色・テクスチャ・Shading・`material` の値が全部同じ）なら1回の描画にまとまる。`DrawMesh`・`DrawTriangle`・`DrawQuad3d` などは頂点を毎回送るので、たくさん描くなら上の形を使う。

### 同じ形をたくさん描く（DrawPrimitiveInstances）

数千〜数万個の同じ形（群衆・弾・飾りの粒など）は、Entity にせず、**行列の配列を持って `Renderer::DrawPrimitiveInstances` を1回呼ぶ**。依頼は1つ、GPU でも1回の描画（インスタンシング）になる。Entity ＋ Primitive Renderer で並べると、GPU は1回にまとまっても、CPU が Entity の数だけ重くなる（行列の更新・依頼の作成・Hierarchy の一覧。1 万個で Update が 50ms を超える）。

- 形は `PrimitiveMeshCache::Shape`（`Sphere`・`Cylinder`・`Tube`・`Capsule`・`Box`）。
- 行列の大きさの決まりは Primitive Renderer の Transform と同じ：Scale 1 で、球は直径 1・円柱と筒は直径 1 高さ 1・カプセルは直径 1 高さ 2・箱は 1辺 1。
- 見た目は全部の物で同じ。物ごとに色を変えたいときは、色ごとに配列を分けて呼ぶ（色の数だけの描画）。見た目の項目は `SphereConfig` と同じ名前なので、`PrimitiveRenderSystem::ApplyMaterial(config, material, environment)` で `PrimitiveMaterial`（Primitive Renderer と同じ見た目）を入れられる。
- `worldMatrices` は中で写すので、呼んだ後に配列を消してよい。
- 影・輪郭線・深度プリパス・半透明も、ふつうの形と同じように描かれる。半透明は、依頼どうしは奥から手前に並ぶが、**配列の中は並べ替えない**（重なりが気になるなら、渡す前にカメラから遠い順に並べる）。
- Entity が無いので、クリックで選ぶ・Hierarchy に出す・Collider を付ける、はできない。それが要る物は Entity のまま。
- 例は Sandbox の `PrimitiveInstancingTest` シーン（`Use Entities` で Entity で並べる形と比べられる）。

```cpp
// ○ 良い例：行列の配列を持ち、Update で動かし、Draw で1回渡す
class Crowd : public Script {
public:
	void Update() override {
		matrices_.clear(); // clear は確保した場所を残すので、毎フレーム確保し直さない
		for (const Vector3& position : positions_) {
			matrices_.push_back(MakeScaleMatrix({0.5f, 0.9f, 0.5f}) * MakeTranslateMatrix(position)); // 行ベクトルなので「大きさ × 位置」
		}
	}
	void Draw() override {
		Renderer::PrimitiveInstancesConfig config;
		config.shape = PrimitiveMeshCache::Shape::Capsule;
		config.worldMatrices = matrices_;
		config.color = {0.85f, 0.25f, 0.25f, 1.0f};
		config.shadingType = ShadingType::HalfLambert;
		config.camera = CameraSystem::GetMainCamera();
		Renderer::DrawPrimitiveInstances(config); // 何千個でも依頼は1つ
	}
private:
	std::vector<Vector3> positions_;
	std::vector<Matrix4x4> matrices_;
};
```

```cpp
// ✗ だめな例
void Crowd::Start() {
	for (int i = 0; i < 10000; ++i) {
		GameObject member = GameObject::Create("Member", gameObject); // ✗ 数千個を Entity ＋ Primitive Renderer で並べる（CPU が Entity の数だけ重い）
		member.AddComponent(renderer);
	}
}
void Crowd::Draw() {
	for (const Matrix4x4& matrix : matrices_) {
		config.worldMatrices = std::span(&matrix, 1);
		Renderer::DrawPrimitiveInstances(config); // ✗ 1個ずつ呼ぶ（依頼が1万個になる。1回でまとめて渡す）
	}
}
void Crowd::Update() {
	Renderer::DrawPrimitiveInstances(config); // ✗ Update で積む（一時停止中に Update が止まって消える。Draw で積む）
}
```

```cpp
std::vector<Vertex3dData> vertices = {
	{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}}, // 位置（w は 1）, UV, 法線
	{{1.0f, 0.0f, 0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}},
	{{0.0f, 0.0f, 1.0f, 1.0f}, {0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
};
std::vector<uint32_t> indices = {0, 1, 2}; // 3つで三角形1つ
Renderer::MeshConfig config;
config.color = {1.0f, 0.0f, 1.0f, 1.0f};
config.camera = GetCamera().get(); // Camera*（GetCamera は shared_ptr を返す）
Renderer::DrawMesh(config, std::move(vertices), std::move(indices)); // move で渡すと配列を写さない
```

```cpp
// ✗ だめな例
void GameScene::Update() {
	Renderer::DrawSphere(config); // ✗ 描画は Draw() で積む（Updateで積むと停止中に消える）
}
```
