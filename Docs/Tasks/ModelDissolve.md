参考：
- Unity の Shader Graph の Dissolve（ノイズの画像としきい値で切り抜き、境目を光らせる。考え方の例）：https://docs.unity3d.com/Packages/com.unity.shadergraph@latest/index.html?subfolder=/manual/Shader-Graph-Sample-Feature-Examples.html
- ヒストグラム平坦化（明るさの分布を均一にする）：https://ja.wikipedia.org/wiki/ヒストグラム平坦化
- sRGB とリニア（_SRGB の形のテクスチャは、読むときにリニアへ直される）：https://learn.microsoft.com/ja-jp/windows/win32/direct3ddxgi/converting-data-color-space
- HLSL の `SampleLevel`（ミップの段を決めて読む）：https://learn.microsoft.com/ja-jp/windows/win32/direct3dhlsl/dx-graphics-hlsl-to-samplelevel
- DirectXTex の `LoadFromWICFile`・`Convert`：https://github.com/microsoft/DirectXTex/wiki/LoadFromWICFile ・ https://github.com/microsoft/DirectXTex/wiki/Convert
- 前の md：`Docs/Tasks/SkinnedMeshParticle.md`（SkinnedMeshSampler の三角形・重心座標）、`Docs/Tasks/ParticleOutAndBack.md`（粒が出て戻る動き）
- この作業のきっかけ：ゲーム側で、キャラが一部だけ見えたり消えたりして、消える境目から粒が出て戻る演出をしたい（今は Model Renderer の Color の A で全体を薄くしている）

# モデルのディゾルブ（一部だけ見える）と、境目から粒を出す

Model Renderer に **Dissolve**（量 0〜1・境目の幅・境目の色と強さ・模様の細かさ・**ノイズの画像**）を足す。モデルの PS で、画像の値が量より小さいピクセルを捨て、残った所の境目を光らせる。
同じ画像を CPU でも読み、Particle System（Shape：Skinned Mesh・Surface）が **境目の近くの点だけ**から粒を出せるようにする。

- **パートA 画像**（`project/Resources/Textures/Noise/DissolveNoise.png`）：既定のノイズの画像を置く
- **パートB データ**（`RenderStates.h`・`ModelRendererComponent.h`・`Renderer.h`・`ModelRenderSystem.cpp`）：`DissolveParams` を作り、Model Renderer → ModelConfig へ渡す
- **パートC 定数バッファ**（`ShaderConstants.h`・`Renderer.h`・`Renderer.cpp`）：`Material3dData` を 160 → 192 バイトにして、ディゾルブの値と画像の番号を詰める
- **パートD シェーダー**（`DissolveNoise.hlsli.shader`（新しい）・`ModelSurface.hlsli.shader`・`Unlit.PS.shader`）：画像を読む・捨てる・境目を光らせる
- **パートE 保存・Inspector**（`EngineComponents.cpp`・`ModelRendererEditor.cpp`）
- **パートF CPU で画像を読む**（`Graphics/Model/DissolveNoise.h`・`.cpp`（新しい））：画素を CPU に持ち、GPU と同じ読み方で値を出す
- **パートG 粒**（`SkinnedMeshSampler.h`・`.cpp`・`ParticleSystemComponent.h`・`ParticleSystem.cpp`）：表面の点の UV・境目から選ぶ・`fromDissolveEdge`
- **パートH vcxproj**：D・F の3つのファイル
- **パートI Reference**（`08-Rendering.md`・`15-ParticleTrail.md`）
- **パートJ Sandbox**（`project/Sandbox/Resources/scenes/DissolveTest.scene.json`。新しく作る）

**A → B → C → D → E → H（D の hlsli だけ）の順に写すと、モデルのディゾルブが動く**（ここで1回ビルドして見る）。**F・G は粒の分**なので最後。C の `static_assert` と D の HLSL の並びは、必ず一緒に直す（ずれると色・値がでたらめになる）。

## 0章 全体の形

### 0.1 何が困っていたか

1. **一部だけ消せない**：今の幻影の消え方は Model Renderer の Color の A を下げて、全体を同じだけ薄くしている。マテリアルの Alpha Cutoff はあるが、比べる A（マテリアルの A × テクスチャの A）が体全体で同じなので、切るなら全部が一度に消える
2. **半透明は弱い**：Color の A で薄くすると半透明の描き方になり、奥から順に並べる・深度を書かない・影の扱いが変わる、と気を付ける所が多い。体の向こうの腕が透けて見えることもある
3. **境目が分からないと、粒を合わせられない**：「消えかけている所から粒が出る」には、粒を出す側が「どこが境目か」を知る必要がある。GPU が描いた結果は CPU から読めない（読み戻すとフレームが止まる）

### 0.2 作る物・直す物

| パート | ファイル | すること |
|---|---|---|
| A | `project/Resources/Textures/Noise/DissolveNoise.png`（新しい） | 既定のノイズ（灰色・継ぎ目なし・明るさを平坦化済み） |
| B | `Graphics/Pipeline/RenderStates.h` | `struct DissolveParams`（amount・edgeWidth・edgeColor・edgeIntensity・scale・noiseTextureHandle）と既定の画像のパス |
| B | `Components/Rendering3D/ModelRendererComponent.h`・`Graphics/Renderer/Renderer.h` | `DissolveParams dissolve;` |
| B | `Systems/Rendering3D/ModelRenderSystem.cpp` | `config.dissolve = render.dissolve;` |
| C | `Graphics/Pipeline/ShaderConstants.h` | `Material3dData` に色・量・幅・細かさ・画像の番号・余り。160 → 192 |
| C | `Graphics/Renderer/Renderer.h`・`.cpp` | `ApplyDissolve`（色をリニア × 強さに・画像が 0 なら既定の画像）。`DrawModel` で詰める |
| D | `Shader/Data/Model/DissolveNoise.hlsli.shader`（新しい） | 画像を読む（sRGB に戻す）・しきい値 |
| D | `Shader/Data/Model/ModelSurface.hlsli.shader` | `ModelMaterial` の並び・`dissolveGlow`・捨てる・光らせる |
| D | `Shader/Data/Model/Unlit.PS.shader` | 境目の光を足す（Unlit は自己発光を足さないので） |
| E | `Components/EngineComponents.cpp` | 保存の6項目 |
| E | `Editor/Inspector/ModelRendererEditor.cpp` | Dissolve の見出しと6項目 |
| F | `Graphics/Model/DissolveNoise.h`・`.cpp`（新しい） | 画像の画素を CPU に持つ（画像ごとに1回読む）・GPU と同じ読み方・しきい値 |
| G | `Systems/Effects/SkinnedMeshSampler.h`・`.cpp` | `SamplePoint::uv`・`Context::dissolve`・`SampleDissolveEdge` |
| G | `Components/Effects/ParticleSystemComponent.h`・`Systems/Effects/ParticleSystem.cpp` | `fromDissolveEdge`・出すときに使う・Inspector・`Release` で画素を捨てる |
| H | `HTTEngine.vcxproj`・`.vcxproj.filters` | D の hlsli・F の2つ |
| I | `Docs/Reference/08-Rendering.md`・`15-ParticleTrail.md` | 表と注意 |
| J | `project/Sandbox/Resources/scenes/DissolveTest.scene.json`（新しい） | UV のあるスキン・Unlit・UV の無い棒・影・境目の粒 |

### 0.3 使い方

