参照：[AnimationPlayer.h](../../project/HTTEngine/Graphics/Animation/AnimationPlayer.h)・[AnimationPlayer.cpp](../../project/HTTEngine/Graphics/Animation/AnimationPlayer.cpp)・[Animation.h](../../project/HTTEngine/Graphics/Animation/Animation.h)・[AnimatorComponent.h](../../project/HTTEngine/Components/Animation/AnimatorComponent.h)・[AnimationSystem.h](../../project/HTTEngine/Systems/Animation/AnimationSystem.h)・[AnimationSystem.cpp](../../project/HTTEngine/Systems/Animation/AnimationSystem.cpp)・[BuiltInAttackParts.cpp](../../project/HTTEngine/AI/BuiltInAttackParts.cpp)・[Quaternion.h](../../project/HTTEngine/Math/Quaternion.h)（`Slerp`）・[23章 アニメーション](../Reference/23-Animation.md)・[25章 当たりとダメージ](../Reference/25-HitDamage.md)・前の設計 [Animation.md](Animation.md)（AN5「切り替えを滑らかに」）・[Unity の Animator の Transition Duration](https://docs.unity3d.com/Manual/class-Transition.html)・[Unity の Animator.CrossFade](https://docs.unity3d.com/ScriptReference/Animator.CrossFade.html)

# アニメーションの Blend（2つのポーズを混ぜる・切り替えを滑らかに）

ブランチ：`feature/AnimationBlend`（`develop` e8baa47 から）。**2026-11-24 ユーザーの指示で、4章のコードを本体に直接入れた（582248d。develop・master へ push、feature は消した）。TD2_2 のサブモジュールも 582248d に上げた。確かめたことは8章。**

## 1. 頼まれたこと
- アニメーションの Blend をできるようにしたい。

## 2. 今の形と、足りない物

| 所 | 今 |
|---|---|
| `AnimationPlayer` | 1つのアニメの時刻を進め、`ApplyToModel` で「サンプル（キーの補間）」と「ノードの行列にする」を**一度に**やる。行列は player の中（`nodeMatrices_`）に持つ |
| `AnimationSystem` | Entity ごとに `AnimationPlayer` を **1つだけ**持つ。Clip が変わったら `ResetPlayer` で新しいアニメを 0 秒から流す |
| 見え方 | 待機 → 走り、予備動作 → 攻撃 などの切り替えで、ポーズが**1フレームで飛ぶ** |

足りない物は2つ。
1. **ポーズ（行列にする前の、ノードごとの 大きさ・回転・位置）を取り出す所**。行列のまま混ぜると、回転が縮んだり歪んだりする。回転はクォータニオンの Slerp、大きさ・位置は Lerp で混ぜたいので、行列にする前の形が要る。
2. **切り替えのときに、前のアニメを少しの間残しておく所**。

### Blend でやりたいことは3つあり、土台は同じ

| 段階 | できること | 例 | 中身 |
|---|---|---|---|
| **1（この md）** | **切り替えを滑らかに（クロスフェード）** | 待機 → 走り、攻撃のステップの切り替え | 前のアニメのポーズから、新しいアニメのポーズへ、Blend Time 秒かけて寄せる |
| 2（後） | 値で混ぜる（Blend Tree） | 速さで歩きと走りを混ぜる | 2つ以上のアニメを同じ割合の時刻で流し、値（速さ）で割合を決めて混ぜる |
| 3（後） | 体の一部だけ（レイヤー・マスク） | 走りながら上半身だけ攻撃 | ノードごとに混ぜる割合を変える |

どれも「**ポーズを2つ作って、割合で混ぜる**」（`BlendPose`）が土台。なので、この md で土台（`AnimationPose`）を作り、その上に段階1を載せる。段階2・3は6章に設計だけ書く。

## 3. 決めたこと

| 決めること | 決めた形 | 理由 |
|---|---|---|
| ポーズの型 | `AnimationPose`（`NodePose` の並び。`ModelAsset::nodes` と同じ並び）を `Graphics/Animation/AnimationPose.h` に足す。混ぜる `BlendPose`・行列にする `BuildNodeMatrices` も同じ所 | サンプル・混ぜる・行列にするを分けておくと、段階2・3も同じ部品で組める。Graphics/Animation は素材側（Component を知らない）なので、ここに置く |
| `AnimationPlayer` の役 | 「時刻を進める＋その時刻のポーズを作る（`SamplePose`）」だけにする。`ApplyToModel`・`GetNodeMatrices`・`nodeMatrices_` は消す | 混ぜた後の行列は、player 1つの物ではなくなる。行列は Entity ごとに `AnimationSystem` が持つ（今の `GetNodeMatrices` の呼び手は `AnimationSystem` だけ） |
| 動かないノード | `NodePose::isAnimated` が false なら、行列はモデルに入っている `localMatrix` をそのまま使う（今と同じ）。ただし最初の形の S・R・T は全部のノードで覚える | 片方のアニメだけが動かすノードは、もう片方の「最初の形」から混ぜる。どちらも動かさないノードは、分解して戻すと誤差が出るので行列のまま |
| 混ぜ方 | 回転は `Slerp`（遠回りしないように、内積が負なら反対へ。今の `Slerp` がやっている）、大きさ・位置は `Lerp`。割合は経過秒 ÷ Blend Time（まっすぐ） | Unity の Transition と同じ。カーブで混ぜたくなったら `Ease::Type` を足せる形 |
| 秒の置き場所 | Animator に **Blend Time**（秒、既定 0）を足す。ゲームから `Play`・`Restart` に秒を渡したときは、そちらを使う（Component には書かない） | 既定を 0 にするのは、前に保存したシーン（キーが無い → 既定の値）の見た目を変えないため。切り替えごとに秒を変えたい（攻撃はすぐ、待機へ戻るのはゆっくり）ので、呼ぶ側からも渡せるようにする |
| 消えていく方 | 前のアニメの `AnimationPlayer` を写して、**流し続ける** | 歩き → 走り などで、前のアニメが止まって見えない（Unity も同じ） |
| 混ぜている途中にまた切り替えた | そのとき見えている形（混ぜた後）で**止めて**、そこから新しいアニメへ混ぜる | 前のアニメを全部流し続けると、3つ・4つを混ぜることになり、持ち物が増え続ける。止めた形から混ぜても、形は飛ばない |
| 同じフレームに2回切り替えた | 2回目は、消えていく方を1回目に決めた物のままにして、秒だけ決め直す | 攻撃の部品は「`Play` → `Restart`」と同じフレームに2回呼ぶ。2回目でまた写すと、1回目で差し替えた新しいアニメを「前のアニメ」にしてしまう |
| 流し始めたフレーム | 新しいアニメは今までどおり 0 秒の形。混ぜる割合も 0 から数える（新しいアニメの時刻と、混ぜる秒をそろえる）。消えていく方は、そのフレームも進める | 「ステップに入ってから N 秒で混ぜきる」と読めるように。消えていく方を止めると、1フレームだけ止まって見える |
| 一時停止・ヒットストップ | 混ぜる秒も `deltaTime` で進めるので、止まる | アニメの時刻と同じ |
| 停止中（Editing） | 混ぜない（Inspector で Clip を選び直したら、すぐ切り替える） | Preview Time のポーズを見るため。Play / Stop の切り替えでは今までどおり一覧を捨てるので、停止中の形から混ぜることもない |
| `Stop` | 混ぜるのもやめる（最初の時刻の形がすぐ見える） | 「止めて最初の時刻に戻す」という説明どおり |
| 最初の1回 | 一度も形を作っていない（足したばかり・Play On Start）ときは混ぜない | 混ぜる元の形が無い |
| 攻撃の部品 `PlayAnimation` | **Override Blend Time**（オンなら部品の Blend Time、オフなら Animator の Blend Time）を足す | 攻撃はステップごとに混ぜる秒を変えたい（振りはすぐ・硬直から戻るのはゆっくり）。オフが既定なので、前に作った攻撃表は Animator の値（既定 0 ＝今と同じ） |
| モデルが途中で変わった | 混ぜる2つのポーズの数が違うときは、新しい方をそのまま使う | 違うモデルのノードどうしは混ぜられない |

## 4. 写経

パート A・B を写すまでは `AnimationSystem.cpp` がビルドできない（`ApplyToModel` を消すため）。A → B → C の順に写して、1回ビルドするのがおすすめ。

### パート A：ポーズの型（AnimationPose）を足す

新しいファイルを2つ作り、`HTTEngine.vcxproj` と `.vcxproj.filters` の両方に足す（パート F）。

**`project/HTTEngine/Graphics/Animation/AnimationPose.h`**（新しいファイル）
```cpp
#pragma once
#include <vector>
#include <cstdint>

#include "HTTEngine/Math/Matrix4x4.h"
#include "HTTEngine/Math/Quaternion.h"
#include "HTTEngine/Math/Vector3.h"

/// <summary>
/// ノード1つ分の形（親から見た 大きさ・回転・位置）
/// <para>行列にする前の形で持つ。行列のまま混ぜると、回転が縮んだり歪んだりするので</para>
/// </summary>
struct NodePose {
	Vector3 scale = {1.0f, 1.0f, 1.0f};     // 大きさ
	Quaternion rotate;                      // 回転
	Vector3 translate = {0.0f, 0.0f, 0.0f}; // 位置
	bool isAnimated = false;                // アニメが動かすノードか（false なら、行列はモデルに入っている物をそのまま使う。S・R・T は最初の形）
};

/// <summary>
/// 1体分のポーズ（ノードごとの形）。ModelAsset::nodes と同じ並び
/// <para>AnimationPlayer::SamplePose で作り、BlendPose で混ぜ、BuildNodeMatrices で行列にする</para>
/// </summary>
struct AnimationPose {
	std::vector<NodePose> nodes; // ModelAsset::nodes と同じ並び（空ならまだ作っていない）
};

/// <summary>
/// 2つのポーズを混ぜる（回転は Slerp、大きさ・位置は Lerp）
/// <para>ノードの数が違う（違うモデルのポーズ）ときは、混ぜずに to をそのまま写す</para>
/// </summary>
/// <param name="weight">to の割合（0 で from そのまま、1 で to そのまま。外の値は 0〜1 に収める）</param>
/// <param name="out">混ぜた物を入れる所。from・to と同じ物は渡さない（メモリを使い回すため、呼ぶ側が持つ）</param>
void BlendPose(const AnimationPose& from, const AnimationPose& to, float weight, AnimationPose& out);

/// <summary>
/// ポーズから、ノードの行列（根からのワールド行列）を作る
/// <para>モデルが無い・ノードの数が合わないときは、out を空にする（空なら DrawModel はモデルに入っている行列を使う）</para>
/// </summary>
/// <param name="out">ModelAsset::nodes と同じ並びの行列（Renderer::ModelConfig::nodeMatrices に渡す物）</param>
void BuildNodeMatrices(uint32_t modelHandle, const AnimationPose& pose, std::vector<Matrix4x4>& out);
```

**`project/HTTEngine/Graphics/Animation/AnimationPose.cpp`**（新しいファイル）
```cpp
#include "AnimationPose.h"

#include <algorithm>

#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Graphics/Model/ModelManager.h"


//=============================================================================
// 混ぜる
//=============================================================================
void BlendPose(const AnimationPose& from, const AnimationPose& to, float weight, AnimationPose& out) {
	HTT_ASSERT_MSG(&out != &from && &out != &to, "BlendPose の out に、from・to と同じ物は渡せません");
	// 違うモデルのポーズは混ぜられない（モデルを途中で差し替えた）。新しい方をそのまま
	if (from.nodes.size() != to.nodes.size()) {
		out = to;
		return;
	}

	const float t = std::clamp(weight, 0.0f, 1.0f);
	out.nodes.resize(to.nodes.size());
	// 3つの並びを同じ番号で見るので、添字で回す
	for (size_t nodeIndex = 0; nodeIndex < to.nodes.size(); ++nodeIndex) {
		const NodePose& a = from.nodes[nodeIndex];
		const NodePose& b = to.nodes[nodeIndex];
		NodePose& result = out.nodes[nodeIndex];
		// 片方だけが動かすノードは、もう片方の「最初の形」（SamplePose が入れておく）から混ぜる
		result.scale = Lerp(a.scale, b.scale, t);
		result.rotate = Slerp(a.rotate, b.rotate, t); // 遠回りしないように、Slerp の中で向きをそろえる
		result.translate = Lerp(a.translate, b.translate, t);
		result.isAnimated = a.isAnimated || b.isAnimated;
	}
}


//=============================================================================
// 行列にする
//=============================================================================
void BuildNodeMatrices(uint32_t modelHandle, const AnimationPose& pose, std::vector<Matrix4x4>& out) {
	const ModelManager::ModelAsset* asset = ModelManager::GetModelAsset(modelHandle);
	if (asset == nullptr || pose.nodes.size() != asset->nodes.size()) {
		out.clear(); // 空なら DrawModel はモデルに入っている行列を使う
		return;
	}

	const std::vector<ModelManager::Node>& nodes = asset->nodes;
	out.resize(nodes.size());
	// 親の行列を使うので、番号（nodeIndex）で回す
	// LoadNode は「親を足してから子を回す」ので、親は必ず自分より前にいる
	for (size_t nodeIndex = 0; nodeIndex < nodes.size(); ++nodeIndex) {
		const ModelManager::Node& node = nodes[nodeIndex];
		const NodePose& nodePose = pose.nodes[nodeIndex];
		// --- 親から見た行列（動かないノードは、モデルに入ったまま。分解して戻すと誤差が出るので）---
		const Matrix4x4 localMatrix = nodePose.isAnimated ? MakeAffineMatrix(nodePose.scale, nodePose.rotate, nodePose.translate) : node.localMatrix;
		// --- 根からの行列（行ベクトルなので「自分 × 親」の順。LoadNode と同じ）---
		out[nodeIndex] = (node.parent == ModelManager::kInvalidNode) ? localMatrix : localMatrix * out[node.parent];
	}
}
```

### パート B：AnimationPlayer を「時刻＋ポーズを作る」だけにする

**[AnimationPlayer.h](../../project/HTTEngine/Graphics/Animation/AnimationPlayer.h)** を丸ごと置き換える。変わる所は、頭の説明・include・`ApplyToModel` → `SamplePose`・`GetNodeMatrices` と `nodeMatrices_` を消す・`NodeBinding` の説明。
```cpp
#pragma once
#include <vector>
#include <cstdint>

#include "Animation.h"
#include "HTTEngine/Graphics/Animation/AnimationPose.h"


/// <summary>
/// アニメーションを1つ再生する（今の時刻を進めて、その時刻のポーズを作る）
/// <para>1体ごとに1つ持つ。同じモデルを2体動かすなら、AnimationPlayerも2つ</para>
/// <para>使い方: Play → 毎フレーム Update → SamplePose → BuildNodeMatrices（AnimationPose.h）で行列にする</para>
/// <para>2つを混ぜるときは、2つの AnimationPlayer で SamplePose して、BlendPose で混ぜてから行列にする</para>
/// </summary>
class AnimationPlayer {
public:
	// ===== 再生の操作 =====
	/// <summary>
	/// 最初から再生する（逆に流す（SetSpeed が負）なら終わりから。速さは先に SetSpeed で決めておく）
	/// </summary>
	/// <param name="index">ファイルの中の何番目か（ふつうの0）</param>
	void Play(uint32_t animationHandle, uint32_t index = 0, bool loop = true);
	
	/// <summary>
	/// 止めて最初の時刻に戻す（アニメーションは覚えたまま。Play し直さなくても SetTime でポーズを見られる）
	/// </summary>
	void Stop();

	/// <summary>
	/// 一時停止・再開
	/// </summary>
	void SetPaused(bool paused) { isPaused_ = paused; }
		

	// ===== 毎フレーム =====
	/// <summary>
	/// 時刻を進める
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// 今の時刻のポーズ（ノードごとの 大きさ・回転・位置）を作る
	/// <para>アニメが動かさないノードは、モデルに入っている最初の形（isAnimated が false）</para>
	/// <para>モデルが無ければ outPose を空にする。Play していなければ、全部のノードが最初の形</para>
	/// </summary>
	/// <param name="outPose">入れる所（メモリを使い回すため、呼ぶ側が持つ）</param>
	void SamplePose(uint32_t modelHandle, AnimationPose& outPose);


	// ===== 取得・設定 =====
	// 再生中のアニメーション（Playしていなければ nullptr）
	const Animation* GetAnimation() const { return animation_; }

	
	// ===== ゲッター・セッター =====
	bool IsPlaying() const { return isPlaying_; }
	bool IsPaused() const { return isPaused_; }
	float GetTime() const { return time_; }
	void SetTime(float time);
	float GetSpeed() const { return speed_; }
	void SetSpeed(float speed) { speed_ = speed; }
	bool IsLoop() const { return loop_; }
	void SetLoop(bool loop) { loop_ = loop; }


private:
	// ===== ノード1つ分の「何で動かすか」 =====
	// モデルとアニメーションの組み合わせが変わったときだけ作り直す
	struct NodeBinding {
		const NodeAnimation* animation = nullptr; // このノードを動かすカーブ（無ければ nullptr=動かないノード）
		// モデルに入っている最初の形（全部のノードで覚える）
		// キーが無いカーブ（回転だけのアニメ）と、別のアニメと混ぜるとき（相手だけが動かすノード）に使う
		Vector3 scale = {1.0f, 1.0f, 1.0f};
		Quaternion rotate;
		Vector3 translate = {0.0f, 0.0f, 0.0f};
	};

	// モデルのノードとアニメーションのカーブをノード名でつなぐ
	void Bind(uint32_t modelHandle);

	// ===== 再生している物 =====
	// AnimationManager が持っている物を見ているだけ
	const Animation* animation_ = nullptr;

	// ===== 再生の状態 =====
	float time_ = 0.0f;      // 今の時刻（秒 0~duration）
	float speed_ = 1.0f;     // 速さ
	bool loop_ = true;       // ループするか
	bool isPlaying_ = false; // 再生中か
	bool isPaused_ = false;  // 一時停止中か

	// ===== ノードとカーブのつながり =====
	uint32_t boundModelHandle_ = 0;             // Bind したときのモデル（0はまだ）
	const Animation* boundAnimation_ = nullptr; // Bind したときのアニメーション
	std::vector<NodeBinding> bindings_;         // ModelAsset::nodes と同じ並び
};
```

**[AnimationPlayer.cpp](../../project/HTTEngine/Graphics/Animation/AnimationPlayer.cpp)** の「ノードの行列を作り直す」（`ApplyToModel`）を、丸ごと次に置き換える。
```cpp
// ===== 今の時刻のポーズを作る =====
void AnimationPlayer::SamplePose(uint32_t modelHandle, AnimationPose& outPose) {
	const ModelManager::ModelAsset* asset = ModelManager::GetModelAsset(modelHandle);
	if (asset == nullptr) {
		outPose.nodes.clear(); // 空なら BuildNodeMatrices も空にする → DrawModel はモデルに入っている行列を使う
		return;
	}
	// モデルかアニメーションが変わったときだけ、ノード名でつなぎ直す
	if (modelHandle != boundModelHandle_ || animation_ != boundAnimation_ || bindings_.size() != asset->nodes.size()) {
		Bind(modelHandle);
	}

	outPose.nodes.resize(bindings_.size());
	// bindings_ と outPose を同じ番号で見るので、添字で回す
	for (size_t nodeIndex = 0; nodeIndex < bindings_.size(); ++nodeIndex) {
		const NodeBinding& binding = bindings_[nodeIndex];
		NodePose& nodePose = outPose.nodes[nodeIndex];
		nodePose.isAnimated = (binding.animation != nullptr);

		// --- 動かないノード：最初の形（行列は BuildNodeMatrices がモデルに入っている物を使う）---
		if (!nodePose.isAnimated) {
			nodePose.scale = binding.scale;
			nodePose.rotate = binding.rotate;
			nodePose.translate = binding.translate;
			continue;
		}
		// --- 動くノード：今の時刻の値（キーが無いカーブは、モデルに入っていた最初の形）---
		const NodeAnimation& nodeAnimation = *binding.animation;
		nodePose.scale = nodeAnimation.scale.keyframes.empty() ? binding.scale : CalculateValue(nodeAnimation.scale, time_);
		nodePose.rotate = nodeAnimation.rotate.keyframes.empty() ? binding.rotate : CalculateValue(nodeAnimation.rotate, time_);
		nodePose.translate = nodeAnimation.translate.keyframes.empty() ? binding.translate : CalculateValue(nodeAnimation.translate, time_);
	}
}
```

同じファイルの `Bind` を丸ごと次に置き換える。変わる所は「最初の形を、動かないノードでも覚える」（アニメが無い・名前が見つからないノードも、先に覚えてから `continue` する）。
```cpp
void AnimationPlayer::Bind(uint32_t modelHandle) {
	boundModelHandle_ = modelHandle;
	boundAnimation_ = animation_;
	bindings_.clear();
	// 早期リターン
	const ModelManager::ModelAsset* asset = ModelManager::GetModelAsset(modelHandle);
	if (asset == nullptr) {
		return;
	}
	bindings_.resize(asset->nodes.size());

	for (size_t nodeIndex = 0; nodeIndex < asset->nodes.size(); ++nodeIndex) {
		const ModelManager::Node& node = asset->nodes[nodeIndex];
		NodeBinding& binding = bindings_[nodeIndex];

		// --- 最初の形を S・R・T に分けて覚えておく ---
		// 動かないノードも覚える（別のアニメと混ぜるとき、相手だけが動かすノードは、この形から混ぜる）
		const Transform initial = DecomposeAffineMatrix(node.localMatrix);
		binding.scale = initial.scale;
		binding.rotate = ExtractRotation(node.localMatrix, initial.scale);
		binding.translate = initial.translation;

		// --- このノードを動かすカーブ（無ければ動かないノード）---
		if (animation_ == nullptr) {
			continue; // Play していない：全部「動かないノード」
		}
		// 同じ名前のノードが2つ以上あるモデルでは、カーブはモデルが決めた1つ（骨の方）だけを動かす。ほかは動かないノード
		if (ModelManager::FindNodeIndex(*asset, node.name) != static_cast<uint32_t>(nodeIndex)) {
			continue;
		}
		// ノード名でカーブを探す（無ければ動かないノード）
		auto found = animation_->nodeAnimations.find(node.name);
		if (found == animation_->nodeAnimations.end()) {
			continue;
		}
		binding.animation = &found->second;
	}
}
```

### パート C：Animator に Blend Time、AnimationSystem で混ぜる

**[AnimatorComponent.h](../../project/HTTEngine/Components/Animation/AnimatorComponent.h)**。`playOnStart` の下に1行足す。
```cpp
	bool playOnStart = true;      // Playを押したとき（シーンが始まったとき）に再生する
	float blendTime = 0.0f;       // 別のアニメに切り替えるとき、前のアニメの形から混ぜていく秒（0 ならすぐ切り替える）。ゲームから Play・Restart に秒を渡したときは、そちらを使う
```
同じファイルの上の説明の「今の時刻・ノードの行列（AnimationPlayer）は持たない」は、そのままでよい（今も AnimationSystem が持つ）。

**[AnimationSystem.h](../../project/HTTEngine/Systems/Animation/AnimationSystem.h)**

include に `<optional>` を足す。
```cpp
#include <vector>
#include <optional>
#include <string_view>
```

`Play`・`Restart` を次に置き換え、`IsPlaying` の下に `IsBlending` を足す。`Stop`・`GetPlayer` の説明も直す。
```cpp
	/// <summary>
	/// アニメーションを名前で流す（毎フレーム呼んでよい）。Animator の Clip・Loop・Speed をこの値に書き換える
	/// <para>名前が違う・止まっている（ループしないアニメが最後まで行った・Stop した）→ そのアニメを最初から（前のアニメの形から blendTime 秒で混ぜる）</para>
	/// <para>同じ名前が流れている → 速さと loop だけ変える（最初には戻らない。途中で最初からにしたいときは Restart）</para>
	/// </summary>
	/// <param name="clip">アニメーションの名前（Animator の Clip と同じ名前）</param>
	/// <param name="loop">ループするか</param>
	/// <param name="speed">1 で等速（CalcSpeedToFit で「N 秒で流しきる」速さを作れる）</param>
	/// <param name="blendTime">前のアニメの形から混ぜていく秒（省くと Animator の Blend Time。0 ならすぐ切り替える）。Animator には書かない</param>
	/// <returns>流れているか（Animator が無い・その名前のアニメが無い・Entity が無効なら false）</returns>
	static bool Play(Handle<Entity> entity, std::string_view clip, bool loop, float speed = 1.0f, std::optional<float> blendTime = std::nullopt);
	// 今のアニメーション（Animator の Clip）を最初から流し直す。今見えている形から blendTime 秒で混ぜる（省くと Animator の Blend Time）
	// Animator が無い・アニメーションが未選択・ファイルに無いなら false
	static bool Restart(Handle<Entity> entity, std::optional<float> blendTime = std::nullopt);
```
```cpp
	// 止めて最初の時刻に戻す（混ぜている途中なら、混ぜるのもやめる）
	static void Stop(Handle<Entity> entity);
	// 再生中か（ループしないアニメが最後まで行ったら false）
	static bool IsPlaying(Handle<Entity> entity);
	// 前のアニメの形から混ぜている途中か
	static bool IsBlending(Handle<Entity> entity);
	// 細かい操作（SetTime・SetPauseなど）をしたい用。今流している方（混ぜている途中の、消えていく方は渡さない）。無ければ nullptr
	// 返したポインタはそのフレームの中だけ使う（Animatorを足す・消すと、一覧の場所が変わる）
	static AnimationPlayer* GetPlayer(Handle<Entity> entity);
```

**[AnimationSystem.cpp](../../project/HTTEngine/Systems/Animation/AnimationSystem.cpp)**

include に1行足す（`AnimationPlayer.h` の下）。
```cpp
#include "HTTEngine/Graphics/Animation/AnimationPlayer.h"
#include "HTTEngine/Graphics/Animation/AnimationPose.h"
```

`AnimatorState` を丸ごと置き換える。
```cpp
/// <summary>
/// Animator1つ分の実行中だけの状態（保存しない。Play / Stop で作り直すと消える）
/// </summary>
struct AnimatorState {
	Handle<Entity> entity;        // 持ち主
	uint32_t animationHandle = 0; // 再生しているアニメーションの番号
	AnimationClipName clip;       // 再生しているアニメーションの名前（Component の Clip が変わったかを見る）
	AnimationPlayer player;       // 今流しているアニメの時刻
	bool isJustStarted = false;   // 流し始めたばかり（次の Update は時刻を進めず、0 秒の形を見せる）

	// --- 混ぜる（前のアニメの形から、今のアニメの形へ）---
	AnimationPlayer blendFromPlayer; // 消えていく前のアニメ（isBlendFromPlaying の間、流し続ける）
	AnimationPose blendFromPose;     // 消えていく方の形
	bool isBlendFromPlaying = false; // blendFromPlayer を流すか（false なら blendFromPose の形で止めたまま。混ぜている途中に、また切り替えたとき）
	float blendTime = 0.0f;          // 混ぜきるまでの秒（0 なら混ぜていない）
	float blendElapsed = 0.0f;       // 混ぜ始めてからの秒

	// --- 描く形 ---
	AnimationPose targetPose;            // 今流しているアニメの形（混ぜている間だけ使う）
	AnimationPose pose;                  // 描く形（混ぜた後。次に切り替えたとき、ここから混ぜる）
	std::vector<Matrix4x4> nodeMatrices; // pose を行列にした物（ModelAsset::nodes と同じ並び。ModelRenderSystem に渡す）
};
```

`FindClip` の下、`ResetPlayer` の上に、3つの関数を足す。
```cpp
// ===== 混ぜるのをやめる（次のフレームから、今のアニメの形だけ）=====
void EndBlend(AnimatorState& animator) {
	animator.blendTime = 0.0f;
	animator.blendElapsed = 0.0f;
	animator.isBlendFromPlaying = false;
	animator.blendFromPlayer = AnimationPlayer{}; // 前のアニメを見ない
}

// ===== 今見えている形から、次のアニメへ混ぜ始める =====
// ResetPlayer が player を差し替える前に呼ぶ（今の player を、消えていく方として写すので）
void StartBlend(AnimatorState& animator, float blendTime) {
	// --- 混ぜない・まだ1回も形を作っていない（足したばかり）→ すぐ切り替える ---
	if (blendTime <= 0.0f || animator.pose.nodes.empty()) {
		EndBlend(animator);
		return;
	}

	const bool isBlending = (animator.blendTime > 0.0f);
	if (animator.isJustStarted && isBlending) {
		// --- このフレームの中で2回目の切り替え（攻撃の部品の Play → Restart など）---
		// 消えていく方は1回目に決めた物のまま（今の player は、1回目で差し替えた新しいアニメ）。秒だけ決め直す
	} else if (isBlending || animator.isJustStarted) {
		// --- 混ぜている途中に、また切り替えた・このフレームの中ですぐ切り替えた後 ---
		// 今見えている形（前のフレームに描いた形）で止めて、そこから混ぜる
		// 前のアニメを流し続けると、3つ・4つを混ぜることになる
		animator.blendFromPose = animator.pose;
		animator.isBlendFromPlaying = false;
	} else {
		// --- ふつうの切り替え ---
		// 今流しているアニメを、消えていく方として流し続ける（歩き → 走り で、前のアニメが止まって見えない）
		animator.blendFromPlayer = animator.player;
		animator.isBlendFromPlaying = true;
	}
	animator.blendTime = blendTime;
	animator.blendElapsed = 0.0f;
}

// ===== 描く形を作り、ノードの行列にする =====
// 混ぜている間は、前のアニメの形から今のアニメの形へ、経過秒 ÷ Blend Time の割合で寄せる
void UpdatePose(AnimatorState& animator, uint32_t modelHandle) {
	if (animator.blendTime <= 0.0f) {
		// --- 混ぜていない：今のアニメの形そのまま ---
		animator.player.SamplePose(modelHandle, animator.pose);
	} else {
		// --- 混ぜている ---
		animator.player.SamplePose(modelHandle, animator.targetPose);
		if (animator.isBlendFromPlaying) {
			animator.blendFromPlayer.SamplePose(modelHandle, animator.blendFromPose);
		}
		const float weight = animator.blendElapsed / animator.blendTime;
		BlendPose(animator.blendFromPose, animator.targetPose, weight, animator.pose);
		if (weight >= 1.0f) {
			EndBlend(animator); // 混ぜきった
		}
	}
	BuildNodeMatrices(modelHandle, animator.pose, animator.nodeMatrices);
}
```

`ResetPlayer` の頭の2行（説明と宣言）を次に変え、中の1行目に `StartBlend` を足す。ほかはそのまま。
```cpp
// ===== Componentで選んでいるアニメーションを最初の時刻から持ち直す =====
// AnimationSystem::Restart（ゲームから呼ぶ方）と名前がぶつかるので、こちらは ResetPlayer
// blendTime が 0 より大きければ、今見えている形から混ぜる
void ResetPlayer(AnimatorState& animator, const AnimatorComponent& component, bool play, float blendTime) {
	StartBlend(animator, blendTime); // player を差し替える前に（今の player を、消えていく方として写すので）
	animator.animationHandle = component.animationHandle;
	（ここから下は今のまま）
```

`DescribeAnimator` の `Play On Start` の下に1行足す。
```cpp
	ui.Field("Play On Start###playOnStart", value.playOnStart, Tip("Play を押したとき（シーンが始まったとき）に再生する。オフならゲームから AnimationSystem::Play・Restart"));
	ui.Field("Blend Time###blendTime", value.blendTime, AtLeast(0.0f).Drag(0.01f).Tip("別のアニメに切り替えるとき、前のアニメの形から混ぜていく秒。0 ならすぐ切り替える。停止中は混ぜない。ゲームから Play・Restart に秒を渡したときは、そちらを使う"));
```

`Update` の `ForEach` の中、「一覧から探す」の2つの `ResetPlayer` に秒を渡す。
```cpp
		// --- 一覧から探す。無ければ足す（再生中なら Play on Start）---
		AnimatorState* animator = FindAnimator(entity);
		if (animator == nullptr) {
			animators.push_back({entity});
			animator = &animators.back();
			ResetPlayer(*animator, component, isGameRunning && component.playOnStart, 0.0f); // 最初の1回は混ぜる元が無い
		} else if (component.animationHandle != animator->animationHandle || component.clip != animator->clip) {
			// Inspector・ゲームからアニメーションから選び直した → 新しい方を最初から
			// 再生中のゲームなら、再生していた・Play On Start のときは再生する（未選択から選んでときも動き出すように）
			// 停止中は混ぜない（選んだアニメの Preview Time のポーズをすぐ見せる）
			ResetPlayer(*animator, component, isGameRunning && (animator->player.IsPlaying() || component.playOnStart), isGameRunning ? component.blendTime : 0.0f);
		}
```

同じ `ForEach` の中、「--- 時刻 ---」から最後（`ApplyToModel` の if）までを、次に置き換える。
```cpp
		// --- 時刻 ---
		AnimationPlayer& player = animator->player;
		player.SetSpeed(component.speed);
		player.SetLoop(component.loop);
		if (isGameRunning) {
			// 消えていく方は、流し始めたフレームも進める（止めると、1フレームだけ止まって見える）
			if (animator->isBlendFromPlaying) {
				animator->blendFromPlayer.Update(deltaTime);
			}
			// 流し始めたフレーム（Play・Restart・Play On Start・Clip の選び直し）は進めない。0 秒の形を見せて、次のフレームから進める
			// 混ぜる秒も同じに数える（「流し始めてから Blend Time 秒で混ぜきる」）
			if (animator->isJustStarted) {
				animator->isJustStarted = false;
			} else {
				player.Update(deltaTime); // 一時停止中は deltaTime が0なので進まない
				if (animator->blendTime > 0.0f) {
					animator->blendElapsed += deltaTime;
				}
			}
		} else {
			player.SetTime(component.previewTime); // 停止中はInspectorの時刻のポーズ
		}

		// --- 描く形とノードの行列（同じEntityのModelRendererのモデル）---
		// Model Renderer が無い・モデルが未選択なら作らない
		const ModelRendererComponent* render = EntityManager::Get<ModelRendererComponent>(entity);
		if (render != nullptr && render->modelHandle != 0) {
			UpdatePose(*animator, render->modelHandle);
		}
```

`GetNodeMatrices` の最後の4行を、`nodeMatrices` を見るように変える。
```cpp
	// アニメーションを持っているか
	const AnimatorState* animator = FindAnimator(entity);
	if (animator == nullptr || animator->nodeMatrices.empty()) {
		return nullptr;
	}
	return &animator->nodeMatrices;
```

`Play` の最後の1行（`return Restart(entity);`）に秒を渡す。宣言も変える（既定の引数は .h にだけ書く）。
```cpp
bool AnimationSystem::Play(Handle<Entity> entity, std::string_view clip, bool loop, float speed, std::optional<float> blendTime) {
	（中は今のまま）
	// --- 名前が違う・止まっている：最初から（ファイルに無い名前なら、Restart が警告して false）---
	return Restart(entity, blendTime);
}
```

`Restart` の宣言と、`ResetPlayer` を呼ぶ行を変える。
```cpp
bool AnimationSystem::Restart(Handle<Entity> entity, std::optional<float> blendTime) {
	（中は今のまま）
	// 一覧に入れるので、この後のUpdateがPlay On Startでもう一度からにすることはない
	// 秒を渡されなければ Animator の Blend Time（value_or は「中身が無ければこの値」）
	AnimatorState& animator = FindOrAddAnimator(entity);
	ResetPlayer(animator, *component, true, blendTime.value_or(component->blendTime));
	return animator.player.IsPlaying();
}
```

`Stop` を置き換え、`IsPlaying` の下に `IsBlending` を足す。
```cpp
// ===== 止めて最初の時刻に戻す =====
void AnimationSystem::Stop(Handle<Entity> entity) {
	HTT_ASSERT_MSG(state != nullptr, "AnimationSystem::Initialize()を先に呼んでください");
	if (AnimatorState* animator = FindAnimator(entity)) {
		animator->player.Stop();
		EndBlend(*animator); // 止めた形（最初の時刻）をすぐ見せる
	}
}
```
```cpp
// ===== 前のアニメの形から混ぜている途中か =====
bool AnimationSystem::IsBlending(Handle<Entity> entity) {
	HTT_ASSERT_MSG(state != nullptr, "AnimationSystem::Initialize()を先に呼んでください");
	const AnimatorState* animator = FindAnimator(entity);
	return animator != nullptr && animator->blendTime > 0.0f;
}
```

### パート D：攻撃の部品 PlayAnimation に Override Blend Time

**[BuiltInAttackParts.cpp](../../project/HTTEngine/AI/BuiltInAttackParts.cpp)**

include に `<optional>` を足す。
```cpp
#include <format>
#include <string>
#include <optional>
```

`PlayAnimation` の `OnBegin`・`Fields`・持つ値を次に置き換える。
```cpp
	// ステップに入った
	void OnBegin(const AttackPartContext& context) override {
		if (clip_.Empty()) {
			return;
		}
		const Handle<Entity> self = context.self.handle;
		const std::string_view clip = clip_.View();
		const float speed = fitToStep_ ? AnimationSystem::CalcSpeedToFit(self, clip, context.stepDuration) : speed_;
		// 上書きしないなら空（Animator の Blend Time を使う）
		const std::optional<float> blendTime = overrideBlendTime_ ? std::optional<float>(blendTime_) : std::nullopt;
		AnimationSystem::Play(self, clip, loop_, speed, blendTime);
		// ループしないアニメは、前のステップ・前の攻撃と同じ名前でも頭から流す（Play は同じ名前が流れていると、速さしか変えない）
		// 同じフレームに Play と2回切り替えても、混ぜる元は前のステップのアニメのまま（AnimationSystem が見分ける）
		if (!loop_) {
			AnimationSystem::Restart(self, blendTime);
		}
	}

	void Fields(ComponentUI& ui) override {
		ui.ClipField("Clip", clip_, Tip("流すアニメーションの名前"));
		ui.Field("Loop", loop_, Tip("ループする"));
		ui.Field("Fit To Step", fitToStep_, Tip("ステップの秒数でちょうど1回流しきる速さにする"));
		ui.BeginDisabled(fitToStep_);
		ui.Field("Speed", speed_, AtLeast(0.0f).Tip("流す速さ（1で等速）"));
		ui.EndDisabled();
		ui.Field("Override Blend Time", overrideBlendTime_, Tip("オンなら下の Blend Time で、前のアニメの形から混ぜる。オフなら Animator の Blend Time"));
		ui.BeginDisabled(!overrideBlendTime_);
		ui.Field("Blend Time", blendTime_, AtLeast(0.0f).Drag(0.01f).Tip("前のアニメの形から混ぜていく秒（0 ならすぐ切り替える）。ステップの秒の中に入る"));
		ui.EndDisabled();
	}


private:
	// ===== 攻撃表で変える値 =====
	AnimationClipName clip_;         // 流すアニメーションの名前
	bool loop_ = false;              // ループするか
	bool fitToStep_ = true;          // ステップの長さに合わせるか
	float speed_ = 1.0f;             // 合わせないときの速さ
	bool overrideBlendTime_ = false; // 混ぜる秒を、Animator の Blend Time ではなく blendTime_ にするか
	float blendTime_ = 0.1f;         // 上書きするときの、混ぜる秒
};
```

### パート E：コメントの直し（AnimationPlayer::GetNodeMatrices が無くなるので）

| ファイル | 今 | こう直す |
|---|---|---|
| [Renderer.h](../../project/HTTEngine/Graphics/Renderer/Renderer.h) 57 行 | `// ノードの行列（AnimationPlayer::GetNodeMatrices）。…` | `// ノードの行列（AnimationSystem::GetNodeMatrices）。…` |
| [Renderer.cpp](../../project/HTTEngine/Graphics/Renderer/Renderer.cpp) 234 行 | `// ノードの行列: AnimationPlayerが作った物があれば…` | `// ノードの行列: AnimationSystem が作った物があれば…` |
| [ModelManager.h](../../project/HTTEngine/Graphics/Model/ModelManager.h) 129 行 | `今のノードの行列（AnimationPlayer::GetNodeMatrices）` | `今のノードの行列（AnimationSystem::GetNodeMatrices）` |
| [ModelManager.h](../../project/HTTEngine/Graphics/Model/ModelManager.h) 161 行 | `Node::worldMatrix か、AnimationPlayer が作った物` | `Node::worldMatrix か、AnimationSystem が作った物` |
| [ModelManager.cpp](../../project/HTTEngine/Graphics/Model/ModelManager.cpp) 179 行 | `// 今の骨の行列（AnimationPlayer が作ったものか、…` | `// 今の骨の行列（AnimationSystem が作ったものか、…` |

### パート F：vcxproj と filters

**`project/HTTEngine.vcxproj`**。`AnimationPlayer.cpp` の下と、`AnimationPlayer.h` の下に1行ずつ。
```xml
    <ClCompile Include="HTTEngine\Graphics\Animation\AnimationPlayer.cpp" />
    <ClCompile Include="HTTEngine\Graphics\Animation\AnimationPose.cpp" />
```
```xml
    <ClInclude Include="HTTEngine\Graphics\Animation\AnimationPlayer.h" />
    <ClInclude Include="HTTEngine\Graphics\Animation\AnimationPose.h" />
```

**`project/HTTEngine.vcxproj.filters`**。同じく `AnimationPlayer` の下に。
```xml
    <ClCompile Include="HTTEngine\Graphics\Animation\AnimationPose.cpp">
      <Filter>HTTEngine\Graphics\Animation</Filter>
    </ClCompile>
```
```xml
    <ClInclude Include="HTTEngine\Graphics\Animation\AnimationPose.h">
      <Filter>HTTEngine\Graphics\Animation</Filter>
    </ClInclude>
```

### パート G：Reference

**[23-Animation.md](../Reference/23-Animation.md)**

項目の表の `Play On Start` の下に1行足す。
```md
| Blend Time | 別のアニメに切り替えるとき、前のアニメの形から混ぜていく秒（既定 0 ＝すぐ切り替える）。停止中（Editing）は混ぜない。ゲームから `Play`・`Restart` に秒を渡したときは、そちらを使う |
```

関数の表の `Play`・`Restart`・`Stop` の行を置き換え、`IsPlaying` の下に `IsBlending` を足す。
```md
| `Play(entity, clip, loop, speed, blendTime)` | Animator の Clip・Loop・Speed をこの値に書き換えて流す。**違う名前か、止まっていれば最初から**（前のアニメの形から `blendTime` 秒で混ぜる。省くと Animator の Blend Time）。同じ名前が流れていれば、速さと loop だけ変える（最初には戻らない） |
| `Restart(entity, blendTime)` | 今のアニメを最初から流し直す（今見えている形から `blendTime` 秒で混ぜる。省くと Animator の Blend Time） |
| `Stop(entity)` | 止めて最初の時刻に戻す（混ぜるのもやめる） |
| `IsBlending(entity)` | 前のアニメの形から混ぜている途中か |
```

「ゲームから流す」の箇条書きの最後に足す。
```md
- 混ぜている間、前のアニメは流れ続ける（歩き → 走り で、前のアニメが止まって見えない）。混ぜている途中にまた切り替えたときは、そのとき見えている形で止めて、そこから混ぜる。一時停止・ヒットストップの間は、混ぜるのも止まる。
- 流し始めたフレームは混ぜる割合も 0（前のアニメの形）。`Blend Time` 秒たつと、新しいアニメの形だけになる。
```

コードの例に1つ足す。
```cpp
AnimationSystem::Play(gameObject.handle, "Run", true, 1.0f, 0.2f); // 前のアニメの形から 0.2 秒で混ぜる
```

**[25-HitDamage.md](../Reference/25-HitDamage.md)** 95 行の `PlayAnimation` の説明を次にする。
```md
- エンジンの部品：`HitboxWindow`（そのステップの間だけ子の Hitbox を予告・当たりにする）・`PlayAnimation`（ステップに入ったらアニメを流す。ステップの長さに合わせられる。Override Blend Time をオンにすると、前のステップのアニメから混ぜる秒をステップごとに決められる。オフなら Animator の Blend Time）。
```

## 5. 確認（Sandbox）

テスト用のモデルとシーンは置いてある（2026-11-24）。

- モデル：`project/Sandbox/Resources/Model/AnimationBlend/AnimationBlendTest.glb`（Blender 5.2 を `--background` で動かして作った）
  - 骨2本（`Root`：高さ 0〜1、`Tip`：1〜2）の、高さ 2 の棒。スキンあり（関節のまわり 0.6〜1.4 で重みが Root → Tip へ移る）ので、骨の混ざり方とスキンの曲がり方を一緒に見られる。
  - クリップは3つ。中の JSON で見ると、それぞれ動かすチャンネルが1つだけ入っている（書き出しで `export_optimize_animation_keep_anim_armature=False` にして、動かない骨のカーブを入れていない）。
    | クリップ | 動かす物 | 長さ |
    |---|---|---|
    | `BendLeft` | `Tip` の回転（+60 度に曲げて戻す） | 1 秒 |
    | `BendRight` | `Tip` の回転（−60 度に曲げて戻す） | 1 秒 |
    | `Up` | `Root` の位置（上へ 1 動かして戻す） | 0.5 秒 |
  - `Bend…` は `Root` を動かさず、`Up` は `Tip` を動かさない。なので `BendLeft` → `Up` で「片方のアニメだけが動かすノード」（`BlendPose` が最初の形から混ぜる所）を見られる。
- テストシーン：`project/Sandbox/Resources/scenes/AnimationBlendTest.scene.json`。同じモデルを2体並べた（左 `A Blend Time 0`、右 `B Blend Time 0.5`。どちらも `BendLeft` を Play On Start・ループ）。
  - JSON に `blendTime` を先に書いてある。パート C を写す前に開くと「ファイルの項目 "blendTime" を読む所がありません」の警告が出るが、写した後は出ない。写す前にこのシーンを保存すると `blendTime` が消えるので、保存しない。

| 何を | どうする | こうなればよい |
|---|---|---|
| 今までと同じ | Blend Time 0 の A で Play → Clip を選び直す | 今までどおり、すぐ切り替わる。前に保存したシーン（`ShadowTest`・`EmbeddedTextureTest`）も前と同じ動き |
| 混ざる | B で Play → `BendLeft` から `BendRight` へ選び直す | 0.5 秒かけて、左から右へ滑らかに曲がり直す。棒の皮（スキン）も破れない |
| 前のアニメが流れ続ける | B を `BendLeft` の途中で `BendRight` へ | 混ぜている 0.5 秒の間も、左の曲げが止まらずに動いて見える |
| 途中でまた切り替え | B で混ぜている途中（0.5 秒以内）に、もう一度 `Up` へ | 形が飛ばない（そのときの形で止まって、そこから `Up` へ寄る） |
| 片方だけが動かすノード | B を `BendLeft` → `Up` | 根が下から上へ滑らかに動き、先の骨の曲げは滑らかに戻る |
| 一時停止 | 混ぜている途中で一時停止 | 混ざる途中の形のまま止まる。再開すると続きから |
| Stop | 混ぜている途中で `AnimationSystem::Stop`（ないし Play / Stop を 10 回） | 最初の時刻の形がすぐ見える。落ちない |
| 停止中 | Stop の状態で B の Clip を選び直す・Preview Time をつまむ | 混ざらず、すぐそのポーズ |
| 攻撃の段 | `AttackStepTest` で、ステップの `PlayAnimation` の Override Blend Time をオンにして 0.1〜0.3 | ステップの切り替えで形が飛ばない。オフのステップは Animator の Blend Time（既定 0 ならすぐ） |
| 骨のギズモ | View → Skeletons をオンにして混ぜる | 骨の線も、描いている形と同じに動く（`GetNodeMatrices` を見ているので） |

## 6. この先（段階2・3。設計だけ）

この md の `AnimationPose`・`BlendPose`・`SamplePose` は、そのまま使える。

### 段階2：値で混ぜる（Blend Tree・1次元）
- 例：「速さ 0 で Idle、2 で Walk、5 で Run」と決めておき、ゲームが速さを渡すと、近い2つを割合で混ぜる。
- 2つのアニメは長さが違うので、**同じ割合の時刻**（0〜1 の進み具合）で流す（歩きと走りの足をそろえる）。`AnimationPlayer` に「割合で時刻を決める」を足す。
- 決めること：
  - 「値と Clip の組」の置き場所。Component は trivially copyable なので、`std::vector` は入れられない → `std::array<…, 8>` のような決まった数で持つか、攻撃表（`.attacktable`）のように別のファイルにするか。
  - 値の渡し方（`AnimationSystem::SetParameter(entity, "Speed", 3.0f)` のような名前の付いた値か、Animator に1つだけ持つか）。段階4（ステートマシン）でも同じ値を使うので、名前の付いた値がよさそう。
  - クロスフェード（この md）と一緒に使うときの形（Blend Tree 全体を1つの「流している物」として、その形から・その形へ混ぜる）。
  
### 段階3：体の一部だけ（レイヤー・マスク）
- 例：下半身は走り、上半身だけ攻撃。
- `BlendPose` に「ノードごとの割合」（マスク。`Spine` から下の子だけ 1、ほかは 0）を渡せる形を足す。マスクは骨の名前（根の名前）で決めて、Bind のときに番号の並びにする。
- 決めること：マスクの持ち方（骨の名前1つ＋その子全部、で足りるか）・レイヤーの数・足し算で重ねる（Additive）を入れるか。

## 7. 未解決
- 混ぜる割合はまっすぐ（線形）。カーブで混ぜたくなったら、Animator に `Ease::Type` を足す（Camera の Blend と同じ形）。
- ルートモーション（アニメで体ごと前に出る）は、混ぜても今までどおり使っていない。
- エディタ（Debug）で Inspector の Clip を選び直して混ぜる・攻撃の段（`AttackStepTest`）の Override Blend Time は、手ではまだ見ていない。

## 8. 確かめたこと（2026-11-24）
- エンジン：Debug・Release のビルドが通る（新しい警告なし）。TD2_2 も develop・master の両方で Debug・Release が通る。TD2_2 の develop の Release は起動して止まらない。
- 一時的な確認用の Script（コミットしていない）を `AnimationBlendTest` の2体に付け、Release の Sandbox で流した。0.6 秒で `BendRight`、0.85 秒で `Up`（同じフレームに `Play` → `Restart`）、1.6 秒で `Stop`。Tip の先の位置をログで見た：
  - A（Blend Time 0）：0.6 秒で x が 0.835 → −0.016 へ1フレームで飛ぶ（前と同じ）。
  - B（Blend Time 0.5）：0.835 → 0.740 → 0.585 → 0.390 … と滑らかに動く。混ぜている途中（0.85 秒）にまた切り替えても飛ばず、そのときの形から 0.5 秒で `Up` へ寄り、1.35 秒すぎに `IsBlending` が false になる。`Up` が動かさない Tip（片方だけが動かすノード）も、曲がった形から最初の形へ滑らかに戻る。
  - Stop の後は、すぐ最初の形。
- 画面を続けて撮って、A が先に曲がり直し・上がっていくのに、B は遅れて寄っていくのを見た。スキンも破れない。
