参考：
- Unity の Particle System の Velocity over Lifetime（寿命の割合で動きを決めるモジュール）：https://docs.unity3d.com/Manual/PartSysVelOverLifeModule.html
- イージングの式の一覧（OutSine・OutQuad などの形）：https://easings.net/ja
- 前の md：`Docs/Tasks/SkinnedMeshParticle.md`（Shape：Skinned Mesh・Surface Offset・Converge と表面の関係）
- この作業のきっかけ：ゲーム側で、粒が体の表面から外へ出て、また体へ戻ってくる演出をしたい（この後のディゾルブと合わせて使う）

# パーティクルが「外へ出て、出た所へ戻る」動き（Converge Mode：Out And Back）

Particle System の **Converge**（bool）を **Converge Mode**（enum：None・To Center・Out And Back）にする。
**Out And Back** は、1つの粒が寿命の中で「出た所 → 外 → 出た所」と動き、寿命の終わりにちょうど出た所へ戻る。

- **パートA Component**（`Components/Effects/ParticleSystemComponent.h`）：enum `ParticleConvergeMode` を足し、`bool converge` を `convergeMode` にする。`outDistance` を足す
- **パートB ParticleSystem**（`Systems/Effects/ParticleSystem.cpp`）：粒に `outVector` を足す・山の高さの関数・動かす所・描く所（Align To Velocity）・Inspector
- **パートC Reference**（`Docs/Reference/15-ParticleTrail.md`）：表と注意
- **パートD Sandbox のテストシーン**（`SkinnedMeshParticleTest.scene.json`）：古い `"converge": true` を直し、Out And Back の Entity を2つ足す

**A → B の順に写す。** A だけ写した所では、B の `component.converge` が無くなってビルドが通らない（A と B は続けて写す）。ファイルは足さないので、vcxproj は触らない。

## 0章 全体の形

### 0.1 何が困っていたか

1. **Script からは粒を1つずつ動かせない**：ParticleSystem の窓口は `Play`・`Stop`・`Emit`・`IsAlive` だけ。粒の列はシステムの中にあり、ゲームから「この粒を戻す」とは言えない（言えるようにすると、粒の並び・寿命の持ち主がゲームとエンジンに分かれる）
2. **途中で Converge を入れると、粒がワープする**：Converge の位置は、毎フレーム `Lerp(startPosition, center, 年の割合)` で**計算し直す**。速さで動いてきた途中の位置は使わないので、Converge を入れた瞬間に、出た所と中心の間の「年の割合の所」へ飛ぶ
3. **だから、1つの粒の寿命の中に「行って戻る」を入れる**：粒が出るときに、行って戻るまでを全部決めておけば、途中で何も切り替えなくてよい

### 0.2 作る物・直す物

| パート | ファイル | すること |
|---|---|---|
| A | `Components/Effects/ParticleSystemComponent.h` | enum `ParticleConvergeMode`（None・ToCenter・OutAndBack）と EnumTips。`bool converge` → `convergeMode`。`Vector2 outDistance` |
| B | `Systems/Effects/ParticleSystem.cpp` | `LiveParticle::outVector`。`OutAndBackHeight`。`EmitParticles`・`UpdateEmitter`・`Draw`・`DescribeParticleSystem` |
| C | `Docs/Reference/15-ParticleTrail.md` | Over Lifetime の行・Skinned Mesh の注意 |
| D | `project/Sandbox/Resources/scenes/SkinnedMeshParticleTest.scene.json` | `"converge": true` → `"convergeMode": "ToCenter"`。E（Skinned Mesh の Out And Back）・F（Sphere の Out And Back）を足す |

変えない物：Script の窓口（`Play`・`Stop`・`Emit`・`IsAlive`）、ギズモ（出る形の線）、SkinnedMeshSampler、ParticleSpawn。

### 0.3 使い方

| Converge Mode | 動き | 使う項目 | 使わない項目 |
|---|---|---|---|
| None（既定） | 今までどおり、速さで飛ぶ | Speed・Gravity・Drag | Converge Ease・Out Distance |
| To Center | 出た所から中心（Entity の位置。Skinned Mesh なら表面の点）へ集まり、寿命の終わりにちょうど着く（今までの Converge と同じ） | Converge Ease（集まり方） | Speed・Gravity・Drag・Out Distance |
| Out And Back | 出た所から Shape の向きへ Out Distance だけ出て、寿命の終わりに出た所へ戻る | Converge Ease（山の形）・Out Distance | Speed・Gravity・Drag |

体の表面から出て戻る粒にするなら：