1. Model Renderer の **Dissolve** を開き、**Amount** を 0 → 1 に動かす（0：全部見える、1：全部消える。既定の画像なら、ほぼ一定の速さで消えていく）
2. **Edge Width**：光る境目の太さ（画像の値の幅。0 で光らない）。**Edge Color**・**Edge Intensity**：境目の色と強さ（1 より大きいとブルームで光る）
3. **Scale**：画像を UV の 0〜1 に何回並べるか（整数）
4. **Noise Texture**：模様の画像（空なら既定の雲の模様）。灰色で、暗い所から先に消える。ひび割れ・炎・六角形など、描いた絵の形で消える。一覧に出るのは **`Textures/Noise` のフォルダ**の画像だけ（ゲームの `resources/Textures/Noise/` と、エンジンの `HTTEngine/Resources/Textures/Noise/`）。模様を足すときは、そこに置いて一覧の [Refresh] を押す

### 0.5 Noise のフォルダから選ぶ（AssetType::NoiseTexture）

ふつうの Texture の欄は、`resources/` と `HTTEngine/Resources/` の下の画像を全部並べる。ノイズの欄でそれをすると、キャラの絵・UI の絵まで並んで探しにくく、間違えて色の絵を選ぶこともある。そこで、アセットの種類に **NoiseTexture** を足した。

- 番号・読み込み・保存は Texture と同じ（`TextureManager::Load` の番号。`GetAssetPath`・`LoadAsset`・拡張子の switch は、`case AssetType::Texture:` と並べて同じ処理にする）
- 違うのは探すフォルダだけ：`SearchRootsOf(NoiseTexture)` が `kNoiseTextureRoots`（`resources/Textures/Noise`・`HTTEngine/Resources/Textures/Noise`）だけを返す。一覧の上の「探す場所」の1行も、この2つを出す（`SearchRootsText(type)`）
- 保存されるのはパスなので、ほかの場所の画像をファイルに書けば、それも読める（一覧に出ないだけ）
- 型を分けたので、ほかの欄（Model Renderer の Texture など）の一覧は今までどおり全部の画像
5. 動かすのは Script（`renderer->dissolve.amount = rate;`）か、Timeline の値のトラック（component：Model Renderer、property：`dissolve`）
6. 境目から粒を出すなら：モデルの子の Particle System を Shape：Skinned Mesh・Mesh Source：Surface にして、**From Dissolve Edge** を入れる。Converge Mode を Out And Back にすると、境目から出て体へ戻る

### 0.4 決めたこと（ほかの案と、選ばなかった理由）

| 決めたこと | ほかの案 | 選ばなかった理由 |
|---|---|---|
| Model Renderer の項目にする（物ごと） | マテリアル（MaterialParams・読み込んだマテリアル）に置く | マテリアルはモデルのファイルの物で、同じモデルを使う全部の物が共有する。ディゾルブは「この1体がいま何割消えているか」なので物ごとの値。Color・Intensity と同じ層。Script・Timeline も Component の値を動かす |
| GPU へは `Material3dData`（b20）に足して送る | 別の定数バッファを作る | 物ごとの値は、もう tint（Color）がここで送られている。メッシュごとに1つ詰める流れ（`DrawModel`）に乗れば、ルートシグネチャ・RenderQueue を触らなくてよい。増えるのは 32 バイト |
| 模様は画像（既定の画像をエンジンの Resources に置く） | 式（Value Noise・fBm）で作る | 画像なら、絵を差し替えるだけで消え方を変えられる（ひび割れ・炎）。式は形を変えるのにコードを書く |
| 画像は今の読み込み（sRGB）のまま。シェーダーで読んだ値を sRGB に戻す | TextureManager に「数として読む（sRGB にしない）」読み込みを足す | 同じ画像を、ほかの所で色として使っても困らない。TextureManager の読み込みを2通りにしなくてよい。戻す式は1つ（1.3 節） |
| CPU の画素は、ディゾルブ側（DissolveNoise）が画像のファイルを自分で読んで持つ | TextureManager に「画素を CPU にも残す」を足す | 全部のテクスチャで画素を残すとメモリが倍になる。残す物を選ぶ仕組みを TextureManager に足すより、要る所（粒が境目を使うとき）で、要る画像だけを1回読む方が小さい |
| 画像の明るさは、画像の方で平坦化しておく（パートA） | シェーダーで最小・最大を指定して伸ばす | 伸ばすだけでは真ん中に集まったまま（1.2 節）。平坦化した画像なら Amount が一定の速さで効き、シェーダー・C++ に式が増えない |
| GPU はミップの 0 段目だけを読む（`SampleLevel`） | ふつうの `Sample`（遠いとミップの小さい段） | CPU は元の大きさの画素で計算する。遠くでミップを使うと、ぼけた値と比べることになり、境目がずれる。ミップを使わないと遠くで模様がちらつくことがあるが、模様は大きく（Scale は小さく）使うので目立たない |
| UV の上で読み、uvTransform は掛けない（元の texcoord × Scale） | ワールド座標・モデルの座標で読む／テクスチャと同じ UV | ワールドだと動くと模様が流れる。スキンのメッシュの PS には曲げた後の位置しか来ないので、モデルの座標でも腕を曲げると流れる。UV は曲げても変わらない。uvTransform（スクロール）を掛けると、テクスチャを流しただけで消える所も動く |
| 量は「しきい値をずらして」両端をきっちりにする | `n < amount` で捨て、`n < amount + 幅` を光らせる | Amount 0 でも境目の幅の分だけ光ってしまう。1.4 節の式なら、0 で何も光らず、1 で全部消える |
| 境目の光は自己発光（`surface.emissive`）に足す | 物の色（baseColor）に足す | baseColor は光の計算で掛けられて、影の所では光らなくなる。自己発光は光の後に足すので、どこでも光る |
| 粒は「表面から点を選び、画像の値を読み、境目の帯なら使う」をくり返す（最大 32 回） | 境目の三角形の表を毎フレーム作る | 量が毎フレーム変わるので、表も毎フレーム作り直しになる。くり返し選ぶなら表は今のまま。帯が細くて当たらないときは、その粒を出さない（1.6 節） |
| 粒の帯は、光る境目と同じ「しきい値〜しきい値＋幅」 | 粒用の幅の項目を足す | 光っている所と粒の出る所がずれない。幅 0（光らない）のときだけ、粒用に少しの幅（0.02）を使う |

## 1章 解説

### 1.1 ディゾルブの考え方

ピクセルごとに 0〜1 の値（ノイズ n。画像の明るさ）を1つ決めておき、「n がしきい値より小さいピクセルは描かない」。しきい値を 0 から 1 へ上げていくと、n の小さい所（画像の暗い所）から順に穴が開いていき、最後に全部消える。

```
n：  0.1  0.7  0.4  0.9  0.2
しきい値 0.3 → 0.1・0.2 の所が消える
しきい値 0.5 → 0.4 の所も消える
しきい値 1.0 → 全部消える
```

画像の明るさがなめらかに変わる（雲の模様）なら、虫食いのような**かたまり**で消える。画像がひび割れの絵なら、割れ目から崩れる。

`discard` はそのピクセルを描かない命令。色も深度も書かれないので、**不透明のまま**一部だけ消せる（奥から並べる必要が無い・深度も影も正しい）。

### 1.2 画像の準備（パートA）：平坦化

元の画像（雲の模様、512×512）を調べると：

