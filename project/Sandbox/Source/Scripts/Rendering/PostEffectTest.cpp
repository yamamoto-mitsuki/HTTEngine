#include "PostEffectTest.h"

#include <cmath>

#include <HTTEngine/Components/Rendering3D/PostEffectRendererComponent.h>
#include <HTTEngine/Graphics/Renderer/SceneRenderer.h>
#include <HTTEngine/Time/EngineTime.h>

SCRIPT(PostEffectTest, "Rendering"); // クラス名が保存の名前なので後から変えない


//=============================================================================
// 毎フレーム
//=============================================================================
void PostEffectTest::Update() {
	elapsedTime_ += Time::GetDeltaTime();

	// --- Weight を時間で動かす（0〜1 を行き来する）---
	if (animateWeight_) {
		if (PostEffectRendererComponent* effect = GetComponent<PostEffectRendererComponent>()) {
			effect->weight = 0.5f + 0.5f * std::sin(elapsedTime_ * weightSpeed_);
		}
	}

	// --- レンズの上乗せを毎フレーム書く（書くのをやめると、次のフレームで 0 に戻る）---
	if (radialBlur_ > 0.0f) {
		if (PostProcess* post = SceneRenderer::GetPost()) {
			post->GetLensPass().addRadialBlur = radialBlur_;
		}
	}
}


//=============================================================================
// Inspector
//=============================================================================
void PostEffectTest::Fields(ComponentUI& ui) {
	ui.Field("Animate Weight", animateWeight_, Tip("入れると、同じ Entity の Post Effect Renderer の Weight を時間で 0〜1 に動かす（Play 中だけ）"));
	ui.Field("Weight Speed", weightSpeed_, AtLeast(0.0f).Tip("Weight の揺れの速さ（ラジアン/秒）"));
	ui.Field("Radial Blur", radialBlur_, AtLeast(0.0f).Tip("毎フレーム書くレンズの上乗せ（addRadialBlur）。0 なら書かない。0.1 で強め（Play 中だけ）"));
}