1. モデル（Model Renderer）の Entity の子に Particle System を置き、**Shape** を **Skinned Mesh**、**Mesh Source** を **Surface** にする
2. **Converge Mode** を **Out And Back**、**Converge Ease** を **OutSine**（なめらかな山）にする
3. **Out Distance** で、どこまで離れるかを決める（例 0.1〜0.3 m）
4. **Space** を **Local** にする（体が動いても、戻る先が体に付いていく。1.5 節）
5. **End Color** の A を 1 にする（A 0 だと戻る前に消えて、「戻った」ように見えない）

### 0.4 決めたこと（ほかの案と、選ばなかった理由）

| 決めたこと | ほかの案 | 選ばなかった理由 |
|---|---|---|
| bool を enum（Converge Mode）にする | bool `outAndBack` を別に足す | 2つの bool が両方 true のときの意味が無い。どちらか1つしか選べない物は enum にする |
| 位置は「出た所 ＋ 外向き × 距離 × 山の高さ(t)」で毎フレーム計算し直す | 速さに逆向きの力を掛けて戻す（ばね） | 寿命の終わりに**ちょうど**出た所へ着く保証が無い（行き過ぎ・届かない）。To Center と同じく、年の割合で位置を決めれば必ず着く |
| 山の形は「三角の山 × Converge Ease」 | sin(πt) を決め打ち／21章の Curve | 決め打ちだと形を変えられない。Curve は点の列（可変長）で、Component は trivially copyable でないといけない（`static_assert`）ので入らない。Ease なら既にある項目を使い回せて、OutSine で sin(πt) と同じ山になる（1.2 節） |
| 距離は新しい項目 Out Distance（Min〜Max、m） | Surface Offset／Speed の Min〜Max を使い回す | Surface Offset は1つの値で、全部の粒が同じ高さになる（体の形の殻がふくらむだけに見える）。それに「出る所」の意味がもう付いている。Speed は m/s で、距離（m）に使うと単位が合わない |
| Converge Ease を To Center と Out And Back で共有 | Out And Back 用の Ease を別に足す | モードはどちらか1つなので、2つ置くと必ず片方が使われない項目になる |
| 戻る先は「出た所」（Surface Offset 込み） | いつも表面ちょうど | 「Surface Offset ＝ 出る所」の意味を、どのモードでも変えない。表面ちょうどにしたければ 0 にする |
| 古い `"converge"` は読まない（保存の名前を `convergeMode` に変える）。使っている所はエディタで直す | 版（`SceneSerializer::kVersion`）を上げて、読むときに書き換える | 3章 |

## 1章 解説

### 1.1 なぜ「年の割合」で位置を決めるのか

普通の粒（None）は、速さを毎フレーム足して進む（**積分**）。

```
速さ ＋＝ 重力 × dt
速さ ×＝ (1 − Drag × dt)
位置 ＋＝ 速さ × dt
```

これだと、どこに着くかは「速さ・重力・Drag・寿命・フレームの長さ」で決まり、寿命の終わりにどこに居るかは前もって分からない。フレームが重くて dt が大きいと、着く所も少し変わる。

To Center と Out And Back は、位置を**年の割合 t（＝ 出てからの秒 ÷ 寿命、0〜1）だけの式**で決める。

```
To Center    ：位置 ＝ Lerp(出た所, 中心, Ease(t))
Out And Back ：位置 ＝ 出た所 ＋ outVector × 山の高さ(t)
```

t が 1 になれば、式どおり必ず中心（出た所）に居る。フレームの長さにもよらない。これが「寿命の終わりにちょうど着く」理由。
その代わり、Speed・Gravity・Drag は使えない（位置を毎フレーム上書きするので、足した速さは捨てられる）。

### 1.2 山の高さ：三角の山を Ease で曲げる

t が 0 → 0.5 → 1 と進むとき、高さが 0 → 1 → 0 になる関数がほしい。まず**三角の山**を作る。

```
rise(t) ＝ 1 − |2t − 1|
```

| t | 0 | 0.25 | 0.5 | 0.75 | 1 |
|---|---|---|---|---|---|
| 2t − 1 | −1 | −0.5 | 0 | 0.5 | 1 |
| rise | 0 | 0.5 | 1 | 0.5 | 0 |

`|2t − 1|` は「真ん中（t 0.5）からどれだけ離れているか」を 0〜1 にした物。1 から引くと、真ん中で 1・両端で 0 の三角になる。
これだと、てっぺんで急に折り返す（壁に当たって跳ね返るような動き）。そこで、rise に Ease を掛ける。

```
山の高さ(t) ＝ Ease(rise(t))
```

Ease は「0 → 1 の片道の曲げ方」。行き（t 0〜0.5）は rise が 0 → 1 と増え、帰り（t 0.5〜1）は 1 → 0 と減る。帰りは**同じ曲げ方を逆から読む**ことになるので、山はいつも左右対称になる。

よく使う Ease で、山がどんな式になるか：

