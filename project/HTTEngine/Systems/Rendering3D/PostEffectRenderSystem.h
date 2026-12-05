#pragma once

/// <summary>
/// PostEffectRendererComponent を持つ Entity のマテリアルで、画面全体にポストエフェクトを掛ける（Renderer::DrawPostEffect）
/// <para>停止中のエディタでも掛ける（Game ビューだけ）。Inspector で Weight を動かして、その場で見た目を確かめられるように</para>
/// </summary>
class PostEffectRenderSystem {
public:
	// PostEffectRendererComponent を登録する（置き場所・保存・Inspector）。EntityManager::Initialize の後に呼ぶ
	static void Initialize();
	static void Release();

	/// <summary>
	/// 描画リクエストを積む（EngineSystems::Draw から1フレームに1回。停止中も積む）
	/// </summary>
	static void Draw();
};