| 見た所 | 結果 |
|---|---|
| 端のつながり | 左右の端どうし・上下の端どうしの差（平均 2.8）が、隣の画素どうしの差（2.6）とほぼ同じ → **くり返して並べても継ぎ目が出ない** |
| 明るさの幅 | 一番暗い 61・一番明るい 200（0〜255 の中で） |
| 明るさの分布 | 最小〜最大を4つに分けると、真ん中の2つに 88%（雲の模様は、たくさんの波を重ねて作るので真ん中に集まる） |

このまま使うと、Amount 0〜0.24 では何も消えず、0.78 を超えると全部消え、その間でも 0.4〜0.6 で一気に消える。

**平坦化**は、「暗い方から数えて何 % 目の画素か」を、その画素の新しい明るさにする処理。

```
新しい明るさ ＝ （その明るさより暗い画素の数 ＋ 同じ明るさの画素の数 ÷ 2）÷ 全部の画素の数 × 255
```

こうすると、どの明るさも同じくらいの数になる（4つに分けると、それぞれ約 25%）。Amount を 0.1 上げると、いつも体の約 10% が消える。**Amount が一定の速さで効く**。
並び（どこが暗くて、どこが明るいか）は変わらないので、模様の形はそのまま。

`Docs/Tasks/ModelDissolve/DissolveNoise.png` が、平坦化して灰色にした物（作ったときの手順は付録）。これを `project/Resources/Textures/Noise/DissolveNoise.png` に写す。

自分で画像を描くときも、灰色で、**暗い所から消える**ことと、Amount の効き方が明るさの分布で決まることを覚えておく。くり返して使うなら継ぎ目なしの画像にする。

### 1.3 sRGB：色の画像を「数」として読む

TextureManager は、画像を全部 **sRGB の色**として読み込む（`WIC_FLAGS_FORCE_SRGB`。テクスチャの形が `_SRGB` になる）。色の画像は、人の目に合わせて暗い所を細かく記録してあるので、光の計算の前にリニア（明るさに比例した数）へ直す必要があるから。GPU は `_SRGB` のテクスチャを読むとき、自動でリニアに直す。

ノイズの画像は色ではなく「数」なので、直されると困る。ファイルに 128（0.5）と書いてある所が、0.21 くらいで読まれてしまう。

```
リニア ＝ ((sRGB ＋ 0.055) ÷ 1.055) ^ 2.4      （0.5 → 0.214）
```

そこで、シェーダーで読んだ値を **sRGB に戻す**（逆の式）。

```
sRGB ＝ 1.055 × リニア ^ (1/2.4) − 0.055      （0.214 → 0.5。暗い所（0.0031308 以下）だけは 12.92 倍の直線）
```

これで、ファイルに書いてある数（0〜255 ÷ 255）に戻る。CPU 側はファイルを sRGB として扱わずに（`WIC_FLAGS_IGNORE_SRGB`）そのまま読むので、両方が同じ数を見る。

GPU の Linear フィルター（4つの画素を混ぜる）は、リニアに直した後で混ぜてから sRGB に戻すので、CPU の「そのまま混ぜる」とは、画素と画素の間でほんの少し違う。違うのは画素の間だけで、差も小さいので、粒の出る所が髪の毛1本分ずれるくらい。

### 1.4 両端をきっちりにする「しきい値」

素直に「n < amount を捨てる・n < amount ＋ 幅 を光らせる」とすると、Amount 0 でも n が 0〜幅 の所が光ってしまう。そこで、しきい値（cut）を幅の分だけ下からずらす。

```
cut = amount × (1 + 幅) − 幅

n < cut                → 捨てる
cut ≦ n < cut + 幅     → 境目。光の強さ = 1 − (n − cut) ÷ 幅（境目ちょうどで 1、幅だけ離れて 0）
```

| amount | cut | 見え方 |
|---|---|---|
| 0 | −幅 | n ≧ 0 なので捨てる所も無く、cut ＋ 幅 ＝ 0 なので光る所も無い（**全部見える・光らない**） |
| 0.5 | 0.5 − 幅/2 | 半分くらい消えて、境目が光る |
| 1 | 1 | n ≦ 1。n がちょうど 1（真っ白の画素）だけ残るので、`amount >= 1` のときは全部捨てる（**全部消える**） |

光の強さを Edge Color × Edge Intensity に掛けて、自己発光に足す。境目ちょうどが一番明るく、残っている側へ向かって暗くなる。

### 1.5 UV の継ぎ目・Scale・UV の無いメッシュ

**継ぎ目**：UV は、体を切り開いて平らな絵に広げた物。切った所（継ぎ目）の両側は、体の上では隣なのに、UV では離れた所にある。だから模様が継ぎ目で途切れて、線が見えることがある。

- 筒（腕・胴）をぐるっと開いた継ぎ目は、u が 1 の所と 0 の所が隣になる。画像が継ぎ目なしで、**Scale が整数**なら、`u × Scale` が u = 1 でちょうど整数になり、画像の左端と同じ所を読むのでつながる（サンプラーは WRAP＝はみ出したら反対側から読む）
- 別々の島（頭と腕など）の切れ目はつなげられない。目立つ所なら、モデルを作る側で継ぎ目を見えにくい所（脇の下・後ろ）に置く

**UV の無いメッシュ**：Texcoord が無いと、読み込みで全部の頂点が (0, 0) になる（ログに「Texcoordがない」と出る）。全部のピクセルが同じ n になるので、ある Amount でいっぺんに消える。体の上の位置から模様を作る方法もあるが、スキンのメッシュの PS には曲げた後の位置しか来ないので、動くと模様が流れる。だから UV が要る、と決める（Reference に書く）。

### 1.6 境目から粒を出す（くり返して選ぶ）

粒を出すときに要るのは「表面の点のうち、画像の値が境目の帯（cut〜cut ＋ 幅）に入っている所」。

1. 今までどおり、面積に比例して三角形を選び、その中の1点を重心座標 (wA, wB, wC) で選ぶ
2. その点の UV を、3頂点の UV を同じ重みで混ぜて作る：`uv = uvA × wA + uvB × wB + uvC × wC`
3. CPU に持っている画像の画素から、GPU と同じ読み方（1.7 節）で n を出し、帯に入っていれば使う。入っていなければ 1 に戻る（最大 32 回）

この「選んで、外れたら選び直す」やり方を**棄却法**と言う。帯に入る点の割合が p なら、平均 1/p 回で当たる。

- 平坦化した画像なら、帯に入る割合はだいたい「幅」と同じ（幅 0.08 なら約 8% → 平均 12 回くらい）
- Amount が 0 か 1 のときは境目が無いので、選ばずにすぐ「出さない」
- 32 回で当たらなければ、その粒は出さない（Rate Over Time の数より少し減る）。Edge Width が細いと減りやすい
- 1回選ぶのは3頂点を曲げて、画素を4つ読むだけ。150 粒/秒 × 最大 32 回でも小さい

境目は、Model Renderer の今の Amount・Edge Width・Scale・Noise Texture から計算する（粒の Component に同じ値を持たない。光っている所と粒の所がずれないように）。

Mesh Source が Bone のときは、骨の線には UV が無いので From Dissolve Edge では何も出ない（Inspector の説明に書く）。

### 1.7 CPU で画像を読む（パートF）

**持ち方**：画像のパス → 画素（1画素 1 バイトの灰色）・幅・高さ、の表を持つ。初めて使うときに1回だけファイルを読み、あとは表から引く。