| Converge Ease | 山の高さ(t) | 見え方 |
|---|---|---|
| OutSine | **sin(πt)** | なめらかな山。出るときと戻るときが速く、外でゆっくり向きを変える（いちばん自然） |
| OutQuad | **4t(1 − t)** | 投げたボールの高さ（重力だけの放物線）と同じ形。OutSine より少し尖る |
| OutCubic | 外で長く止まる山 | ぱっと出て、外でしばらく漂ってから、さっと戻る |
| Linear | 三角 | 一定の速さで出て、てっぺんで跳ね返る |
| InQuad（既定） | 尖った山 | ゆっくり出て、てっぺんで鋭く折り返す（To Center の既定のまま切り替えたときの形。Out And Back には OutSine を勧める） |
| OutBack・OutElastic | 1 を少し越える | 一度行き過ぎて、少し戻ってから折り返す（Out Distance より少し外まで出る） |

**OutSine が sin(πt) になる理由**：OutSine(u) ＝ sin(u × π/2)。

- 行き（t ≦ 0.5）：u ＝ rise ＝ 2t なので、sin(2t × π/2) ＝ **sin(πt)**
- 帰り（t ≧ 0.5）：u ＝ 2 − 2t なので、sin((2 − 2t) × π/2) ＝ sin(π − πt) ＝ **sin(πt)**（sin(π − x) ＝ sin(x)）

行きと帰りが同じ1本の式になるので、てっぺん（t 0.5）でも速さが途切れない。

**OutQuad が 4t(1 − t) になる理由**：OutQuad(u) ＝ 1 − (1 − u)²。行き u ＝ 2t を入れると 1 − (1 − 2t)² ＝ 4t − 4t² ＝ **4t(1 − t)**。帰りも u ＝ 2 − 2t で同じ式になる。
4t(1 − t) を寿命 L 秒の時刻 s（t ＝ s / L）で書くと、`高さ ＝ (4d/L)·s − (4d/L²)·s²`。これは「初めの速さ 4d/L で真上に投げ、重力 8d/L² で落ちる」ボールの高さそのもの。だから OutQuad は「放り投げて落ちてくる」ように見える。

### 1.3 outVector：行き先を、出るときに1回だけ決める

Out And Back では、粒ごとに「一番外に居るとき、出た所からどれだけずれているか」を持つ。

```
outVector ＝ 出る向き（長さ1）× Out Distance（Min〜Max の乱数）
位置      ＝ startPosition ＋ outVector × 山の高さ(t)
```

- **出るときに1回だけ決める**：毎フレーム乱数を引くと、距離がフレームごとに変わって粒が震える
- **粒ごとに距離を変える**：全部の粒が同じ高さだと、体の形の殻がふくらんで縮むだけに見える。Min〜Max の乱数にすると、近くで戻る粒と遠くまで行く粒が混ざる
- **velocity を使い回さない**：To Center・Out And Back では velocity は使わないので入れ物としては空いているが、「速さ（m/s）」の名前の所に「ずれ（m）」を入れると、読んだ人が間違える。12 バイト増えるだけなので、名前の合った置き場を足す

**出る向き**は、Speed が使う向きと同じ物（Shape が決める）。Shape ごとにこう動く。

| Shape | 出る向き | Out And Back の見え方 |
|---|---|---|
| Point | ランダムな全部の向き | 1点から全方向へ広がって、また1点へ戻る（息をするような球） |
| Sphere | 中心から外へ（From Surface なら表面から外へ） | 球の中・表面から外へふくらんで戻る |
| Circle | XY の面で、中心から外へ | 輪が広がって戻る |
| Cone | +Y を中心に Cone Angle まで開いて | 噴水のように上がって、出た所へ落ちてくる（OutQuad なら放物線） |
| Box | 中心から外へ | 箱からふくらんで戻る |
| Skinned Mesh（Surface） | 面の外向き（法線） | 体の表面から外へ出て、表面へ戻る |
| Skinned Mesh（Bone） | 骨の線から離れる向き | 骨の線から離れて、線へ戻る |

どの Shape でも決まりは1つ：「**Shape の向きへ出て、出た所へ戻る**」。Shape ごとの場合分けは要らない。

Out Distance を負にすると、内へ入って戻る（Sphere なら中心へ寄って戻る）。Speed が負なら内へ飛ぶのと同じ決まり。Skinned Mesh で負にすると体の中へ沈んで見えなくなるので、ふつうは正。

### 1.4 Skinned Mesh の出る所と戻る所（Surface Offset）

`EmitParticles` の Skinned Mesh は、前の作業でこうしてある。

```
surface   ＝ 選んだ表面の点
direction ＝ 面の外向き
position  ＝ surface ＋ direction × Surface Offset   ← 出る所（startPosition）
center    ＝ surface                                 ← To Center の集まる先
```

