#pragma once
#include <vector>

#include <HTTEngine/ECS/Script.h>

//=============================================================================
// たくさんの Primitive の確かめ（GPU に置いた形の使い回しと、インスタンシング）
//=============================================================================
// 始まったときに、Capsule の体と Sphere の頭を Rows × Columns 体ぶん、自分の子として並べる
// 色は Color Count 通りだけにする（同じ形・同じ見た目の物は1回の描画にまとまるので、Draw Calls は「色の数 × 形の数」くらいになる）
// 毎フレーム全部を上下に揺らし、物ごとの位置がそれぞれ動くことも確かめる


class PrimitiveInstancingTest : public Script {
public:
	void Start() override;
	void Update() override;
	void Fields(ComponentUI& ui) override;

private:
	// 並べた1体（体と頭は別の Entity。親子にしないのは、体の Scale が頭に掛からないように）
	struct Member {
		GameObject body;     // 体（Capsule）
		GameObject head;     // 頭（Sphere）
		float baseY = 0.0f;  // 体の真ん中の高さ（揺らす前）
		float phase = 0.0f;  // 揺れのずれ（ラジアン。みんな同じ動きにならないように）
	};

	// ===== Inspector で変える値 =====
	int rows_ = 40;             // 奥行きの列の数
	int columns_ = 50;          // 横の数
	float spacing_ = 1.0f;      // 隣との間（m）
	float rowRise_ = 0.25f;     // 1 列奥へ行くごとに上がる高さ（m。段になった席）
	int colorCount_ = 4;        // 色の数（1〜kPaletteSize。多いほど描画の回数が増える）
	float bobHeight_ = 0.15f;   // 上下に揺れる高さ（m）
	float bobSpeed_ = 6.0f;     // 揺れの速さ（ラジアン/秒）

	// ===== 実行中のみ使用 =====
	std::vector<Member> members_; // 並べた全部
	float elapsedTime_ = 0.0f;    // 始まってからの秒
};