1. `TextureManager::GetTexturePath(番号)` で、画像のパスを知る（0 なら既定の画像のパス）
2. `DirectX::LoadFromWICFile(パス, WIC_FLAGS_IGNORE_SRGB)` で読む（sRGB として扱わない＝ファイルの数そのまま）
3. `DirectX::Convert` で `DXGI_FORMAT_R8_UNORM`（赤だけ 8 ビット）に直す（png の形が何でも、1画素 1 バイトにそろう）
4. 行ごとに写す（画像の1行は、後ろに詰め物が付くことがあるので `rowPitch` ずつ進める。TextureManager の `LoadFromPixels` と同じ）

モデルに埋め込まれた画像（パスが「モデルのパス/*番号」）はファイルとして無いので読めない。そのときは1回だけ警告して、境目から出さない。ディゾルブの画像はファイルで置く。

**GPU と同じ読み方（Linear フィルター・WRAP）**：

```
p  ＝ uv × 画像の大きさ − 0.5          （画素の真ん中が整数になるようにずらす。GPU の決まり）
x0 ＝ floor(p.x)、fx ＝ p.x − x0       （左の画素と、右の画素へどれだけ寄っているか）
y0 ＝ floor(p.y)、fy ＝ p.y − y0
4つの画素 (x0, y0)・(x0+1, y0)・(x0, y0+1)・(x0+1, y0+1) を、幅・高さで割った余りで読む（WRAP）
上 ＝ Lerp(左上, 右上, fx)、下 ＝ Lerp(左下, 右下, fx)、値 ＝ Lerp(上, 下, fy)
```

「−0.5」は、GPU が画素の**真ん中**を UV で (x ＋ 0.5) ÷ 幅 の所と決めているため。ずらさないと、半画素分ずれる。

## 2章 コード

### パートA 画像

`Docs/Tasks/ModelDissolve/DissolveNoise.png` を `project/Resources/Textures/Noise/DissolveNoise.png` に写す（エンジンの Resources は、ゲームをビルドすると `HTTEngine/Resources/` に写されるので、どのゲームからも `HTTEngine/Resources/Textures/Noise/DissolveNoise.png` で読める）。

### パートB データ

#### B-1 `Graphics/Pipeline/RenderStates.h`（`MaterialParams` の後ろ）

```cpp
// ===== ディゾルブ（モデルを、ノイズの画像で一部だけ消す。物ごとの値。色はInspectorで選ぶsRGB。Rendererがリニアに直す）=====
// UV の上で画像を読み、その値が「しきい値」より小さいピクセルを捨て、残った所の境目を光らせる。読み方は DissolveNoise.h（GPU と同じ読み方）
struct DissolveParams {
	float amount = 0.0f;                    // 消えた割合（0：全部見える 1：全部消える）
	float edgeWidth = 0.05f;                // 光る境目の幅（画像の値の幅。0 で光らない）
	Vector3 edgeColor = {1.0f, 0.6f, 0.2f}; // 境目の色（sRGB）
	float edgeIntensity = 4.0f;             // 境目の明るさ（色に掛ける。1 より大きいと HDR の明るさになり、ブルームで光る）
	int scale = 1;                          // 画像を UV の 0〜1 に何回並べるか（整数にして、UV の端で模様がつながるようにする）
	uint32_t noiseTextureHandle = 0;        // 模様の画像（灰色。暗い所から消える）。0 なら kDefaultDissolveNoisePath
};

// ディゾルブの既定の画像（エンジンの Resources。明るさを平坦化してあるので、Amount がほぼ一定の速さで効く）
inline constexpr const char* kDefaultDissolveNoisePath = "HTTEngine/Resources/Textures/Noise/DissolveNoise.png";
```

#### B-2 `Components/Rendering3D/ModelRendererComponent.h`（`material` の下）

```cpp
	DissolveParams dissolve;       // 一部だけ消す（Amount 0 なら何もしない）
```

#### B-3 `Graphics/Renderer/Renderer.h` の `ModelConfig`（`overrideMaterial` の下）

```cpp
		DissolveParams dissolve;                                   // 一部だけ消す（Amount 0 なら何もしない）
```

#### B-4 `Systems/Rendering3D/ModelRenderSystem.cpp`（`config.overrideMaterial = …` の下）

```cpp
		config.dissolve = render.dissolve;
```

### パートC 定数バッファ

#### C-1 `Graphics/Pipeline/ShaderConstants.h` の `Material3dData`

変える前（最後の2行と static_assert）：

```cpp
	uint32_t emissiveTextureIndex = 0;            // 自己発光のテクスチャ（gTextures の番号。無いときは白の番号を入れる）
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive × これ × 自己発光のテクスチャ）
};
// HLSL の定数バッファは 16 バイトずつに詰めるので、並びを変えたら .hlsli も同じに直す（大きさがずれたら、ここで止まる）
static_assert(sizeof(Material3dData) == 160, "Material3dData の大きさが ModelSurface.hlsli の ModelMaterial と違います");
```

変えた後：

```cpp
	uint32_t emissiveTextureIndex = 0;            // 自己発光のテクスチャ（gTextures の番号。無いときは白の番号を入れる）
	float emissiveIntensity = 1.0f;               // 自己発光の強さ（emissive × これ × 自己発光のテクスチャ）
	// --- ディゾルブ（DissolveParams を詰めた物。Model Renderer だけが入れる。形（Primitive）は既定の 0 のまま＝消えない）---
	Vector3 dissolveEdgeColor = {0.0f, 0.0f, 0.0f}; // 境目の光（リニア。Edge Color × Edge Intensity）
	float dissolveAmount = 0.0f;                    // 消えた割合（0 なら PS は画像を読まない）
	float dissolveEdgeWidth = 0.0f;                 // 光る境目の幅
	uint32_t dissolveScale = 1;                     // 画像を並べる回数（1 以上）
	uint32_t dissolveTextureIndex = 0;              // 模様の画像（gTextures の番号）
	float dissolvePad = 0.0f;                       // 16 バイトにそろえる余り
};
// HLSL の定数バッファは 16 バイトずつに詰めるので、並びを変えたら .hlsli も同じに直す（大きさがずれたら、ここで止まる）
static_assert(sizeof(Material3dData) == 192, "Material3dData の大きさが ModelSurface.hlsli の ModelMaterial と違います");
```

16 バイトのまとまりで数えると：…`metallic・roughness・emissiveTextureIndex・emissiveIntensity`（160 まで）→ `dissolveEdgeColor（12）・dissolveAmount（4）`（176）→ `dissolveEdgeWidth・dissolveScale・dissolveTextureIndex・余り`（192）。HLSL の `float3` は後ろに4バイトの物を1つ置くと同じ 16 バイトに入るので、C++ と並びが合う。

#### C-2 `Graphics/Renderer/Renderer.h`（private の `MakeMaterial3dData` の下）

```cpp
	// ディゾルブを定数バッファに詰める（色をリニア × 強さに。画像が 0 なら既定の画像）
	static void ApplyDissolve(Material3dData& material, const DissolveParams& dissolve);
```

#### C-3 `Graphics/Renderer/Renderer.cpp`

`MakeMaterial3dData` の後ろに足す：

```cpp
// ===== ディゾルブを定数バッファに詰める =====
// 境目の色は、Model Renderer の Color・Intensity と同じく「sRGB の色 × 明るさの倍率（リニアで掛ける）」→ リニア
void Renderer::ApplyDissolve(Material3dData& material, const DissolveParams& dissolve) {
	if (dissolve.amount <= 0.0f) {
		return; // 消えない（既定の 0 のまま。画像も読まない）
	}
	const Vector4 edge = SrgbToLinear(ApplyIntensity({dissolve.edgeColor.x, dissolve.edgeColor.y, dissolve.edgeColor.z, 1.0f}, dissolve.edgeIntensity));
	material.dissolveEdgeColor = {edge.x, edge.y, edge.z};
	material.dissolveAmount = (std::min)(dissolve.amount, 1.0f);
	material.dissolveEdgeWidth = (std::max)(dissolve.edgeWidth, 0.0f);
	material.dissolveScale = static_cast<uint32_t>((std::max)(dissolve.scale, 1)); // 0 以下だと UV の端で模様がつながらない
	// 画像が選ばれていなければ既定の画像（Load は、もう読んだ物なら同じ番号を返すだけ）
	material.dissolveTextureIndex = (dissolve.noiseTextureHandle != 0) ? dissolve.noiseTextureHandle : TextureManager::Load(ToPath(kDefaultDissolveNoisePath));
}
```

`TextureManager::Load` は、もう読んだパスなら `FindLoaded` で表を引いて番号を返すだけ（ファイルは開かない）。だから毎フレーム呼んでよい。初めての1回だけ、ファイルを読んで GPU に送る（その1フレームだけ少し重い）。

`DrawModel` の中。変える前：

```cpp
			req.materialData = MakeMaterial3dData(materialValues, SrgbToLinear(config.color), config.uvTransform, config.material.alphaCutoff);
```

変えた後：

```cpp
			req.materialData = MakeMaterial3dData(materialValues, SrgbToLinear(config.color), config.uvTransform, config.material.alphaCutoff);
			ApplyDissolve(req.materialData, config.dissolve); // 一部だけ消す（物ごとの値なので、メッシュに関係なく同じ）
```

### パートD シェーダー

#### D-1 `Shader/Data/Model/DissolveNoise.hlsli.shader`（新しい）

```hlsl
#META
stage: Include
#META_END

#HLSL
// ディゾルブの画像を読む・しきい値。C++ の DissolveNoise.cpp と同じ読み方（片方を変えたら、もう片方も直す）
// gTextures・gSampler（Resources/Texture.hlsli）を使うので、その後に include する

// --- リニア → sRGB（1つの値）---
// テクスチャは sRGB の色として読み込まれ、GPU が読むときにリニアへ直す。ノイズは色ではなく数なので、ファイルの数に戻す
float DissolveLinearToSrgb(float value)
{
    return (value <= 0.0031308f) ? value * 12.92f : 1.055f * pow(value, 1.0f / 2.4f) - 0.055f;
}

// --- 画像の値（0〜1。ファイルの数そのまま）---
// ミップの 0 段目だけを読む（CPU は元の大きさの画素で計算するので、遠くでぼけた値と比べないように）
// gSampler は WRAP なので、uv × scale が 1 を超えたら反対側から読む（Scale が整数なら、UV の端で模様がつながる）
float DissolveNoise(uint textureIndex, float2 uv, uint scale)
{
    float value = gTextures[textureIndex].SampleLevel(gSampler, uv * (float)max(scale, 1u), 0.0f).r;
    return DissolveLinearToSrgb(saturate(value));
}

// --- しきい値（これより小さい値の所を捨てる）。amount 0 で −幅（何も捨てず光らない）、1 で 1 ---
float DissolveCut(float amount, float edgeWidth)
{
    return amount * (1.0f + edgeWidth) - edgeWidth;
}
#HLSL_END
```

#### D-2 `Shader/Data/Model/ModelSurface.hlsli.shader`

include を足す（`#include "Resources/Texture.hlsli"` の下）：

```hlsl
#include "DissolveNoise.hlsli"
```

`ModelMaterial` の最後（`emissiveIntensity` の下）に足す：

```hlsl
    // --- ディゾルブ（C++ の Material3dData と同じ並び）---
    float32_t3 dissolveEdgeColor; // 境目の光（リニア。Edge Color × Edge Intensity）
    float dissolveAmount;         // 消えた割合（0 なら画像を読まない）
    float dissolveEdgeWidth;      // 光る境目の幅
    uint dissolveScale;           // 画像を並べる回数
    uint dissolveTextureIndex;    // 模様の画像（gTextures の番号）
    float dissolvePad;            // 16 バイトにそろえる余り
```

コメントの「160 バイト」を「192 バイト」に直す。

`ModelSurface` に足す（`emissive` の下）：

```hlsl
    float32_t3 dissolveGlow; // ディゾルブの境目の光（リニア。emissive にも足してある。自己発光を足さない Unlit が、これだけを足す）
```

`GetModelSurface` の、切り抜き（alphaCutoff）の後ろ・`ModelSurface surface;` の前に足す：

```hlsl
    // --- ディゾルブ：UV の上で画像を読み、しきい値より小さい所を捨て、境目を光らせる ---
    // 元の texcoord で読む（uvTransform を掛けない。テクスチャを流しても、消える所は動かない）
    // 深度のパス（ModelDepth）もここを通るので、消えた所は深度・影も消える
    float dissolveEdge = 0.0f; // 境目の光の強さ（境目ちょうどで 1、幅だけ離れて 0）
    if (gMaterial.dissolveAmount > 0.0f) // 0 なら画像を読まない（物ごとに同じ値なので、分かれても遅くならない）
    {
        float noise = DissolveNoise(gMaterial.dissolveTextureIndex, texcoord, gMaterial.dissolveScale);
        float cut = DissolveCut(gMaterial.dissolveAmount, gMaterial.dissolveEdgeWidth);
        if (noise < cut || gMaterial.dissolveAmount >= 1.0f) // 1 なら真っ白の所も残さない
        {
            discard;
        }
        if (gMaterial.dissolveEdgeWidth > 0.0f)
        {
            dissolveEdge = 1.0f - saturate((noise - cut) / gMaterial.dissolveEdgeWidth);
        }
    }
```

最後の自己発光の所を、こう変える。変える前：

```hlsl
    surface.emissive = gMaterial.emissive * gMaterial.emissiveIntensity * emissiveTex;
    return surface;
```

変えた後：

```hlsl
    surface.dissolveGlow = gMaterial.dissolveEdgeColor * dissolveEdge;
    surface.emissive = gMaterial.emissive * gMaterial.emissiveIntensity * emissiveTex + surface.dissolveGlow; // 境目の光は、光の計算の後に足す（影の所でも光る）
    return surface;
```

#### D-3 `Shader/Data/Model/Unlit.PS.shader`

変える前：

```hlsl
    float32_t3 finalColor = ApplyFog(surface.baseColor, input.worldPosition); // 霧（光を使わない物にも掛ける。背景の板も、ここを通る）
```

変えた後：

```hlsl
    // Unlit は自己発光を足さない（今までと同じ）。ディゾルブの境目の光だけは足す
    float32_t3 finalColor = ApplyFog(surface.baseColor + surface.dissolveGlow, input.worldPosition); // 霧（光を使わない物にも掛ける。背景の板も、ここを通る）
```

ほかの PS（Lambert・HalfLambert・Phong・BlinnPhong・PBR）は `surface.emissive` を足しているので、直さなくてよい。ModelDepth は `GetModelSurface` の `discard` だけで足りる。

### パートE 保存・Inspector

#### E-1 `Components/EngineComponents.cpp` の `DescribeModelRenderer`（`alphaCutoff` の下）

```cpp
	// --- ディゾルブ（前のシーンには無いキーなので、読むときは既定のまま＝消えない）---
	ui.Field("dissolve", value.dissolve.amount); // Timeline の値のトラックからは、この名前で動かす
	ui.Field("dissolveEdgeWidth", value.dissolve.edgeWidth);
	ui.ColorField("dissolveEdgeColor", value.dissolve.edgeColor);
	ui.Field("dissolveEdgeIntensity", value.dissolve.edgeIntensity);
	ui.Field("dissolveScale", value.dissolve.scale);
	ui.AssetField("dissolveNoise", value.dissolve.noiseTextureHandle, AssetType::NoiseTexture); // 未選択＝既定の画像
```

#### E-2 `Editor/Inspector/ModelRendererEditor.cpp`（Material の `TreeNode` を閉じた後ろ。UV の前）

```cpp
	// --- ディゾルブ（ノイズの画像で一部だけ消す）---
	if (ImGui::TreeNode("Dissolve")) {
		DissolveParams& dissolve = render.dissolve;
		ImGui::DragFloat("Amount", &dissolve.amount, 0.005f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("消えた割合（0：全部見える 1：全部消える）。画像の暗い所から消える。UV の無いメッシュは一度に全部消える");
		ImGui::DragFloat("Edge Width", &dissolve.edgeWidth, 0.002f, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("光る境目の幅（画像の値の幅）。0 で光らない");
		ImGui::ColorEdit3("Edge Color", &dissolve.edgeColor.x);
		ImGui::SetItemTooltip("境目の色（Unlit でも光る）");
		ImGui::DragFloat("Edge Intensity", &dissolve.edgeIntensity, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("境目の明るさ（Edge Color に掛ける）。1 より大きくすると HDR の明るさになり、ブルーム（Threshold 1）で光る");
		ImGui::DragInt("Scale", &dissolve.scale, 0.05f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("画像を UV の 0〜1 に何回並べるか。整数なので、筒を開いた UV の端（u 0 と 1）で模様がつながる（継ぎ目なしの画像のとき）");
		ui.AssetField("Noise Texture", dissolve.noiseTextureHandle, AssetType::NoiseTexture,
		              Tip("模様の画像（灰色。暗い所から消える）。(none) なら既定の雲の模様。境目から粒を出すなら、モデルに埋め込みでないファイルの画像にする"));
		ImGui::TreePop();
	}
```

`ui` は関数の頭で作ってある `GetInspectorUI()` の物。Undo・Prefab の上書きは、ほかの項目と同じ仕組み（Inspector が Component の値の変化を見る）に乗るので、足す物は無い。写した後、Undo で戻ることを確かめる。

### パートF CPU で画像を読む

#### F-1 `Graphics/Model/DissolveNoise.h`（新しい）

```cpp
#pragma once
#include <cstdint>

#include "HTTEngine/Math/Vector2.h"

/// <summary>
/// モデルのディゾルブの画像を、CPU で読む（粒をディゾルブの境目から出すため）
/// <para>Shader/Data/Model/DissolveNoise.hlsli と同じ読み方（Linear・WRAP・ミップ 0 段目・ファイルの数そのまま）。片方を変えたら、もう片方も直す</para>
/// <para>画素は、画像ごとに初めて使ったときに1回だけファイルから読んで持つ（全部のテクスチャの画素を持つと重いので、使う物だけ）。Clear で捨てる</para>
/// </summary>
namespace DissolveNoise {
/// <summary>
/// UV の点の、画像の値を読む
/// </summary>
/// <param name="textureHandle">模様の画像（DissolveParams::noiseTextureHandle。0 なら既定の画像）</param>
/// <param name="uv">表面の点の UV（uvTransform を掛けない元の物）</param>
/// <param name="scale">画像を並べる回数（1 未満は 1）</param>
/// <param name="value">読んだ値（0〜1）</param>
/// <returns>読めたか（ファイルとして無い画像＝モデルに埋め込みの画像などは読めない。そのときは1回だけ警告）</returns>
bool Evaluate(uint32_t textureHandle, const Vector2& uv, int scale, float& value);

// しきい値（これより小さい値の所が消えている）。amount 0 で −幅、1 で 1
float Cut(float amount, float edgeWidth);

// 持っている画素を全部捨てる（ParticleSystem::Release から）
void Clear();
} // namespace DissolveNoise
```

#### F-2 `Graphics/Model/DissolveNoise.cpp`（新しい）

```cpp
#include "DissolveNoise.h"

#include <cmath>
#include <cstring>
#include <format>
#include <string>
#include <unordered_map>
#include <vector>

#include <externals/DirectXTex/DirectXTex.h>

#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/Pipeline/RenderStates.h"
#include "HTTEngine/Graphics/Texture/TextureManager.h"
#include "HTTEngine/Math/MathUtility.h"
#include "HTTEngine/String/ConvertString.h"

namespace {
/// <summary>
/// CPU に持つ画像1枚（灰色。1画素 1 バイト、上の行から）
/// </summary>
struct GrayImage {
	std::vector<uint8_t> pixels; // 空なら読めなかった（もう一度は読みに行かない）
	int width = 0;
	int height = 0;
};

std::unordered_map<std::string, GrayImage> images; // 画像のパス → 画素（同じ画像は1回だけ読む）

//=============================================================================
// 読み込み
//=============================================================================
// ===== ファイルから灰色の画素を読む（読めなければ pixels が空）=====
// sRGB として扱わずに読む（ファイルの数そのまま。GPU 側は sRGB に戻してから比べるので、同じ数になる）
GrayImage LoadGray(const std::string& path) {
	GrayImage result;
	DirectX::ScratchImage loaded;
	if (FAILED(DirectX::LoadFromWICFile(ToPath(path).c_str(), DirectX::WIC_FLAGS_IGNORE_SRGB, nullptr, loaded))) {
		LogManager::Warning(std::format("ディゾルブの画像を CPU で読めません（{}）。ファイルとして無い画像（モデルに埋め込みの画像など）は、境目から粒を出すのに使えません", path));
		return result;
	}
	// --- 赤だけ 8 ビットにそろえる（png が RGBA でも灰色でも、1画素 1 バイトに）---
	DirectX::ScratchImage gray;
	const DirectX::Image& source = *loaded.GetImage(0, 0, 0);
	if (FAILED(DirectX::Convert(source, DXGI_FORMAT_R8_UNORM, DirectX::TEX_FILTER_DEFAULT, DirectX::TEX_THRESHOLD_DEFAULT, gray))) {
		LogManager::Warning(std::format("ディゾルブの画像を灰色に直せません（{}）", path));
		return result;
	}
	const DirectX::Image& image = *gray.GetImage(0, 0, 0);
	result.width = static_cast<int>(image.width);
	result.height = static_cast<int>(image.height);
	result.pixels.resize(image.width * image.height);
	// 1行ずつ写す（行の後ろに詰め物が付くことがあるので、rowPitch ずつ進める）
	for (size_t y = 0; y < image.height; ++y) {
		std::memcpy(result.pixels.data() + y * image.width, image.pixels + y * image.rowPitch, image.width);
	}
	return result;
}

// ===== 画像を探し、無ければ読む =====
const GrayImage& FindOrLoad(uint32_t textureHandle) {
	const std::string path = (textureHandle != 0) ? TextureManager::GetTexturePath(textureHandle) : std::string(kDefaultDissolveNoisePath);
	auto it = images.find(path);
	if (it == images.end()) {
		it = images.emplace(path, LoadGray(path)).first; // 読めなくても空のまま入れる（毎回ファイルを開きに行かない・警告も1回）
	}
	return it->second;
}

// ===== 1画素（WRAP：はみ出したら反対側。0〜1）=====
float Texel(const GrayImage& image, int x, int y) {
	x = ((x % image.width) + image.width) % image.width; // 負も 0〜幅-1 に（% は負なら負を返すので、幅を足してもう一度）
	y = ((y % image.height) + image.height) % image.height;
	return static_cast<float>(image.pixels[static_cast<size_t>(y) * image.width + x]) / 255.0f;
}
} // namespace

//=============================================================================
// 外から使う
//=============================================================================
// ===== 画像の値（GPU の Linear フィルター・WRAP と同じ読み方）=====
bool DissolveNoise::Evaluate(uint32_t textureHandle, const Vector2& uv, int scale, float& value) {
	const GrayImage& image = FindOrLoad(textureHandle);
	if (image.pixels.empty()) {
		return false;
	}
	const float repeat = static_cast<float>((std::max)(scale, 1));
	// 画素の真ん中が整数になるようにずらす（GPU は、画素 x の真ん中を UV で (x + 0.5) ÷ 幅 の所とする）
	const float px = uv.x * repeat * static_cast<float>(image.width) - 0.5f;
	const float py = uv.y * repeat * static_cast<float>(image.height) - 0.5f;
	const float cellX = std::floor(px);
	const float cellY = std::floor(py);
	const float fx = px - cellX; // 右の画素へどれだけ寄っているか
	const float fy = py - cellY; // 下の画素へどれだけ寄っているか
	const int x = static_cast<int>(cellX);
	const int y = static_cast<int>(cellY);
	const float top = MathUtility::Lerp(Texel(image, x, y), Texel(image, x + 1, y), fx);
	const float bottom = MathUtility::Lerp(Texel(image, x, y + 1), Texel(image, x + 1, y + 1), fx);
	value = MathUtility::Lerp(top, bottom, fy);
	return true;
}

float DissolveNoise::Cut(float amount, float edgeWidth) { return amount * (1.0f + edgeWidth) - edgeWidth; }

void DissolveNoise::Clear() { images.clear(); }
```

- 画像のパスは、Load したときの文字（`resources/…`・`HTTEngine/Resources/…`）。起動するフォルダから見たパスなので、そのまま開ける
- 画像のファイルを描き直しても、CPU の画素は読み直さない（エディタで画像を変えたら、Stop → Play で粒の方も変わる。Clear は ParticleSystem::Release でだけ呼ぶので、気になれば SceneManager の切り替えでも呼ぶ。今回は入れない）

### パートG 粒（境目から出す）

#### G-1 `Systems/Effects/SkinnedMeshSampler.h`

include を足す：

```cpp
#include "HTTEngine/Graphics/Pipeline/RenderStates.h"
#include "HTTEngine/Math/Vector2.h"
```

`SamplePoint` に足す：

```cpp
	Vector2 uv = {0.0f, 0.0f}; // 表面の点の UV（3頂点の UV を、点を選んだ重心座標で混ぜた物。Bone は (0, 0)）
```

`Context` に足す（`source` の下）：

```cpp
	DissolveParams dissolve;                                 // モデルの今のディゾルブ（境目から出すとき）
```

関数を足す（`Sample` の下）：

```cpp
/// <summary>
/// モデルのディゾルブの境目（光っている帯）から1点選ぶ。表面から選んで、帯に入るまで選び直す（最大 kMaxEdgeTries 回）
/// <para>見つからなければ false（境目が狭い・Amount が 0 か 1 で境目が無い・Mesh Source が Bone・画像を CPU で読めない）。そのときは粒を出さない</para>
/// </summary>
bool SampleDissolveEdge(const Context& context, SamplePoint& out);
```

#### G-2 `Systems/Effects/SkinnedMeshSampler.cpp`

include を足す：`#include "HTTEngine/Graphics/Model/DissolveNoise.h"`

定数を足す（`kMinLengthSq` の下）：

```cpp
constexpr int kMaxEdgeTries = 32;     // 境目から選ぶときに、選び直す回数の上限（帯が狭いと当たらないので、それ以上は粘らない）
constexpr float kMinEdgeBand = 0.02f; // 境目の帯の幅の下限（Edge Width 0＝光らないときも、少しの幅から出す）
```

`SampleSurface` の重心座標の後ろ。変える前：

```cpp
	const Vector3 position = a.position * weightA + b.position * weightB + c.position * weightC;
```

変えた後：

```cpp
	const Vector3 position = a.position * weightA + b.position * weightB + c.position * weightC;
	// UV も同じ重みで混ぜる（UV は曲げても変わらないので、元の頂点の物をそのまま）
	const Vector2& uvA = mesh.vertices[mesh.indices[triangle.firstIndex]].texcoord;
	const Vector2& uvB = mesh.vertices[mesh.indices[triangle.firstIndex + 1]].texcoord;
	const Vector2& uvC = mesh.vertices[mesh.indices[triangle.firstIndex + 2]].texcoord;
	const Vector2 uv = {uvA.x * weightA + uvB.x * weightB + uvC.x * weightC, uvA.y * weightA + uvB.y * weightB + uvC.y * weightC};
```

最後の return。変える前：

```cpp
	return {TransformPoint(position, context.modelWorld), NormalizeOr(TransformNormal(normal, context.modelWorld), faceNormal)};
```

変えた後：

```cpp
	return {TransformPoint(position, context.modelWorld), NormalizeOr(TransformNormal(normal, context.modelWorld), faceNormal), uv};
```

`MakeContext` の「書き込む」に足す（`context.source = source;` の下）：

```cpp
	context.dissolve = render->dissolve; // 境目から出すとき、絵と同じ値で境目を計算する
```

`Sample` の下に足す：

```cpp
// ===== ディゾルブの境目から1点選ぶ =====
// 「表面から選ぶ → UV で画像の値を読む → 帯（しきい値〜しきい値＋幅）に入っていれば使う」をくり返す（棄却法）
// 帯に入る点の割合が p なら、平均 1/p 回で当たる。平坦化した画像なら p は帯の幅とだいたい同じ
bool SkinnedMeshSampler::SampleDissolveEdge(const Context& context, SamplePoint& out) {
	const DissolveParams& dissolve = context.dissolve;
	// 境目が無い（全部見える・全部消えた）・骨の線（UV が無い）なら選ばない
	if (context.source != ParticleMeshSource::Surface || dissolve.amount <= 0.0f || dissolve.amount >= 1.0f) {
		return false;
	}
	// 絵と同じしきい値（DissolveNoise.hlsli の DissolveCut）。帯は光っている所と同じ幅
	const float edgeWidth = (std::max)(dissolve.edgeWidth, 0.0f);
	const float cut = DissolveNoise::Cut(dissolve.amount, edgeWidth);
	const float band = (std::max)(edgeWidth, kMinEdgeBand);
	for (int i = 0; i < kMaxEdgeTries; ++i) {
		const SamplePoint point = SampleSurface(context);
		float noise = 0.0f;
		if (!DissolveNoise::Evaluate(dissolve.noiseTextureHandle, point.uv, dissolve.scale, noise)) {
			return false; // 画像を CPU で読めない（警告は1回だけ出してある）
		}
		if (cut <= noise && noise < cut + band) {
			out = point;
			return true;
		}
	}
	return false;
}
```

`SkinVertex` の `SamplePoint result = {…}` は2つだけ書いてあるが、`uv` は既定の値 (0, 0) が入るので直さなくてよい。

#### G-3 `Components/Effects/ParticleSystemComponent.h`（`surfaceOffset` の下）

```cpp
	bool fromDissolveEdge = false;        // Skinned Mesh・Surface のとき：モデルのディゾルブの境目（光っている帯）からだけ出す。境目が無い・狭いと出ない
```

#### G-4 `Systems/Effects/ParticleSystem.cpp`

include を足す：`#include "HTTEngine/Graphics/Model/DissolveNoise.h"`

`EmitParticles` の Skinned Mesh。変える前：

```cpp
		if (isSkinnedMesh) {
			const SkinnedMeshSampler::SamplePoint sample = SkinnedMeshSampler::Sample(skin);
```

変えた後：

```cpp
		if (isSkinnedMesh) {
			SkinnedMeshSampler::SamplePoint sample;
			if (component.fromDissolveEdge) {
				// 境目から選べなければ、この粒は出さない（境目が狭い・無い。continue は for の次の粒へ）
				if (!SkinnedMeshSampler::SampleDissolveEdge(skin, sample)) {
					continue;
				}
			} else {
				sample = SkinnedMeshSampler::Sample(skin);
			}
```

Inspector（`Surface Offset` の下）：

```cpp
	ui.Field("From Dissolve Edge###fromDissolveEdge", value.fromDissolveEdge,
	         Tip("Skinned Mesh・Surface のとき：モデル（Model Renderer）のディゾルブの境目からだけ出す。境目が無い（Amount 0・1）・狭いときは出ない。モデルに UV が要る"));
```

`Release`。変える前：

```cpp
	SkinnedMeshSampler::Clear(); // モデルごとの表（モデルのアドレスを持っているが、読まずに捨てるだけなので ModelManager との順番は問わない）
```

変えた後：

```cpp
	SkinnedMeshSampler::Clear(); // モデルごとの表（モデルのアドレスを持っているが、読まずに捨てるだけなので ModelManager との順番は問わない）
	DissolveNoise::Clear();      // ディゾルブの画像の画素（境目から出すときに読んだ物）
```

### パートH vcxproj

`HTTEngine.vcxproj`：

```xml
    <ClCompile Include="HTTEngine\Graphics\Model\DissolveNoise.cpp" />
```

```xml
    <ClInclude Include="HTTEngine\Graphics\Model\DissolveNoise.h" />
```

```xml
    <None Include="HTTEngine\Shader\Data\Model\DissolveNoise.hlsli.shader" />
```

`HTTEngine.vcxproj.filters`：同じ3つを、`ModelManager.cpp`・`ModelManager.h`・`ModelSurface.hlsli.shader` と同じ `<Filter>` で足す（足す前に、その3つの `<Filter>` の名前を見て合わせる）。画像（Resources）は vcxproj に入れない（props が Resources のフォルダを丸ごと写す）。

### パートI Reference

`08-Rendering.md` の Model Renderer の表に1行足す：

```
| `dissolve`（Amount・Edge Width・Edge Color・Edge Intensity・Scale・Noise Texture） | 一部だけ消す。UV の上で Noise Texture（灰色。空なら既定の雲の模様）を読み、Amount から決まるしきい値より暗い所を捨て（不透明のまま。深度・影も消える）、境目を Edge Color × Edge Intensity で光らせる（Unlit でも）。Amount 0 で全部見える・1 で全部消える。画像は暗い所から消え、明るさの分布で Amount の効き方が決まる（既定の画像は平坦化してあり、ほぼ一定の速さ）。**UV が要る**（無いと一度に全部消える）。UV の継ぎ目で模様が途切れることがある（筒を開いた u の端は、継ぎ目なしの画像と整数の Scale でつながる）。Script は `renderer->dissolve.amount = rate;`、Timeline の値のトラックは property `dissolve` |
```

`15-ParticleTrail.md` の Shape の行の項目に「From Dissolve Edge」を足し、説明の最後に「From Dissolve Edge でモデルのディゾルブの境目（光っている帯）からだけ出す（Surface だけ。境目が無い・狭いと出ない。ディゾルブの画像はファイルの物にする）」を足す。

### パートJ Sandbox `DissolveTest.scene.json`（新しい）

`SkinnedMeshParticleTest.scene.json` と `EmbeddedTextureTest.scene.json` を見本にして、エディタで作って保存する（手で書いたら、エディタで開いて読めることを確かめる）。

| Entity | 中身 | 見ること |
|---|---|---|
| Main Camera・Directional Light | 今のテストシーンと同じ | |
| A Skin Dissolve | `resources/Model/EmbeddedTexture/SimpleSkin.glb`（Animator：`Anim_0`）。Amount 0.45・Edge Width 0.08・Scale 2 | 動くスキンの上に、虫食いの穴と光る境目。曲がっても模様が流れない |
| A の子 Edge Particle | Skinned Mesh・Surface・From Dissolve Edge・Converge Mode：Out And Back・OutSine・Out Distance 0.1〜0.3・Space Local・End Color A 1 | 光る境目からだけ粒が出て、外へ出て戻る |
| B Skin Unlit | SimpleSkin。Shading Unlit・Amount 0.6 | Unlit でも境目が光る |
| C No UV | `AnimationBlendTest.glb`（UV 無し）。Amount 0.3 | 全部の値が同じなので、Amount がその値を超えた所で一度に消える（Inspector で Amount を上げて確かめる） |
| D Shadow | SimpleSkin。Amount 0.45。下に床（Primitive の箱） | 影にも穴が開く |

## 3章 確かめること

1. Debug・Development・Release の3つでビルドが通る（警告が増えていない）。シェーダーのコンパイルのエラーがログに出ていない
2. 既存のシーン（SampleScene・EmissiveTest・SkinnedMeshParticleTest）の見た目が変わっていない（Material3dData を大きくしたので、Primitive・ほかのモデルの色がずれていないか）
3. `DissolveTest` を起動して、パートJ の表のとおりに見える
4. エディタで Amount を動かして、Undo で戻る・保存して読み直すと同じ値・Timeline の値のトラック（property `dissolve`）で動く・Noise Texture を別の画像に変えると模様が変わる
5. ログ（閉じて終わるのを待ってから読む）に、読み込みの警告が出ていない

## 4章 この後

- ゲーム側の幻影は、Color の A を下げる代わりに `dissolve.amount` を動かす。境目の粒は、モデルの子に From Dissolve Edge の Particle System を置き、Play / Stop で流す
- 粒が戻る先は、出た瞬間の体の場所（ParticleOutAndBack.md の 1.5 節の限界）。境目は動いていくので、戻った所がもう消えていることがある。気になれば、寿命を短くするか、Amount を戻す向き（現れる）の演出で使う

## 付録 既定の画像の作り方

元の画像（雲の模様、512×512）から、PowerShell（System.Drawing）で作った。

1. 画素ごとに R・G・B の平均を取り、灰色にする（元は R・G・B が少しずれている画素があった）
2. 明るさごとの画素の数を数える
3. 明るさ i の新しい値 ＝ （i より暗い画素の数 ＋ i の画素の数 ÷ 2）÷ 全部の画素の数 × 255（1.2 節）
4. 灰色の png で保存する

結果：明るさを4つに分けたとき、どれも約 25%。左右・上下の端のつながりは、並びを変えていないので元のまま。