Out And Back の戻る先は `startPosition`（＝ position）にする。つまり、

- Surface Offset 0：表面ちょうどから出て、表面ちょうどへ戻る
- Surface Offset 0.02 など：表面から少し浮いた所から出て、そこへ戻る

粒は板（カメラを向く四角）で、表面ちょうどだと半分がメッシュに埋まって欠けることがある。気になるときは、Surface Offset を少しだけ上げる。
「Surface Offset ＝ 出る所」の意味は、None・To Center・Out And Back のどれでも変わらない。

### 1.5 World と Local（体が動くときの戻る先）

粒の `startPosition` は、出た瞬間の座標で固定される。

| Space | startPosition の座標 | 体（Entity）が動いたとき |
|---|---|---|
| World | ワールド座標 | 出た所（体が**前に居た所**）へ戻る。走っていると、粒は後ろに置いていかれて、そこへ戻る |
| Local | Particle System の Entity から見た座標 | Entity と一緒に動くので、**今の体の所**へ戻る |

体から出て体へ戻る見た目にしたいなら **Local** にする。

**残る限界：ポーズには付いていかない**。Local でも、付いていくのは Entity の Transform（移動・回転）だけで、骨の曲がり（腕を振る）には付いていかない。腕から出た粒は、出た瞬間の腕の位置（Entity から見て）へ戻る。寿命が短ければ（0.5 秒くらい）ほとんど目立たない。
本当に「今の腕」へ戻すには、粒ごとに「どの三角形の・どの重心座標か」を持ち、毎フレームその3頂点を曲げ直す必要がある（SkinnedMeshSampler に「選んだ点を今のポーズで出し直す」関数を足す）。粒の数 × 3 頂点を毎フレーム曲げるので重くなる。今回は入れず、必要になったら別の作業にする（To Center も同じ限界を持っている）。

### 1.6 Align To Velocity（進む向きに絵を向ける）

To Center・Out And Back は velocity を使わないので、`Draw` で「進む向き」を別に作る。

| Converge Mode | 進む向き |
|---|---|
| None | velocity |
| To Center | 中心 − 出た所（ずっと同じ向き） |
| Out And Back | t < 0.5 なら outVector（外へ）、それ以降は −outVector（戻る） |

Out And Back の山は左右対称で、Ease が 0〜1 の中で増えるだけの形なら、高さが増えているのは t < 0.5 の間だけ。だから「t が 0.5 より前か後か」で向きが決まる（てっぺんで絵がくるっと反転する）。
OutBack・OutElastic は山の途中で一度戻るので、その間だけ絵の向きと動きが逆になる。正しく出すなら山の傾き（微分）を計算するが、そこまではしない。

### 1.7 `continue` と `switch`

`UpdateEmitter` では、粒の for の中で `switch` を使い、To Center・Out And Back の case の最後に `continue` を書く。

- `switch` の中の `break` は **switch から**抜ける（その後の「速さで動かす」へ進む）
- `switch` の中の `continue` は **外の for の次の回**へ進む（速さで動かす所を飛ばす）

None は `break` で switch を抜け、その下の「速さで動かす」へ進む。今の `if (component.converge) { ...; continue; }` と同じ流れを、3つの値に広げただけ。

## 2章 コード

### パートA `Components/Effects/ParticleSystemComponent.h`

#### A-1 enum を足す（`ParticleSpace` の EnumTips の後ろ、`ParticleStopAction` の前）

```cpp
/// <summary>
/// 粒を、速さで飛ばすか、年の割合（寿命の何割か）で決めた所に置くか
/// <para>To Center・Out And Back は、寿命の終わりに必ず決めた所に着く（Speed・Gravity・Drag は使わない）</para>
/// </summary>
enum class ParticleConvergeMode {
	None,       // 速さで飛ぶ（Speed・Gravity・Drag を使う）
	ToCenter,   // 出た所から中心（Entity の位置。Skinned Mesh なら表面の点）へ集まり、寿命の終わりにちょうど着く
	OutAndBack, // 出た所から Shape の向きへ Out Distance だけ出て、寿命の終わりに出た所へ戻る
};

// 選択肢ごとの説明（Inspector で選択肢にマウスを乗せると出る。書き方は EnumTips.h）
constexpr auto EnumTips(ParticleConvergeMode) {
	using enum ParticleConvergeMode;
	return MakeEnumTips<ParticleConvergeMode>({
	    {None, "速さで飛ぶ（Speed・Gravity・Drag を使う）"},
	    {ToCenter, "中心（Entity の位置。Skinned Mesh なら表面）へ集まり、寿命の終わりにちょうど着く"},
	    {OutAndBack, "Shape の向きへ Out Distance だけ出て、寿命の終わりに出た所へ戻る（体から出て体へ戻る）"},
	});
}
```

