#pragma once
#include <cstdint>
#include <type_traits>

#include "HTTEngine/String/FixedString.h"

// モデルのノード（骨）の名前。FBX・Mixamo の「mixamorig:LeftHand」の形も入るように、127 バイトまでにする
using ModelNodeName = FixedString<128>;

// 親のモデルの骨（ノード）に付いて動く Component（カテゴリ：Animation）
// 例：手に持たせる剣・頭の上のマーク・武器の先の当たり（Collider）・頭に付けるカメラ
//
// 付け方（Unreal の Socket と同じ考え方）
//   ・モデル（Model Renderer）を持つ Entity の子にして、Bone に骨の名前を入れる
//   ・ワールド行列は「自分の Transform × 骨の行列 × 親のワールド行列」になる（EntityManager::UpdateTransforms が作る）
//     → Transform の位置・回転・大きさは「骨から見た値」（骨からのずれ）。0 なら骨の付け根にぴったり付く
//   ・アニメを進めた後にワールド行列を作るので、遅れずに付いてくる。子・孫も骨と一緒に動く
//   ・親に Animator が無い・止めているときは、モデルに入っている形の骨の位置。停止中は Animator の Preview Time のポーズ
//
// 骨は名前で持つ（アニメのクリップと同じ。ファイルの中で骨の並びが変わっても、同じ骨に付く）
// 骨がモデルに無い・すぐ上の親にモデルが無いときは、付けずにふつうの子として置く（Inspector に注意が出る）
// Script から：GetComponent<BoneAttachComponent>() の bone を書くと、そのフレームの UpdateTransforms から別の骨に付く

struct BoneAttachComponent {
	bool enabled = true;       // false の間は付けない（ふつうの子として、Transform のとおりに置く）
	ModelNodeName bone;        // 付ける骨（親のモデルのノード）の名前。空なら付けない
	bool useBoneScale = false; // 骨の大きさも掛けるか（false なら位置と回転だけ。骨に 0.01 倍などが入っているモデルでも、付けた物の大きさが変わらない）

	// --- 結果（BoneAttachSystem が書く。保存しない）---
	uint32_t modelHandle = 0;        // 骨を探したモデル（すぐ上の親の Model Renderer のモデル。無ければ 0）。Inspector の骨の候補にも使う
	uint32_t nodeIndex = UINT32_MAX; // 見つけた骨の番号（無ければ UINT32_MAX＝ModelManager::kInvalidNode）
};

static_assert(std::is_trivially_copyable_v<BoneAttachComponent>);
