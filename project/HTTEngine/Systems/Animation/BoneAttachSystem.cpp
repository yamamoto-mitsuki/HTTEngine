#include "BoneAttachSystem.h"

#include <format>
#include <memory>
#include <string>
#include <vector>

#include "HTTEngine/Components/Rendering3D/ModelRendererComponent.h"
#include "HTTEngine/ECS/ComponentSerializer.h"
#include "HTTEngine/ECS/ComponentUI.h"
#include "HTTEngine/ECS/EntityManager.h"
#include "HTTEngine/ECS/GameComponent.h"
#include "HTTEngine/Editor/Inspector/ComponentEditor.h"
#include "HTTEngine/Graphics/Model/ModelManager.h"
#include "HTTEngine/Systems/Animation/AnimationSystem.h"

namespace {
static_assert(ModelManager::kInvalidNode == UINT32_MAX, "BoneAttachComponent::nodeIndex の「無い」と同じ値にする");
constexpr float kMinAxisLength = 1.0e-6f; // 骨の軸の長さがこれより短ければ、大きさを外さない（大きさ 0 の骨。割ると数でなくなる）

// Bone Attach が1つでもあるか（Update で数える）
// UpdateTransforms は全部の Entity について付け先を聞きに来るので、1つも無いフレームは何も探さずに返す
bool hasAnyAttach = false;

//=============================================================================
// 骨を探す
//=============================================================================
// ===== モデルを番号で取る（未選択の 0 なら nullptr）=====
// ModelManager::GetModelAsset は、番号が見つからないとログに警告を出す（毎フレーム呼ぶと、ログが埋まる）ので、0 のときは呼ばない
const ModelManager::ModelAsset* FindModel(uint32_t modelHandle) { return (modelHandle != 0) ? ModelManager::GetModelAsset(modelHandle) : nullptr; }

// ===== すぐ上の親のモデル（Model Renderer のモデル。無ければ 0）=====
uint32_t ParentModelOf(Handle<Entity> entity) {
	const Entity* owner = EntityManager::Get(entity);
	const ModelRendererComponent* render = (owner != nullptr) ? EntityManager::Get<ModelRendererComponent>(owner->parent) : nullptr;
	if (render == nullptr || FindModel(render->modelHandle) == nullptr) {
		return 0;
	}
	return render->modelHandle;
}

// ===== 骨の名前から番号を引いて、結果に書く =====
void Resolve(BoneAttachComponent& attach, uint32_t modelHandle) {
	attach.modelHandle = modelHandle;
	attach.nodeIndex = ModelManager::kInvalidNode;
	const ModelManager::ModelAsset* asset = FindModel(modelHandle);
	if (asset != nullptr && !attach.bone.Empty()) {
		attach.nodeIndex = ModelManager::FindNodeIndex(*asset, attach.bone.ToString());
	}
}

// ===== 行列から大きさを外す（回転と位置だけ残す）=====
// 行ベクトルの行列なので、1〜3行目が骨の X・Y・Z の軸。軸の長さが大きさなので、長さ 1 にそろえる（4行目の位置はそのまま）
Matrix4x4 RemoveScale(Matrix4x4 matrix) {
	for (int row = 0; row < 3; ++row) {
		const float length = Length(Vector3{matrix.m[row][0], matrix.m[row][1], matrix.m[row][2]});
		if (length < kMinAxisLength) {
			continue;
		}
		for (int column = 0; column < 3; ++column) {
			matrix.m[row][column] /= length;
		}
	}
	return matrix;
}

//=============================================================================
// 付け先（EntityManager の UpdateTransforms・CalcWorldMatrix・GetParentSpace から、Entity ごとに呼ばれる）
//=============================================================================
// 骨に付いていれば、骨の行列（親のモデルの中での行列）を attach に入れて true
bool FindBoneMatrix(Handle<Entity> entity, Matrix4x4& attach) {
	if (!hasAnyAttach) {
		return false; // Bone Attach が1つも無いフレームは、何もしない（探す手間も掛けない）
	}
	BoneAttachComponent* component = EntityManager::Get<BoneAttachComponent>(entity);
	if (component == nullptr || !component->enabled) {
		return false;
	}
	// 親・親のモデルが替わった（このフレームに付け替えた）なら、その場で骨を引き直す
	const uint32_t modelHandle = ParentModelOf(entity);
	if (modelHandle != component->modelHandle) {
		Resolve(*component, modelHandle);
	}
	const ModelManager::ModelAsset* asset = FindModel(modelHandle);
	if (asset == nullptr || component->nodeIndex >= asset->nodes.size()) {
		return false; // 親にモデルが無い・骨が無い：ふつうの子として置く
	}

	// 今のポーズの骨の行列（ModelRenderSystem が描くのと同じ行列。Animator が無い・まだ作っていなければ、モデルに入っている形）
	// 親にモデルがあったので、自分の Entity は居る
	const Handle<Entity> parent = EntityManager::Get(entity)->parent;
	const std::vector<Matrix4x4>* nodeMatrices = AnimationSystem::GetNodeMatrices(parent);
	const bool useAnimated = (nodeMatrices != nullptr && nodeMatrices->size() == asset->nodes.size());
	const Matrix4x4& bone = useAnimated ? (*nodeMatrices)[component->nodeIndex] : asset->nodes[component->nodeIndex].worldMatrix;
	attach = component->useBoneScale ? bone : RemoveScale(bone);
	return true;
}

//=============================================================================
// 見せ方（Inspector・保存）
//=============================================================================
// ===== 今の状態の文字（Inspector の灰色の説明）=====
std::string MakeStatusText(const BoneAttachComponent& attach) {
	if (attach.modelHandle == 0) {
		return "注意：すぐ上の親に Model Renderer（モデル）がありません。モデルを持つ Entity の子にすると、骨に付けられます";
	}
	if (attach.bone.Empty()) {
		return "Bone を選ぶと、その骨に付いて動きます";
	}
	if (attach.nodeIndex == ModelManager::kInvalidNode) {
		return std::format("注意：「{}」という骨（ノード）が親のモデルにありません。ふつうの子として置いています", attach.bone.View());
	}
	if (!attach.enabled) {
		return "今：付けていない（Enabled がオフ）";
	}
	return std::format("今：{} に付いている", attach.bone.View());
}

void DescribeBoneAttach(ComponentUI& ui, BoneAttachComponent& value) {
	ui.Field("Enabled###enabled", value.enabled, Tip("false の間は付けない（ふつうの子として、Transform のとおりに置く）"));
	// --- 骨：名前で持つ・名前で保存する（候補は親のモデルのノード）---
	{
		const NodeSourceScope nodeSource(ui, value.modelHandle);
		ui.NodeField("Bone###bone", value.bone, Tip("付ける骨（親のモデルのノード）の名前。名前で持つので、モデルの中で骨の並びが変わっても同じ骨に付く"));
	}
	ui.Field("Use Bone Scale###useBoneScale", value.useBoneScale, Tip("骨の大きさも掛けるか。オフなら位置と回転だけ（骨に 0.01 倍などが入っているモデルでも、付けた物の大きさが変わらない）"));
	// --- 結果（飾り。保存しない）---
	ui.Label(MakeStatusText(value).c_str());
	ui.Label("Transform の位置・回転・大きさは、骨から見た値（骨からのずれ）");
}
} // namespace