#### A-2 Surface Offset のコメント（Shape の所）

変える前：

```cpp
	float surfaceOffset = 0.0f;           // Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。Converge なら、ここから表面へ集まる
```

変えた後：

```cpp
	float surfaceOffset = 0.0f;           // Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。To Center なら、ここから表面へ集まる。Out And Back なら、ここから出てここへ戻る
```

#### A-3 converge を convergeMode にし、outDistance を足す（Over Lifetime の所）

変える前：

```cpp
	bool converge = false;                        // 中心へ集まる（出た所から Entity の位置へ動き、寿命の終わりにちょうど着く。Speed・Gravity・Drag は使わない）
	Ease::Type convergeEase = Ease::Type::InQuad; // 集まり方（InQuad：だんだん速く吸い込まれる）
```

変えた後：

```cpp
	ParticleConvergeMode convergeMode = ParticleConvergeMode::None; // 速さで飛ぶか、年の割合で決めた所に置くか（To Center：中心へ集まる／Out And Back：外へ出て戻る）
	Ease::Type convergeEase = Ease::Type::InQuad; // To Center：集まり方（InQuad：だんだん速く吸い込まれる）／Out And Back：山の形（OutSine で sin の山）
	Vector2 outDistance = {0.1f, 0.3f};           // Out And Back：一番外まで出る距離（m。Min〜Max の乱数。負なら内へ入って戻る）
```

`outDistance` は Min〜Max なので「Start (Min, Max)」の仲間だが、Out And Back でしか使わないので、Converge Mode のすぐ下に置く（Inspector でも同じ並び）。

### パートB `Systems/Effects/ParticleSystem.cpp`

#### B-1 粒に outVector を足す（`LiveParticle`）

変える前：

```cpp
	Vector3 startPosition;  // 出た所（Converge のとき、ここから center へ動かす）
	Vector3 center;         // 集まる先（Converge。World なら出た瞬間の Entity の位置、Local なら Entity から見た原点）
```

変えた後：

```cpp
	Vector3 startPosition;  // 出た所（To Center・Out And Back は、ここを元に位置を決める）
	Vector3 center;         // 集まる先（To Center。World なら出た瞬間の Entity の位置、Local なら Entity から見た原点。Skinned Mesh なら表面の点）
	Vector3 outVector;      // 一番外のときの、出た所からのずれ（Out And Back。出る向き × Out Distance。position と同じ座標で）
```

#### B-2 山の高さの関数（「乱数」の大見出しの `RandomRange` の後ろに、大見出しを1つ足す）

```cpp
//=============================================================================
// 年の割合で動かす（To Center・Out And Back）
//=============================================================================
// ===== Out And Back の山の高さ（年の割合 t が 0 → 0.5 → 1 で、0 → 1 → 0）=====
// 1 - |2t - 1| は、t 0.5 で 1・両端で 0 の三角の山。それを Ease で曲げる
// Ease は 0〜1 の片道の曲げ方なので、帰りは同じ曲げ方を逆から読むことになり、山は左右対称になる
// OutSine なら sin(πt)、OutQuad なら 4t(1 - t)（投げたボールの高さ）と同じ式になる
float OutAndBackHeight(float t, Ease::Type ease) {
	const float rise = 1.0f - std::abs(2.0f * t - 1.0f);
	return Ease::Apply(rise, ease);
}
```

`std::abs` は `<cmath>` の float 版（もう include してある）。

#### B-3 出るときに outVector を決める（`EmitParticles`）

コメントの言葉だけ直す。変える前：

```cpp
		// --- 出る場所・飛ぶ向き・集まる先（Converge）---
```

```cpp
			center = surface;                                          // Converge なら、離れた所から表面へ集まる
```

変えた後：

```cpp
		// --- 出る場所・飛ぶ向き・集まる先（To Center）---
```

```cpp
			center = surface;                                          // To Center なら、離れた所から表面へ集まる
```

粒の初めの値に1行足す。変える前：

```cpp
		particle.velocity = direction * RandomRange(component.speed);
```

変えた後：

```cpp
		particle.velocity = direction * RandomRange(component.speed);
		particle.outVector = direction * RandomRange(component.outDistance); // Out And Back の一番外（距離は粒ごとに1回だけ決める。毎フレーム引くと震える）
```

`direction` は Shape の出る向き（長さ1）。World ならワールドの向き、Local なら Entity から見た向きになっているので、`outVector` も `position` と同じ座標になる。

#### B-4 動かす（`UpdateEmitter` の「1. 動かす」）

変える前：

