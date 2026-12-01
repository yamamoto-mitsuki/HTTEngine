#include "EntityManager.h"

#include <cmath>
#include <algorithm>

#include "HTTEngine/Components/Core/FolderComponent.h"
#include "HTTEngine/Components/Core/PrefabInstanceComponent.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"

// 静的メンバ変数
std::unique_ptr<EntityManager> EntityManager::instance_ = nullptr;


//=============================================================================
// 初期化 / 解放
//=============================================================================
void EntityManager::Initialize() {
	HTT_ASSERT_MSG(instance_ == nullptr, "Initialize()が2回以上呼ばれています");
	instance_ = std::make_unique<EntityManager>(ConstructorKey());
	// エンジンのComponent。ライトは LightSystem::Initialize、ゲーム固有の型はゲームが登録する
	RegisterComponent<TransformComponent>();
	RegisterComponent<ModelRendererComponent>();
	RegisterComponent<FolderComponent>();
	RegisterComponent<PrefabInstanceComponent>();
	LogManager::Log("Initialized");
}

void EntityManager::Release() {
	EnsureInitialized();
	instance_.reset();
	LogManager::Log("Released");
}


//=============================================================================
// 生成・破棄
//=============================================================================
Handle<Entity> EntityManager::Create(const std::string& name, Handle<Entity> parent) {
	return CreateWithId(NewId(), name, parent); // 新しい番号を配って作る
}

Handle<Entity> EntityManager::CreateWithId(EntityId id, const std::string& name, Handle<Entity> parent) {
	EnsureInitialized();
	HTT_ASSERT_MSG(id != 0 && !FindById(id).IsValid(), "EntityIdが0か、もう使われています");
	const Handle<Entity> handle = instance_->entities_.Create();
	Entity* entity = instance_->entities_.Get(handle);
	entity->name = name;
	entity->id = id;
	entity->self = handle;
	instance_->idToHandle_[id] = handle;
	// 全Entityの必須データ。作った直後から取れるように、予約せずその場で作る
	// （ForEach<TransformComponent> の途中ならここでアサートが出る）
	RequireStorage<TransformComponent>().SetNow(handle, TransformComponent{});
	// 親は SetParent を通す（輪になっていないかを見るため）
	if (parent.IsValid()) {
		SetParent(handle, parent);
	}
	return handle;
}

EntityId EntityManager::NewId() {
	EnsureInitialized();
	// 連番だと、2人が別々に足した Entity が同じ番号になり、シーンファイルをマージしたときに参照が別の物を指してしまう
	// でたらめな数なら、ぶつかるのは 2^64 回に1回くらい。もう使っている番号・0 が出たら引き直す
	for (;;) {
		const EntityId id = instance_->idRandom_();
		if (id != 0 && !instance_->idToHandle_.contains(id)) {
			return id;
		}
	}
}

std::mt19937_64 EntityManager::MakeIdRandom() {
	std::random_device device;
	// seed_seq：いくつかの数を混ぜて、乱数の種にする（mt19937_64 は中に持つ値が大きいので、種も多めに渡す）
	std::seed_seq seed{device(), device(), device(), device()};
	return std::mt19937_64(seed);
}

void EntityManager::Destroy(Handle<Entity> handle) { instance_->pendingDestroy_.push_back(handle); }


//=============================================================================
// 取得
//=============================================================================
Entity* EntityManager::Get(Handle<Entity> handle) { return instance_->entities_.Get(handle); }

bool EntityManager::IsAlive(Handle<Entity> handle) { return instance_ && instance_->entities_.IsAlive(handle); }

Handle<Entity> EntityManager::FindById(EntityId id) {
	auto it = instance_->idToHandle_.find(id);
	return (it != instance_->idToHandle_.end()) ? it->second : Handle<Entity>{};
}

EntityRef EntityManager::RefOf(Handle<Entity> handle) {
	const Entity* entity = Get(handle);
	return {entity ? entity->id : 0};
}

Handle<Entity> EntityManager::FindByName(const std::string& name) {
	for (const Entity& entity : instance_->entities_) {
		if (entity.name == name) {
			return entity.self;
		}
	}
	return {};
}

