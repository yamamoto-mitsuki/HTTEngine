#pragma once
#include <vector>

#include <HTTEngine/ECS/Script.h>
#include <HTTEngine/Components/Rendering3D/PrimitiveRendererComponent.h>

//=============================================================================
// たくさんの Primitive の確かめ（行列の配列で描く DrawPrimitiveInstances と、Entity で並べる形の比べ）
//=============================================================================
// Capsule の体と Sphere の頭を Rows × Columns 体ぶん並べ、毎フレーム全部を上下に揺らす
// - Use Entities が false（ふつう）：Entity を作らずに行列の配列だけを持ち、Draw で色ごとに Renderer::DrawPrimitiveInstances を1回ずつ呼ぶ
// - Use Entities が true（比べる用）：1体ずつ Entity ＋ Primitive Renderer にする（数千個で CPU が重くなる形）
// 色は Color Count 通りだけにする（同じ形・同じ見た目の物は1回の描画にまとまるので、Draw Calls は「色の数 ＋ 頭の 1」くらいになる）


class PrimitiveInstancingTest : public Script {
public:
	void Start() override;
	void Update() override;
	void Draw() override;
	void Fields(ComponentUI& ui) override;

private:
	// 並べた1体
	struct Member {
		Vector3 basePosition;  // 体の真ん中の位置（揺らす前）
		float phase = 0.0f;    // 揺れのずれ（ラジアン。みんな同じ動きにならないように）
		int colorIndex = 0;    // 体の色の番号（kPalette の何番目か）
		GameObject body;       // 体（Use Entities のときだけ。Capsule）
		GameObject head;       // 頭（Use Entities のときだけ。Sphere。親子にしないのは、体の Scale が頭に掛からないように）
	};

	// 体・頭の見た目（Inspector の Shading・Surface・Outline・Casts Shadows を入れる）
	PrimitiveMaterial MakeMaterial(const Vector4& color) const;

	// ===== Inspector で変える値 =====
	bool useEntities_ = false;                        // true：比べる用に、1体ずつ Entity にする（始まったときだけ読む）
	int rows_ = 40;                                   // 奥行きの列の数
	int columns_ = 50;                                // 横の数
	float spacing_ = 1.0f;                            // 隣との間（m）
	float rowRise_ = 0.25f;                           // 1 列奥へ行くごとに上がる高さ（m。段になった席）
	int colorCount_ = 4;                              // 色の数（1〜kPaletteSize。多いほど描画の回数が増える）
	float bobHeight_ = 0.15f;                         // 上下に揺れる高さ（m）
	float bobSpeed_ = 6.0f;                           // 揺れの速さ（ラジアン/秒）
	ShadingType shadingType_ = ShadingType::Unlit;    // 陰の付け方
	SurfaceType surface_ = SurfaceType::Opaque;       // 透け方（Transparent なら色の A の分だけ透ける）
	float alpha_ = 0.5f;                              // Transparent・Additive のときの色の A
	float outlineWidth_ = 0.0f;                       // 輪郭線の太さ（0 なら無し。Opaque のときだけ）
	bool castsShadows_ = false;                       // 影を落とす（Opaque のときだけ）

	// ===== 実行中のみ使用 =====
	std::vector<Member> members_;                        // 並べた全部
	std::vector<std::vector<Matrix4x4>> bodyMatrices_;   // 色ごとの体の行列（Update で作り、Draw で渡す。一時停止中は前の値のまま描く）
	std::vector<Matrix4x4> headMatrices_;                // 頭の行列
	float elapsedTime_ = 0.0f;                           // 始まってからの秒
};