```cpp
	for (LiveParticle& particle : emitter.particles) {
		particle.age += deltaTime;
		particle.rotation += particle.angularVelocity * deltaTime; // 回す（Converge でも回る。Drag では遅くならない）
		// --- Converge：速さは使わず、年の割合で「出た所 → 中心」の間に置く（寿命の終わりにちょうど中心。突き抜けない）---
		if (component.converge) {
			const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
			particle.position = Lerp(particle.startPosition, particle.center, Ease::Apply(t, component.convergeEase));
			continue;
		}
		particle.velocity += component.gravity * deltaTime;
```

変えた後：

```cpp
	for (LiveParticle& particle : emitter.particles) {
		particle.age += deltaTime;
		particle.rotation += particle.angularVelocity * deltaTime; // 回す（To Center・Out And Back でも回る。Drag では遅くならない）
		// --- To Center・Out And Back：速さは使わず、年の割合 t だけで位置を決める（寿命の終わりに必ず着く。フレームの長さにもよらない）---
		// case の continue は、switch ではなく外の for の次の粒へ進む（下の「速さで動かす」を飛ばす）
		const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
		switch (component.convergeMode) {
		// 出た所 → 中心
		case ParticleConvergeMode::ToCenter:
			particle.position = Lerp(particle.startPosition, particle.center, Ease::Apply(t, component.convergeEase));
			continue;
		// 出た所 → 外 → 出た所
		case ParticleConvergeMode::OutAndBack:
			particle.position = particle.startPosition + particle.outVector * OutAndBackHeight(t, component.convergeEase);
			continue;
		// 速さで飛ぶ（switch を抜けて、下で動かす）
		case ParticleConvergeMode::None:
		default:
			break;
		}
		particle.velocity += component.gravity * deltaTime;
```

#### B-5 描く（`Draw` の Align To Velocity）

変える前：

```cpp
			if (component->alignToVelocity) {
				// Converge は速さを使わないので、出た所から中心への向き
				direction = component->converge ? (particle.center - particle.startPosition) : particle.velocity;
				if (isLocal) {
```

変えた後：

```cpp
			if (component->alignToVelocity) {
				switch (component->convergeMode) {
				// To Center は速さを使わないので、出た所から中心への向き
				case ParticleConvergeMode::ToCenter:
					direction = particle.center - particle.startPosition;
					break;
				// Out And Back は、山のてっぺん（t 0.5）までは外へ、その後は戻る向き（左右対称の山なので、t だけで分かる）
				case ParticleConvergeMode::OutAndBack:
					direction = (t < 0.5f) ? particle.outVector : -particle.outVector;
					break;
				// 速さで飛ぶ物は、今の速さの向き
				case ParticleConvergeMode::None:
				default:
					direction = particle.velocity;
					break;
				}
				if (isLocal) {
```

`t` は、この少し上（大きさと色の所）で計算済みの物をそのまま使う。

#### B-6 Inspector（`DescribeParticleSystem`）

Surface Offset。変える前：

```cpp
	ui.Field("Surface Offset###surfaceOffset", value.surfaceOffset, AtLeast(0.0f).Tip("Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。Converge と合わせると、離れた所から体へ集まる"));
```

変えた後：

```cpp
	ui.Field("Surface Offset###surfaceOffset", value.surfaceOffset, AtLeast(0.0f).Tip("Skinned Mesh のとき：表面（骨の線）から外へ離して出す距離（m）。To Center なら離れた所から体へ集まる。Out And Back なら、ここから出てここへ戻る"));
```

Speed（使わないモードを書き足す）。変える前：

```cpp
	ui.Field("Speed###speed", value.speed, Tip("Shape の向きへの速さ（m/s）。負なら内へ（吸い込む）"));
```

変えた後：

```cpp
	ui.Field("Speed###speed", value.speed, Tip("Shape の向きへの速さ（m/s）。負なら内へ（吸い込む）。Converge Mode が To Center・Out And Back なら使わない"));
```

Converge。変える前：

```cpp
	ui.Field("Converge###converge", value.converge, Tip("中心（Entity の位置）へ集まる。寿命の終わりにちょうど着く（Speed・Gravity・Drag は使わない）。Shape の From Surface と合わせると、輪・球の表面から吸い込まれる"));
	ui.Field("Converge Ease###convergeEase", value.convergeEase, Tip("中心へ集まるときの速さの変わり方"));
```

変えた後：

```cpp
	ui.Field("Converge Mode###convergeMode", value.convergeMode,
	         Tip("速さで飛ぶか、年の割合で決めた所に置くか。To Center：中心（Entity の位置）へ集まり、寿命の終わりにちょうど着く（From Surface と合わせると輪・球の表面から吸い込まれる）。"
	             "Out And Back：Shape の向きへ Out Distance だけ出て、寿命の終わりに出た所へ戻る。どちらも Speed・Gravity・Drag は使わない"));
	ui.Field("Converge Ease###convergeEase", value.convergeEase,
	         Tip("To Center：中心へ集まるときの速さの変わり方。Out And Back：山の形（OutSine：なめらかな山／OutQuad：投げたボール／OutCubic：外でしばらく漂う／Linear：てっぺんで跳ね返る）"));
	ui.Field("Out Distance###outDistance", value.outDistance, Tip("Out And Back：一番外まで出る距離（m）。左と右の間でランダム。負なら内へ入って戻る。戻る前に消えないよう、End Color の A は 1 にしておく"));
```

