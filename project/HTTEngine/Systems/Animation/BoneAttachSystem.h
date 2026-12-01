#pragma once
#include "HTTEngine/Components/Animation/BoneAttachComponent.h"

/// <summary>
/// Bone Attach（親のモデルの骨に付いて動く）を受け持つ
/// <para>骨の行列は、EntityManager::UpdateTransforms がワールド行列を作るたびに、ここに聞きに来る（付け先。AddAttachProvider）。
/// アニメを進めた後の UpdateTransforms から効くので、骨より遅れない</para>
/// </summary>
class BoneAttachSystem {
public:
	// 置き場所・保存・Inspector・付け先を登録する。EntityManager::Initialize の後に呼ぶ
	static void Initialize();
	static void Release();

	/// <summary>
	/// 毎フレーム1回、EntityManager::UpdateTransforms の前に呼ぶ（停止中も）
	/// <para>骨の名前から番号を引き直して、結果（Inspector の候補・注意）を書く。
	/// 骨の行列はここでは読まない（UpdateTransforms が呼ぶたびに、今のポーズから読む）</para>
	/// </summary>
	static void Update();
};