size_t EntityManager::GetCount() { return instance_->entities_.Size(); }

bool EntityManager::IsActiveInHierarchy(Handle<Entity> handle) {
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		const Entity* entity = instance_->entities_.Get(current);
		if (!entity || !entity->isActive) {
			return false;
		}
		if (!entity->parent.IsValid()) {
			return true; // 一番上まで全部有効だった
		}
		current = entity->parent;
	}
	return false; // 深すぎる（輪になっている）
}

IComponentStorage* EntityManager::FindStorage(std::type_index type) {
	if (!instance_) {
		return nullptr;
	}
	const auto it = instance_->components_.find(type);
	return it == instance_->components_.end() ? nullptr : it->second.get();
}


//=============================================================================
// 親子
//=============================================================================
void EntityManager::SetParent(Handle<Entity> child, Handle<Entity> parent) {
	Entity* entity = instance_->entities_.Get(child);
	if (!entity) {
		return;
	}
	// 自分自身、または自分の子孫を親にすると、親子が輪になって無限ループする
	if (child == parent || IsDescendantOf(parent, child)) {
		LogManager::Warning("親子が輪になる付け替えは無視しました");
		return;
	}
	entity->parent = parent;
}

void EntityManager::SetParentKeepWorld(Handle<Entity> child, Handle<Entity> parent) {
	TransformComponent* transform = Get<TransformComponent>(child);
	if (!transform) {
		return;
	}
	// 付け替える前の見た目（ワールド行列）を覚えておく
	const Matrix4x4 world = CalcWorldMatrix(child);

	SetParent(child, parent);
	const Entity* entity = Get(child);
	if (!entity || entity->parent != parent) {
		return; // 輪になるので断られた
	}

	// 新しい親の空間（付け先 × 新しい親のワールド行列）。付け先（骨など）は新しい親で決まるので、付け替えた後に計算する
	// parent が無効（root）なら単位行列
	Matrix4x4 parentSpace = CalcWorldMatrix(parent);
	if (Matrix4x4 attach; FindAttach(child, attach)) {
		parentSpace = attach * parentSpace;
	}
	// 大きさが0の空間は逆行列が作れないので、値は直さずに付け替えるだけにする
	const Vector3 axisX = {parentSpace.m[0][0], parentSpace.m[0][1], parentSpace.m[0][2]};
	const Vector3 axisY = {parentSpace.m[1][0], parentSpace.m[1][1], parentSpace.m[1][2]};
	const Vector3 axisZ = {parentSpace.m[2][0], parentSpace.m[2][1], parentSpace.m[2][2]};
	const bool canInvert = std::abs(Dot(Cross(axisX, axisY), axisZ)) > 1e-8f; // 3つの軸が作る箱の体積（行列式）が0でない
	if (!canInvert) {
		LogManager::Warning("大きさが0の親に付けたので、位置・向き・大きさはそのままにしました");
		return;
	}

	// 自分のワールド = 自分のローカル × 親の空間 なので、ローカル = 自分のワールド × 親の空間の逆
	const Transform local = DecomposeAffineMatrix(world * Inverse(parentSpace));
	transform->translation = local.translation;
	// DecomposeAffineMatrix の角度は X → Y → Z の順（ラジアン）で、Transform の Z → X → Y（度）と違うので、回転の行列にしてからクォータニオンにする
	transform->rotation = MakeQuaternionFromMatrix(MakeAffineMatrix({1.0f, 1.0f, 1.0f}, local.rotation, {0.0f, 0.0f, 0.0f}));
	transform->eulerHint = ToEulerNearest(transform->rotation, transform->eulerHint); // Inspector の数字は、付け替える前に近い表し方で
	transform->scale = local.scale;
	transform->worldMatrix = world; // 見た目は同じなので、次の UpdateTransforms を待たずに読んでも正しい
}