Align To Velocity。変える前：

```cpp
	ui.Field("Align To Velocity###alignToVelocity", value.alignToVelocity, Tip("絵の右（+X）を、画面の上で進む向きに向ける（Start Rotation はそこから足す）。Converge なら中心の方へ"));
```

変えた後：

```cpp
	ui.Field("Align To Velocity###alignToVelocity", value.alignToVelocity, Tip("絵の右（+X）を、画面の上で進む向きに向ける（Start Rotation はそこから足す）。To Center なら中心の方へ。Out And Back なら行きは外へ、帰りは戻る向きへ"));
```

### パートC `Docs/Reference/15-ParticleTrail.md`

Over Lifetime の行（15行目）を、こう書き換える。

```
| Over Lifetime | Gravity・Drag・End Size Rate・End Color・Ease・Converge Mode・Converge Ease・Out Distance | 加速（m/s²）／1秒あたりの減速の割合／最後の大きさ（初めに掛ける。0 で縮んで消える）／最後の色（初めに掛ける。A 0 でフェードアウト）／大きさと色の変わり方／**Converge Mode**：None（速さで飛ぶ）・To Center（中心＝Entity の位置へ集まり、寿命の終わりにちょうど着く。From Surface と合わせると輪・球の表面から吸い込まれる）・Out And Back（Shape の向きへ Out Distance 出て、寿命の終わりに出た所へ戻る）。To Center・Out And Back は Speed・Gravity・Drag を使わない／To Center の集まり方・Out And Back の山の形（OutSine：なめらかな山）／Out And Back の一番外までの距離（m。Min〜Max） |
```

Skinned Mesh の注意（35行目）の「Converge にすると、Surface Offset 離れた所から体の表面へ集まる。」を、こう書き換える。

```
Converge Mode を To Center にすると、Surface Offset 離れた所から体の表面へ集まる。Out And Back にすると、表面（から Surface Offset の所）から外へ出て、そこへ戻る（体から出て体へ戻すなら Space を Local に。World だと、体が動いても前に居た所へ戻る）。
```

### パートD Sandbox のテストシーン

`project/Sandbox/Resources/scenes/SkinnedMeshParticleTest.scene.json` を直す。手で直したら、エディタで開いて読めること（警告が出ないこと）を確かめる。

#### D-1 古い converge を直す（「Converge Particle」）

変える前：

```json
					"converge": true,
```

変えた後：

```json
					"convergeMode": "ToCenter",
```

#### D-2 Entity を足す（"D No Model (warning)" の後ろ、`entities` の最後）

カメラは (0, 1.5, −9) から前を見ていて、x ±6 くらいまで写る。今は A（x −3）・B（0）・C（3）・D（上の 3）なので、E を右（x 6）、F を左（x −6）に置く。

```json
		{
			"id": 10,
			"name": "E Out And Back",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [6.0, 0.0, 0.0],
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
			"id": 11,
			"name": "Out And Back Particle",
			"parent": 10,
			"active": true,
			"components": {
				"Transform": {
					"translation": [0.0, 0.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Particle System": {
					"enabled": true,
					"playOnStart": true,
					"looping": true,
					"duration": 1.0,
					"rateOverTime": 150.0,
					"burstCount": 0,
					"maxParticles": 1024,
					"shape": "SkinnedMesh",
					"meshSource": "Surface",
					"surfaceOffset": 0.0,
					"lifetime": [0.8, 1.2],
					"size": [0.05, 0.08],
					"colorA": [1.0, 0.8, 0.3, 1.0],
					"colorB": [1.0, 1.0, 0.6, 1.0],
					"intensity": 2.0,
					"endSizeRate": 1.0,
					"endColor": [1.0, 1.0, 1.0, 1.0],
					"convergeMode": "OutAndBack",
					"convergeEase": "OutSine",
					"outDistance": [0.2, 0.5],
					"blend": "Add",
					"space": "Local"
				}
			}
		},
		{
			"id": 12,
			"name": "F Sphere Out And Back",
			"parent": 0,
			"active": true,
			"components": {
				"Transform": {
					"translation": [-6.0, 1.0, 0.0],
					"rotation": [0.0, 0.0, 0.0],
					"scale": [1.0, 1.0, 1.0]
				},
				"Particle System": {
					"enabled": true,
					"playOnStart": true,
					"looping": true,
					"duration": 1.0,
					"rateOverTime": 100.0,
					"burstCount": 0,
					"maxParticles": 1024,
					"shape": "Sphere",
					"radius": 0.3,
					"fromSurface": true,
					"lifetime": [1.0, 1.0],
					"size": [0.06, 0.06],
					"colorA": [0.3, 1.0, 0.5, 1.0],
					"colorB": [0.3, 1.0, 0.5, 1.0],
					"intensity": 2.0,
					"endSizeRate": 1.0,
					"endColor": [1.0, 1.0, 1.0, 1.0],
					"convergeMode": "OutAndBack",
					"convergeEase": "OutQuad",
					"outDistance": [0.8, 0.8],
					"alignToVelocity": true,
					"stretch": 3.0,
					"blend": "Add",
					"space": "World"
				}
			}
		}
```