//=============================================================================
// 初期化 / 解放
//=============================================================================
void BoneAttachSystem::Initialize() {
	// 置き場所・保存・Inspector を登録する。見せ方は DescribeBoneAttach 1つで、保存と Inspector の両方に使う
	EntityManager::RegisterComponent<BoneAttachComponent>();
	ComponentSerializer::Register<BoneAttachComponent>("Bone Attach", &DescribeBoneAttach);
	ComponentEditorRegistry::Register(std::make_unique<DescribedComponentEditor<BoneAttachComponent>>("Bone Attach", "Animation", &DescribeBoneAttach, "親のモデルの骨に付いて動く（手に持たせる剣・頭の上のマーク・武器の先の当たり）"));
	// ワールド行列を作るたびに、骨の行列を聞いてもらう
	EntityManager::AddAttachProvider(&FindBoneMatrix);
}

void BoneAttachSystem::Release() { hasAnyAttach = false; }


//=============================================================================
// 更新
//=============================================================================
void BoneAttachSystem::Update() {
	hasAnyAttach = false;
	EntityManager::ForEach<BoneAttachComponent>([](Handle<Entity> entity, BoneAttachComponent& attach) {
		// 毎フレーム引き直す（Inspector・Script で骨の名前を変えた・親のモデルを替えた、をすぐ映す）
		Resolve(attach, ParentModelOf(entity));
		hasAnyAttach = true;
	});
}