Matrix4x4 EntityManager::CalcWorldMatrix(Handle<Entity> handle) {
	// 自分 → 親 → 親の親 … の順に掛けていく（UpdateTransforms と同じ「ローカル × 付け先 × 親のワールド」）
	Matrix4x4 world = MakeIdentity4x4();
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		const Entity* entity = instance_->entities_.Get(current);
		const TransformComponent* transform = Get<TransformComponent>(current);
		if (!entity || !transform) {
			break; // rootの上まで来た（無効なHandle）
		}
		world = world * MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		// 付け先（親の骨など）があれば、親の前に掛ける
		if (Matrix4x4 attach; FindAttach(current, attach)) {
			world = world * attach;
		}
		current = entity->parent;
	}
	return world;
}

void EntityManager::TranslateWorld(Handle<Entity> handle, const Vector3& worldMove) {
	TransformComponent* transform = Get<TransformComponent>(handle);
	const Entity* entity = Get(handle);
	if (!transform || !entity) {
		return;
	}
	Vector3 move = worldMove;
	if (Get<TransformComponent>(entity->parent) != nullptr) {
		// 親の空間の向き・大きさを外す（ワールドの向き × 親の空間の逆 ＝ 親から見た向き。位置は足さないので TransformNormal）
		// 骨に付いていれば、骨の向き・大きさも外れる
		const Vector3 local = TransformNormal(worldMove, Inverse(GetParentSpace(handle)));
		// 親の大きさが0だと逆行列が作れず、数でなくなる。そのときは、そのまま足す
		if (std::isfinite(local.x) && std::isfinite(local.y) && std::isfinite(local.z)) {
			move = local;
		}
	}
	transform->translation += move;
}

void EntityManager::SetWorldRotation(Handle<Entity> handle, const Quaternion& worldRotation) {
	TransformComponent* transform = Get<TransformComponent>(handle);
	const Entity* entity = Get(handle);
	if (!transform || !entity) {
		return;
	}
	Quaternion local = worldRotation;
	if (Get<TransformComponent>(entity->parent) != nullptr) {
		// ワールドの向き ＝ 親の空間の向き × 親から見た向き（右に掛けた方が先に回る）なので、左から親の空間の逆（長さ1なら共役）を掛ける
		// 骨に付いていれば、親の空間に骨の向きも入っている
		const Quaternion fromParent = Conjugate(GetRotationOf(GetParentSpace(handle))) * worldRotation;
		// 親の大きさが0だと親の向きが取り出せず、数でなくなる。そのときは、ワールドの向きをそのまま入れる
		if (std::isfinite(fromParent.x) && std::isfinite(fromParent.y) && std::isfinite(fromParent.z) && std::isfinite(fromParent.w)) {
			local = fromParent;
		}
	}
	transform->rotation = Normalize(local);
}

bool EntityManager::IsDescendantOf(Handle<Entity> handle, Handle<Entity> ancestor) {
	if (!ancestor.IsValid()) {
		return false;
	}
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		Entity* entity = instance_->entities_.Get(current);
		if (!entity) {
			return false;
		}
		if (entity->parent == ancestor) {
			return true;
		}
		current = entity->parent;
	}
	return false;
}

void EntityManager::GetChildren(Handle<Entity> handle, std::vector<Handle<Entity>>& out) {
	out.clear();
	for (const Entity& entity : instance_->entities_) {
		if (entity.parent == handle) {
			out.push_back(entity.self);
		}
	}
}

void EntityManager::GetRoots(std::vector<Handle<Entity>>& out) {
	out.clear();
	for (const Entity& entity : instance_->entities_) {
		if (!entity.parent.IsValid()) {
			out.push_back(entity.self);
		}
	}
}

Handle<Entity> EntityManager::FindByPath(Handle<Entity> root, std::string_view path) {
	Handle<Entity> current = root;
	std::vector<Handle<Entity>> children;
	// --- 先頭が / なら、最初の1段はシーンの一番上から探す ---
	bool isFromScene = path.starts_with('/');
	if (isFromScene) {
		path.remove_prefix(1);
	}
	while (!path.empty() && (isFromScene || IsAlive(current))) {
		// --- 次の / までが、1段下の子の名前 ---
		const size_t slash = path.find('/');
		const std::string_view name = path.substr(0, slash);
		if (isFromScene) {
			GetRoots(children);
		} else {
			GetChildren(current, children);
		}
		isFromScene = false;
		const auto found = std::ranges::find_if(children, [name](Handle<Entity> child) { return Get(child)->name == name; });
		if (found == children.end()) {
			return {};
		}
		current = *found;
		path = (slash == std::string_view::npos) ? std::string_view{} : path.substr(slash + 1);
	}
	return IsAlive(current) ? current : Handle<Entity>{};
}