D の Entity の閉じ括弧 `}` の後ろに `,` を付けるのを忘れない。

### 確かめること

1. Debug・Development・Release の3つでビルドが通る（警告が増えていない）
2. `project/Sandbox/main.cpp` の `Engine::Initialize` の最初のシーンを一時だけ `SkinnedMeshParticleTest` に変えて、Release を `project/Sandbox` を作業フォルダにして起動する（終わったら必ず戻して作り直す）
3. 画面（PowerShell の CopyFromScreen で撮る）で見ること
   - **C**（To Center）：今までどおり、離れた所から棒の表面へ吸い込まれる（Converge の置き換えで壊れていない）
   - **E**（Skinned Mesh・Out And Back）：棒の表面から出た黄色い粒が、外へ出て表面へ戻る。棒が曲がっても、出た所あたりへ戻る
   - **F**（Sphere・Out And Back・OutQuad・Align To Velocity）：緑の線が球から外へ伸び、てっぺんで向きが反転して、球の表面へ戻る
4. ウィンドウを CloseMainWindow で閉じ、終わるのを待ってから `project/Sandbox/logs` を読む。シーンの読み込みで「読む所がありません」「値の形が違う」の警告が出ていない

## 3章 前に保存したファイルとの互換

### 3.1 何が起きるか

保存の名前（`###` の後ろ）を `converge` → `convergeMode` に変えるので、前のファイルの `"converge": true / false` は**読まれなくなる**。

- 読むとき：`ファイルの項目 "converge" を読む所がありません` の警告が出る。値は初期値（None）になる
- 保存すると：`"converge"` は消え、`"convergeMode"` が書かれる

| 前のファイルの値 | 新しく読んだ値 | 見た目 |
|---|---|---|
| `"converge": false` | None（初期値） | **変わらない**（警告だけ。一度保存すれば消える） |
| `"converge": true` | None（初期値） | **変わる**（集まらずに速さで飛ぶ）。To Center に直す |

### 3.2 使っている所（2026-11-27 に grep した）

| ファイル | 値 | すること |
|---|---|---|
| HTTEngine `project/Sandbox/Resources/scenes/SkinnedMeshParticleTest.scene.json` | true | パートD-1 で `"convergeMode": "ToCenter"` に直す |
| ゲーム側の Player の Prefab | false | 見た目は変わらない。エンジンを上げた後、エディタで開いて保存すれば警告が消える |

Script のコードで `converge` を触っている所は無い（Component の値を書き換える Script があれば、ビルドで止まるので分かる）。

### 3.3 版を上げて読み替える案を選ばなかった理由

`SceneSerializer::kVersion` を 6 に上げて、読むときに `"converge": true` → `"convergeMode": "ToCenter"` に書き換える案もある（`FindEntities` のコメントに、そのための場所がある）。選ばなかったのは：

1. **書き換える場所が多い**：シーンの Entity の中身だけでなく、Prefab のファイル、Prefab を置いた所ごとの上書き（`overrides`）にも `converge` が出てくる。今の `FindEntities` は const の JSON を返すだけで、書き換えの仕組みがまだ無い。1つの項目のために、その仕組みを作ることになる
2. **true のファイルが1つしか無い**：直すのは Sandbox のシーン1つで、ゲーム側は false（見た目が変わらない）だけ
3. **AGENTS.md の決まり**：区別しにくい名前は変えてよい（ゲーム側が直す必要が出てもよい）

項目の意味を変えることがこの先も増えるなら、そのときに「版を上げて読み替える仕組み」を作る（その作業は別にする）。

## 4章 この後（ディゾルブとの関係）

この後の作業で、Model Renderer にディゾルブ（モデルの一部だけ見える）を足し、粒をディゾルブの境目から出せるようにする予定。
Out And Back はそれと合わせて、「境目から粒が外へ出て、また体へ戻る」演出に使う。境目から出す所は Shape（出る所を選ぶ）の話で、出た後の動き（この md）とは分かれているので、ここで作った Out And Back はそのまま使える。
