#pragma once
#include <cstdint>
#include <type_traits>

// 画面全体に、自分の Shader でポストエフェクトを掛ける。Entity に付ける Component（カテゴリ：Rendering3D）
// 掛けるのはブルームの後・レンズ（露出・トーンマップ）の前（HDR の絵）。Game ビュー・製品版だけ（Scene ビューには掛けない）
// シーンに何個でも置ける。Order の小さい方から順に重ねて掛ける。描くのは PostEffectRenderSystem

/// <summary>
/// 自分のポストエフェクトの設定
/// </summary>
struct PostEffectRendererComponent {
	uint32_t material = 0; // マテリアル（MaterialManager::Load の番号。Shader は category: PostEffect の物。0 なら掛けない）
	float weight = 1.0f;   // 強さ（0〜1。0 なら掛けない。Shader の gPostEffect.weight・マテリアルの Curve の横軸。Script・Timeline から毎フレーム書く）
	int order = 0;         // 掛ける順（小さい方から先に掛ける。同じなら Entity を作った順）
};

static_assert(std::is_trivially_copyable_v<PostEffectRendererComponent>);