std::optional<std::string> EntityManager::MakePath(Handle<Entity> root, Handle<Entity> entity) {
	std::string path;
	Handle<Entity> current = entity;
	// 親へ上りながら、名前を前につなぐ
	while (IsAlive(current) && current != root) {
		const Entity* data = Get(current);
		path = path.empty() ? data->name : data->name + "/" + path;
		current = data->parent;
	}
	if (current != root || !IsAlive(root)) {
		return std::nullopt;
	}
	return path;
}

std::string EntityManager::MakeBindingPath(Handle<Entity> root, Handle<Entity> entity) {
	if (const std::optional<std::string> path = MakePath(root, entity)) {
		return *path;
	}
	// 親へ上りながら、名前を前につなぐ（先頭にも / が付く）
	std::string path;
	for (Handle<Entity> current = entity; IsAlive(current); current = Get(current)->parent) {
		path = "/" + Get(current)->name + path;
	}
	return path;
}

//=============================================================================
// Componentの写し（Undo・コピー用）
//=============================================================================
void EntityManager::CaptureComponents(Handle<Entity> handle, std::vector<ComponentSnapshot>& out) {
	out.clear();
	if (!IsAlive(handle)) {
		return;
	}
	// Inspectorに出していない（Editorを登録していない）型も含めて、持っている物を全部写す
	for (const auto& [type, storage] : instance_->components_) {
		if (const void* component = storage->Find(handle)) {
			const auto* bytes = static_cast<const std::byte*>(component);
			out.push_back({type, std::vector<std::byte>(bytes, bytes + storage->GetSize())});
		}
	}
}

void EntityManager::RestoreComponents(Handle<Entity> handle, const std::vector<ComponentSnapshot>& components) {
	EnsureInitialized();
	if (!IsAlive(handle)) {
		return;
	}
	for (const ComponentSnapshot& component : components) {
		IComponentStorage* storage = FindStorage(component.type);
		HTT_ASSERT_MSG(storage != nullptr && storage->GetSize() == component.bytes.size(), "写したComponentの型が登録されていません");
		storage->SetNowBytes(handle, component.bytes.data());
	}
}

//=============================================================================
// 予約の反映
//=============================================================================
void EntityManager::FlushComponentChanges() {
	EnsureInitialized();
	for (auto& [type, storage] : instance_->components_) {
		storage->Flush(&EntityManager::IsAlive);
	}
}

