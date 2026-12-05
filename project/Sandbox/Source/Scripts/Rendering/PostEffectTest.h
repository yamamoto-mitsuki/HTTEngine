#pragma once
#include <HTTEngine/ECS/Script.h>

//=============================================================================
// 自分のポストエフェクト（Post Effect Renderer）とレンズの上乗せの確かめ
//=============================================================================
// - Animate Weight：同じ Entity の Post Effect Renderer の Weight を、時間で 0〜1 に動かす（Script から毎フレーム Weight を書く例）
// - Radial Blur：レンズの上乗せ（addRadialBlur）を毎フレーム書く（エディタの Game ビューにも掛かるか）
// どちらも Play 中だけ動く（Update で書くので）


class PostEffectTest : public Script {
public:
	void Update() override;
	void Fields(ComponentUI& ui) override;

private:
	// ===== Inspector で変える値 =====
	bool animateWeight_ = true; // true：Weight を時間で動かす
	float weightSpeed_ = 1.5f;  // Weight の揺れの速さ（ラジアン/秒）
	float radialBlur_ = 0.0f;   // 毎フレーム書くレンズの上乗せ（addRadialBlur。0 なら書かない）

	// ===== 実行中のみ使用 =====
	float elapsedTime_ = 0.0f; // 始まってからの秒
};
