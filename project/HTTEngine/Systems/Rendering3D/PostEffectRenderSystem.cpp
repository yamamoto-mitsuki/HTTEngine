#include "PostEffectRenderSystem.h"

#include <memory>

#include "HTTEngine/Components/Rendering3D/PostEffectRendererComponent.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/Editor/Inspector/ComponentEditor.h"
#include "HTTEngine/Graphics/Renderer/Renderer.h"
#include "HTTEngine/Time/EngineTime.h"

namespace {
/// <summary>
/// PostEffectRenderSystem が持つ物（Initialize で作り、Release で消す）
/// </summary>
struct PostEffectRenderState {
	float time = 0.0f; // Shader の gPostEffect.time（起動からの秒。スロー・ポーズ・一時停止で止まらない）
};
std::unique_ptr<PostEffectRenderState> state;

//=============================================================================
// Inspector と 保存
//=============================================================================
void DescribePostEffectRenderer(ComponentUI& ui, PostEffectRendererComponent& value) {
	ui.AssetField("Material###material", value.material, AssetType::Material,
	    Tip("掛けるマテリアル（.material。Shader は #PROGRAM が category: PostEffect の物。Project の Create → Material で作る）。(none) なら掛けない"));
	ui.Field("Weight###weight", value.weight,
	    Range(0.0f, 1.0f).Tip("強さ（0 なら掛けない）。Shader の gPostEffect.weight に入り、マテリアルの Curve の横軸にもなる。Script・Timeline から毎フレーム書いて動かす"));
	ui.Field("Order###order", value.order, Tip("掛ける順（小さい方から先に掛け、後の物は前の物を掛けた絵に重なる）。同じなら Entity を作った順"));
}
} // namespace


//=============================================================================
// 初期化・終了
//=============================================================================
void PostEffectRenderSystem::Initialize() {
	HTT_ASSERT_MSG(state == nullptr, "Initialize()が2回以上呼ばれています");
	state = std::make_unique<PostEffectRenderState>();

	// Post Effect Renderer の置き場所・保存・Inspector を登録する（見せ方は DescribePostEffectRenderer 1つ）
	EntityManager::RegisterComponent<PostEffectRendererComponent>();
	ComponentSerializer::Register<PostEffectRendererComponent>("Post Effect Renderer", &DescribePostEffectRenderer);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<PostEffectRendererComponent>>("Post Effect Renderer", "Rendering3D", &DescribePostEffectRenderer,
	    "画面全体に、自分の Shader でポストエフェクトを掛ける（色の反転・画面の縁の模様など）。Game ビューだけに掛かる"));
}

void PostEffectRenderSystem::Release() { state.reset(); }


//=============================================================================
// 描画
//=============================================================================
void PostEffectRenderSystem::Draw() {
	HTT_ASSERT_MSG(state != nullptr, "PostEffectRenderSystem::Initialize()を先に呼んでください");
	// 止まらない時間で数える（停止中のエディタでも、流れる模様が動いて見えるように）
	state->time += Time::GetUnscaleDeltaTime();

	EntityManager::ForEach<PostEffectRendererComponent>([](Handle<Entity> entity, const PostEffectRendererComponent& effect) {
		if (effect.material == 0 || effect.weight <= 0.0f || !EntityManager::IsActiveInHierarchy(entity)) {
			return;
		}
		Renderer::PostEffectConfig config;
		config.material = effect.material;
		config.weight = effect.weight;
		config.order = effect.order;
		config.time = state->time;
		Renderer::DrawPostEffect(config);
	});
}