//=============================================================================
// 更新順序2：ワールド行列（親 → 子）
//=============================================================================
void EntityManager::UpdateTransforms() {
	EntityManager& self = *instance_;

	// --- 深さ（親をたどる回数）を数えて、浅い順に並べる ---
	// 親の行列が先に確定していないと、子の行列が1フレーム遅れてしまう
	self.updateOrder_.clear();
	for (const Entity& entity : self.entities_) {
		self.updateOrder_.emplace_back(self.CalcDepth(entity.self), entity.self);
	}
	std::sort(self.updateOrder_.begin(), self.updateOrder_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

	// --- 浅い順に、自分の行列を作って親の行列を掛ける ---
	for (const auto& [depth, handle] : self.updateOrder_) {
		const Entity* entity = self.entities_.Get(handle);
		TransformComponent* transform = Get<TransformComponent>(handle);
		if (!entity || !transform) {
			continue;
		}
		// 自分の分（大きさ → 回転 → 位置）
		transform->worldMatrix = MakeAffineMatrix(transform->scale, transform->rotation, transform->translation);
		// 付け先（親の骨など）があれば、親の前に掛ける（自分の Transform は、付け先から見た値になる）
		if (Matrix4x4 attach; FindAttach(handle, attach)) {
			transform->worldMatrix = transform->worldMatrix * attach;
		}
		// 親がいれば、親のワールド行列を掛ける（親は先に確定している）
		const TransformComponent* parentTransform = Get<TransformComponent>(entity->parent);
		if (parentTransform != nullptr) {
			transform->worldMatrix = transform->worldMatrix * parentTransform->worldMatrix;
		}
		// 手直し（子は、手直しした後の行列を掛ける）
		for (const TransformAdjuster adjuster : self.transformAdjusters_) {
			adjuster(handle, *transform, parentTransform);
		}
	}
}

void EntityManager::AddTransformAdjuster(TransformAdjuster adjuster) {
	EnsureInitialized();
	instance_->transformAdjusters_.push_back(adjuster);
}

void EntityManager::AddAttachProvider(AttachProvider provider) {
	EnsureInitialized();
	instance_->attachProviders_.push_back(provider);
}

bool EntityManager::FindAttach(Handle<Entity> handle, Matrix4x4& attach) {
	for (const AttachProvider provider : instance_->attachProviders_) {
		if (provider(handle, attach)) {
			return true;
		}
	}
	return false;
}

Matrix4x4 EntityManager::GetParentSpace(Handle<Entity> handle) {
	const Entity* entity = Get(handle);
	const TransformComponent* parent = (entity != nullptr) ? Get<TransformComponent>(entity->parent) : nullptr;
	Matrix4x4 space = (parent != nullptr) ? parent->worldMatrix : MakeIdentity4x4();
	// 付け先（親の骨など）があれば、親のワールドの前に掛ける（UpdateTransforms と同じ）
	if (Matrix4x4 attach; FindAttach(handle, attach)) {
		space = attach * space;
	}
	return space;
}

uint32_t EntityManager::CalcDepth(Handle<Entity> handle) {
	uint32_t depth = 0;
	Handle<Entity> current = handle;
	for (uint32_t i = 0; i < kMaxParentDepth; ++i) {
		Entity* entity = entities_.Get(current);
		if (!entity || !entity->parent.IsValid()) {
			break;
		}
		++depth;
		current = entity->parent;
	}
	return depth;
}

//=============================================================================
// 更新順序6：破棄
//=============================================================================
void EntityManager::FlushDestroy() {
	EnsureInitialized();
	EntityManager& self = *instance_;
	if (self.pendingDestroy_.empty()) {
		return;
	}
	// 親を消したら子も消す。消しながら探すと崩れるので、先に全部集める
	self.destroyWork_.clear();
	for (Handle<Entity> handle : self.pendingDestroy_) {
		self.CollectDescendants(handle, self.destroyWork_);
	}
	self.pendingDestroy_.clear();

	for (Handle<Entity> handle : self.destroyWork_) {
		if (!self.entities_.IsAlive(handle)) {
			continue; // 親と一緒に2回集まったときは、2回目は消えている
		}
		// 消える直前を知らせる（Script の OnDestroy。Componentはまだ全部あるので、中で読んでよい）
		for (DestroyListener listener : self.destroyListeners_) {
			listener(handle);
		}
		// 知らせの中で Entity が作られると置き場所が動くことがあるので、ポインタは知らせた後で取る
		Entity* entity = self.entities_.Get(handle);
		// ゲームが登録した型も含め、実体と未反映の予約をすべて消す
		for (auto& [type, storage] : self.components_) {
			storage->DestroyEntity(handle);
		}
		self.idToHandle_.erase(entity->id);
		self.entities_.Destroy(handle);
	}
}

void EntityManager::AddDestroyListener(DestroyListener listener) {
	EnsureInitialized();
	instance_->destroyListeners_.push_back(listener);
}

void EntityManager::CollectDescendants(Handle<Entity> handle, std::vector<Handle<Entity>>& out) {
	if (!entities_.IsAlive(handle)) {
		return;
	}
	out.push_back(handle);
	// 子を探して、その子孫も集める
	for (const Entity& entity : entities_) {
		if (entity.parent == handle) {
			CollectDescendants(entity.self, out);
		}
	}
}

void EntityManager::EnsureInitialized() { HTT_ASSERT_MSG(instance_ != nullptr, "EntityManager::Initialize()を先に呼んでください"); }