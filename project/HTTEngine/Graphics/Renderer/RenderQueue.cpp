#include "HTTEngine/Graphics/Renderer/RenderQueue.h"

#include <cstring>
#include <optional>
#include <algorithm>

#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
#include "HTTEngine/Graphics/RenderTarget/RenderWindow.h"
#include "HTTEngine/Graphics/Pipeline/PSOManager.h"
#include "HTTEngine/Graphics/Profiling/GPUProfiler.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"

// 静的メンバ変数
std::unique_ptr<RenderQueue> RenderQueue::instance_ = nullptr;

namespace {
// ===== バイトの並びを 64 ビットの数にする（FNV-1a。同じ並びなら同じ数。違う並びが同じ数になることはまれにあるので、まとめる前に中身も比べる）=====
constexpr uint64_t kFnvOffsetBasis = 14695981039346656037ull;
constexpr uint64_t kFnvPrime = 1099511628211ull;
template<class T> uint64_t HashBytes(uint64_t hash, const T& value) {
	const auto* bytes = reinterpret_cast<const unsigned char*>(&value);
	for (size_t i = 0; i < sizeof(T); ++i) {
		hash = (hash ^ bytes[i]) * kFnvPrime;
	}
	return hash;
}

// ===== まとめる鍵：GPU に置いた形の場所とマテリアル（環境光も）。動的な形は毎回頂点が違うので、まとめない（0）=====
uint64_t MakeBatchKey(const MeshRequest& req) {
	if (!req.isStatic) {
		return 0;
	}
	uint64_t hash = kFnvOffsetBasis;
	hash = HashBytes(hash, req.vbv.BufferLocation);
	hash = HashBytes(hash, req.ibv.BufferLocation);
	hash = HashBytes(hash, req.indexCount);
	hash = HashBytes(hash, req.iblParamsAddress);
	hash = HashBytes(hash, req.materialData);
	return hash;
}

// ===== 依頼の行列を、まとめて描く物の行列の後ろに足す =====
// 行列の配列を持つ依頼（instanceTransforms）は全部、持たない依頼は objectTransformData の1つだけ
void AppendTransforms(std::vector<ObjectTransformData>& transforms, const MeshRequest& req) {
	if (req.instanceTransforms.empty()) {
		transforms.push_back(req.objectTransformData);
	} else {
		transforms.insert(transforms.end(), req.instanceTransforms.begin(), req.instanceTransforms.end());
	}
}
} // namespace


//=============================================================================
// 初期化・解放
//=============================================================================
// ===== 初期化 =====
void RenderQueue::Initialize() { 
	instance_ = std::make_unique<RenderQueue>(ConstructorKey());
	instance_->isLayerVisible_.fill(true); // 初めは全部の層を描く（fill：配列の全部の要素を同じ値にする）
	LogManager::Log("Initialized");
}

// ===== 解放 =====
void RenderQueue::Release() { 
	instance_.reset();
	instance_ = nullptr;
	LogManager::Log("Released");
}

// ===== クリア =====
void RenderQueue::Clear() { 
	instance_->transparentMeshRequests_.clear();
	instance_->opaqueMeshRequests_.clear();
	instance_->isOpaqueSorted_ = false;
	instance_->particleRequests_.clear();
	instance_->requests2d_.clear();
	instance_->lineRequests_.clear();
	instance_->gizmoLineRequests_.clear();
	instance_->decalRequests_.clear();
	instance_->postEffectRequests_.clear();
	instance_->isPostEffectSorted_ = false;
}

// ===== 層ごとに描くか =====
void RenderQueue::SetLayerVisible(DrawLayer layer, bool isVisible) { instance_->isLayerVisible_[static_cast<size_t>(layer)] = isVisible; }

// ===== 目で隠した物を描くか =====
void RenderQueue::SetSceneHiddenVisible(bool isVisible) { instance_->isSceneHiddenVisible_ = isVisible; }

// ===== 今のビューで描く物か =====
bool RenderQueue::IsDrawnInView(const DrawTarget& target, const std::wstring& windowTitle) {
	// 別のウィンドウの物は描かない（windowTitle が空の物は、どのウィンドウにも描く）
	if (!target.windowTitle.empty() && target.windowTitle != windowTitle) {
		return false;
	}
	// このビューで切ってある層の物は描かない（Game ビューのグリッドなど）
	if (!instance_->isLayerVisible_[static_cast<size_t>(target.layer)]) {
		return false;
	}
	// Hierarchy の目で隠した物は、Scene ビューだけ描かない
	return !target.isSceneHidden || instance_->isSceneHiddenVisible_;
}


//=============================================================================
// リクエスト
//=============================================================================
// ===== モデル群リクエスト =====
void RenderQueue::Request(MeshRequest&& req) {
	// PSOKey → SortKey
	// デカールを受けない不透明な物は、描いた所のステンシルに印を付ける（半透明な物は深度を書かないので、デカールはもともと塗らない）
	req.stencilMode = (!req.receivesDecals && req.depthMode == DepthMode::TestWrite) ? StencilMode::MarkNoDecal : StencilMode::None;
	// PSOKey → SortKey
	PSOKey psoKey = PSOManager::GetPSOKey(req.category, req.shadingType, req.blendMode, req.rasterizerType, req.depthMode, req.stencilMode);
	req.sortKey = PSOManager::GetSortKey(psoKey);
	// 同じ形・同じ見た目の物を隣に並べる鍵（不透明な物は sortKey の次にこれで並べ、隣どうしを1回の描画にまとめる）
	req.batchKey = MakeBatchKey(req);
	// リクエストに積む
	if (req.depthMode == DepthMode::TestNoWrite) {
		instance_->transparentMeshRequests_.push_back(std::move(req)); // 半透明
	} else {
		instance_->opaqueMeshRequests_.push_back(std::move(req)); // 不透明(TestWrite)
		instance_->isOpaqueSorted_ = false;                       // 足したので、並べ直す
	}
}

// ===== パーティクル群リクエスト =====
void RenderQueue::Request(ParticleRequest&& req) { 
	PSOKey psoKey = PSOManager::GetPSOKey(DrawCategory::Particle, ShadingType::Unlit, req.blendMode, RasterizerType::SolidNone, DepthMode::TestNoWrite);
	req.sortKey = PSOManager::GetSortKey(psoKey);
	instance_->particleRequests_.push_back(std::move(req)); 
}

// ===== スプライト群リクエスト =====
void RenderQueue::Request(SpriteRequest&& req) { instance_->requests2d_.emplace_back(std::move(req)); }

// ===== 文字リクエスト（スプライトと同じ列に積む）=====
void RenderQueue::Request(TextRequest&& req) { instance_->requests2d_.emplace_back(std::move(req)); }

// ===== 図形リクエスト（スプライトと同じ列に積む）=====
void RenderQueue::Request(VectorShapeRequest&& req) { instance_->requests2d_.emplace_back(std::move(req)); }

// ===== 折れ線リクエスト（スプライトと同じ列に積む）=====
void RenderQueue::Request(PolylineRequest&& req) { instance_->requests2d_.emplace_back(std::move(req)); }

// ===== Line群リクエスト =====
// ギズモの線は、ポストエフェクトの後に別に描く（FlushGizmoLine）
void RenderQueue::Request(LineRequest&& req) {
	std::vector<LineRequest>& requests = req.isGizmo ? instance_->gizmoLineRequests_ : instance_->lineRequests_;
	requests.push_back(std::move(req));
}

// ===== デカールのリクエスト =====
void RenderQueue::Request(DecalRequest&& req) {
	// 深度は読むだけの窓口で結んで描くので、書くことはできない（書く PSO で描くとデバッグレイヤーに止められる）
	HTT_ASSERT_MSG(req.depthMode != DepthMode::TestWrite, "デカールの深度は TestNoWrite か Disable にしてください（深度を読みながら描くので、書けません）");
	instance_->decalRequests_.push_back(std::move(req));
}

// ===== 自分のポストエフェクトのリクエスト =====
void RenderQueue::Request(PostEffectRequest&& req) {
	HTT_ASSERT_MSG(!instance_->isPostEffectSorted_, "ポストエフェクトは、ビューを描き始める前（Draw の中）に積んでください");
	instance_->postEffectRequests_.push_back(std::move(req));
}


//=============================================================================
// Mesh
//=============================================================================
// ===== RootSignature, PSOソート =====
void RenderQueue::FlushMeshList(const std::vector<MeshRequest>& meshes, const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, 
	D3D12_GPU_VIRTUAL_ADDRESS shadowCB, MeshPass pass, const char* name) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// SRVセット
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	// ステンシルの参照値（デカールを受けない物が書く印。印を書かない PSO はステンシルを使わないので、全部に同じ値でよい）
	cmdList->OMSetStencilRef(kStencilNoDecalBit);
	// キー初期化
	std::optional<PSOKey> currentKey; // 今セットしているPSO
	uint32_t scopeIndex = UINT32_MAX;
	uint32_t currentShaderProg = static_cast<uint32_t>(UINT32_MAX);

	// このビュー・このパスで描く物か（別のウィンドウ・切ってある層・目で隠した物・このパスで描かない物は飛ばす）
	const auto isDrawn = [&windowTitle, pass](const MeshRequest& req) { return IsDrawnInView(req, windowTitle) && IsDrawnInPass(req, pass); };
	// まとめて描く物の行列（毎回作り直さないように、RenderQueue が持つ入れ物を使い回す）
	std::vector<ObjectTransformData>& transforms = instance_->instanceTransforms_;

	// リクエスト分ループ（next：まとめた物の次の番号）
	for (size_t index = 0; index < meshes.size();) {
		const MeshRequest& req = meshes[index];
		if (!isDrawn(req)) {
			++index;
			continue;
		}
		// --- シェーダー(RootSignature)が変わったとき ---
		uint32_t shaderProg = PSOManager::GetShaderProgramID(req.category, req.shadingType);
		if (shaderProg != currentShaderProg) {
			// GPUProfiler
			if (scopeIndex != UINT32_MAX) {
				GPUProfiler::End(cmdList, scopeIndex);
			}
			// RootSignature
			const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(shaderProg);
			cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
			// CBuffer: Camera
			auto camSlot = rs.slotOf.find(RootBind::Camera);
			if (cameraCB && camSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
			}
			// CBuffer: Texture
			auto texSlot = rs.slotOf.find(RootBind::BindlessTexture);
			if (texSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
			}
			// CBuffer: TextureCube
			auto texCubeSlot = rs.slotOf.find(RootBind::BindlessTextureCube);
			if (texCubeSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootDescriptorTable(texCubeSlot->second, heapStart);
			}
			// CBuffer: Shadow
			auto shadowSlot = rs.slotOf.find(RootBind::Shadow);
			if (shadowCB && shadowSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(shadowSlot->second, shadowCB);
			}
			currentShaderProg = shaderProg;
		}
		// --- PSOが変わったとき ---
		const PSOKey psoKey = MakeMeshPSOKey(req, pass);
		if (currentKey != psoKey) {
			// GPUProfiler
			if (scopeIndex != UINT32_MAX) {
				GPUProfiler::End(cmdList, scopeIndex);
			}
			// PSO
			cmdList->SetPipelineState(PSOManager::GetPSO(psoKey).Get());
			scopeIndex = GPUProfiler::Begin(cmdList, (std::string(name) + "/" + PSOManager::GetStateName(psoKey)).c_str());
			currentKey = psoKey;
		}
		// --- 続く物のうち、同じ形・同じ見た目の物を1回の描画にまとめる（インスタンシング）---
		// 並びは変えないので、半透明の奥から手前の順もそのまま（1回の描画の中も、インスタンスの番号の順に描かれる）
		// 間にある「このビュー・パスで描かない物」は飛ばしてよい（描かないので順番に関わらない）
		transforms.clear();
		AppendTransforms(transforms, req);
		size_t next = index + 1;
		while (next < meshes.size()) {
			const MeshRequest& other = meshes[next];
			if (isDrawn(other)) {
				if (!CanDrawInstanced(req, other)) {
					break;
				}
				AppendTransforms(transforms, other);
			}
			++next;
		}
		RenderContext::DrawMesh(req, transforms);
		index = next;
	}
	if (scopeIndex != UINT32_MAX) {
		GPUProfiler::End(cmdList, scopeIndex);
	}
}

// ===== そのパスで描く物か =====
bool RenderQueue::IsDrawnInPass(const MeshRequest& req, MeshPass pass) { 
	switch (pass) { 
	case MeshPass::Color:
		return true;
	case MeshPass::DepthPrepass:
	    // 深度を書く物だけ（深度を見ないDisableの物、いつも手前に描くので、深度に入れない）
		return req.depthMode == DepthMode::TestWrite;
	case MeshPass::ShadowCaster:
	    // 深度を書く物のうち、影の落とす物だけ。エディタのグリッド・ギズモ（Default以外の層）
		return req.depthMode == DepthMode::TestWrite && req.castsShadows && req.layer == DrawLayer::Default;
	case MeshPass::Outline:
	    // 深度を書く物のうち、輪郭線の太さがある物だけ（Model・Primitive の Outline の Width）
		return req.depthMode == DepthMode::TestWrite && req.materialData.outlineWidth > 0.0f;
	}
	return false;
}

// ===== 2つを1回の描画にまとめられるか =====
// GPU に置いた同じ形を、同じ描き方（PSO）・同じマテリアル・同じ環境光で描く物どうしだけ（違うのは物ごとの行列だけ）
bool RenderQueue::CanDrawInstanced(const MeshRequest& a, const MeshRequest& b) {
	// --- 形：GPU に置いた同じバッファ（動的な形は頂点が別々なので、まとめない）---
	if (!a.isStatic || !b.isStatic || a.batchKey != b.batchKey) {
		return false;
	}
	if (a.vbv.BufferLocation != b.vbv.BufferLocation || a.ibv.BufferLocation != b.ibv.BufferLocation || a.indexCount != b.indexCount) {
		return false;
	}
	// --- 描き方（PSO の材料。どのパスの PSO もここから決まる。描くかどうか（層・影を落とすか）は、呼ぶ側が先に1つずつ見ている）---
	if (a.category != b.category || a.shadingType != b.shadingType || a.blendMode != b.blendMode || a.rasterizerType != b.rasterizerType || a.depthMode != b.depthMode ||
	    a.stencilMode != b.stencilMode) {
		return false;
	}
	// --- マテリアルと環境光（鍵が同じでも、まれに中身が違うことがあるので、バイトで比べる）---
	return a.iblParamsAddress == b.iblParamsAddress && std::memcmp(&a.materialData, &b.materialData, sizeof(Material3dData)) == 0;
}

// ===== そのパスのPSOKey =====
PSOKey RenderQueue::MakeMeshPSOKey(const MeshRequest& req, MeshPass pass) {
	switch (pass) {
	case MeshPass::Color:
		return PSOManager::GetPSOKey(req.category, req.shadingType, req.blendMode, req.rasterizerType, req.depthMode, req.stencilMode);
	case MeshPass::Outline:
		// 線は不透明で、深度を書く。表の面を描かないのは PSOManager がパスで決める（物の RasterizerType は使わないので、どれでも同じ PSO にする）
		// デカールが線に塗られないように、受けない印（ステンシル）を書く
		return PSOManager::GetPSOKey(req.category, req.shadingType, BlendMode::Normal, RasterizerType::SolidBack, DepthMode::TestWrite, StencilMode::MarkNoDecal, pass);
	case MeshPass::DepthPrepass:
	case MeshPass::ShadowCaster:
		break;
	}
	// 深度だけのパスは色を出さないので、ブレンドは何でもよい。ステンシルは、色を塗るパスで書く
	return PSOManager::GetPSOKey(req.category, req.shadingType, BlendMode::Normal, req.rasterizerType, DepthMode::TestWrite, StencilMode::None, pass);
}

// ===== 不透明な物を並べる =====
void RenderQueue::SortOpaqueMeshes() {
	if (instance_->isOpaqueSorted_) {
		return;
	}
	auto& meshes = instance_->opaqueMeshRequests_;
	// 状態切り替えを減らす = 状態キーでソート。同じ状態の中は、同じ形・同じ見た目の物が隣に来るように batchKey で並べる（隣どうしを1回の描画にまとめる）
	std::sort(meshes.begin(), meshes.end(), [](const MeshRequest& a, const MeshRequest& b) {
		if (a.sortKey != b.sortKey) {
			return a.sortKey < b.sortKey;
		}
		return a.batchKey < b.batchKey;
	});
	instance_->isOpaqueSorted_ = true;
}

// ===== 不透明 =====
void RenderQueue::FlushOpaqueMesh(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, D3D12_GPU_VIRTUAL_ADDRESS shadowCB) {
	SortOpaqueMeshes();
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, cameraCB, shadowCB, MeshPass::Color, "Opaque");
	// 輪郭線：色を塗った後に、膨らませた裏の面を描く（物の色の深度と比べるので、物の外にはみ出た所だけが残る）
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, cameraCB, 0, MeshPass::Outline, "Outline");
}

// ===== 深度プリパス =====
void RenderQueue::FlushDepthPrepass(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB) {
	SortOpaqueMeshes();
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, cameraCB, 0, MeshPass::DepthPrepass, "Depth Prepass");
}

// ===== 影の深度 =====
void RenderQueue::FlushShadowCaster(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS lightCameraCB) {
	SortOpaqueMeshes();
	FlushMeshList(instance_->opaqueMeshRequests_, windowTitle, lightCameraCB, 0, MeshPass::ShadowCaster, "Shadow Caster");
}

// ===== 半透明 =====
void RenderQueue::FlushTransparentMesh(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, D3D12_GPU_VIRTUAL_ADDRESS shadowCB) {
	auto& meshes = instance_->transparentMeshRequests_;
	// 正しくブレンド＝奥→手前（距離²の降順）
	std::sort(meshes.begin(), meshes.end(), [](const MeshRequest& a, const MeshRequest& b) { return a.cameraDistanceSq > b.cameraDistanceSq; });
	FlushMeshList(meshes, windowTitle, cameraCB, shadowCB, MeshPass::Color, "Transparent");
}


//=============================================================================
// Decal
//=============================================================================
// ===== 積んだか（無ければ、深度を読む状態に切り替えなくてよい）=====
bool RenderQueue::HasDecal() { return !instance_->decalRequests_.empty(); }

// ===== 発行（Order の順。同じ Order は Shader・状態の順にまとめる）=====
void RenderQueue::FlushDecal(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, uint32_t depthIndex) {
	auto* cmdList = DirectXCommon::GetCommandList();
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	// ステンシルの参照値（受けない物の印。印の無い所だけ塗る）
	cmdList->OMSetStencilRef(kStencilNoDecalBit);

	// --- 並べる：重なりの順（Order）を先に守り、同じ Order の中は PSO が同じ物を続ける ---
	auto& decals = instance_->decalRequests_;
	const auto psoKeyOf = [](const DecalRequest& req) { return PSOKey{req.programId, req.blendMode, req.rasterizerType, req.depthMode, StencilMode::DecalTest}; };
	// std::stable_sort：同じ順の物は、積んだ順のまま並べる（毎フレーム、重なりの上下が入れ替わらないように）
	std::stable_sort(decals.begin(), decals.end(), [&psoKeyOf](const DecalRequest& a, const DecalRequest& b) {
		if (a.order != b.order) {
			return a.order < b.order;
		}
		return PSOManager::GetSortKey(psoKeyOf(a)) < PSOManager::GetSortKey(psoKeyOf(b));
	});

	uint32_t currentShaderProg = UINT32_MAX;
	uint64_t currentKey = UINT64_MAX;
	for (const DecalRequest& req : decals) {
		if (!IsDrawnInView(req, windowTitle)) {
			continue;
		}
		// --- シェーダー(RootSignature)が変わったとき：カメラ・テクスチャを結び直す ---
		if (req.programId != currentShaderProg) {
			const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(req.programId);
			cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
			if (auto camSlot = rs.slotOf.find(RootBind::Camera); cameraCB && camSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
			}
			if (auto texSlot = rs.slotOf.find(RootBind::BindlessTexture); texSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
			}
			currentShaderProg = req.programId;
			currentKey = UINT64_MAX; // RootSignature を変えたら PSO も結び直す
		}
		// --- PSO が変わったとき ---
		const PSOKey psoKey = psoKeyOf(req);
		const uint64_t sortKey = PSOManager::GetSortKey(psoKey);
		if (sortKey != currentKey) {
			cmdList->SetPipelineState(PSOManager::GetPSO(psoKey).Get());
			currentKey = sortKey;
		}
		RenderContext::DrawDecal(req, depthIndex);
	}
}


//=============================================================================
// 自分のポストエフェクト
//=============================================================================
// ===== このビューで掛ける物を、掛ける順に集める =====
void RenderQueue::GatherPostEffects(const std::wstring& windowTitle, std::vector<const PostEffectRequest*>& out) {
	out.clear();
	auto& effects = instance_->postEffectRequests_;
	// 1フレームに1回だけ並べる（Scene ビュー・Game ビュー・ウィンドウごとに並べ直さない）
	// std::stable_sort：同じ Order の物は、積んだ順（Entity を作った順）のまま並べる（毎フレーム、掛ける順が入れ替わらないように）
	if (!instance_->isPostEffectSorted_) {
		std::stable_sort(effects.begin(), effects.end(), [](const PostEffectRequest& a, const PostEffectRequest& b) { return a.order < b.order; });
		instance_->isPostEffectSorted_ = true;
	}
	for (const PostEffectRequest& req : effects) {
		if (IsDrawnInView(req, windowTitle)) {
			out.push_back(&req);
		}
	}
}

// ===== 1つ掛ける =====
void RenderQueue::FlushPostEffect(const PostEffectRequest& req, const PostEffectFrameData& frame, D3D12_GPU_VIRTUAL_ADDRESS cameraCB) {
	auto* cmdList = DirectXCommon::GetCommandList();
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	// --- RootSignature（カメラ・テクスチャは、Shader が使っていれば結ぶ）---
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(req.programId);
	cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
	if (auto camSlot = rs.slotOf.find(RootBind::Camera); cameraCB && camSlot != rs.slotOf.end()) {
		cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
	}
	if (auto texSlot = rs.slotOf.find(RootBind::BindlessTexture); texSlot != rs.slotOf.end()) {
		cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
	}
	// --- PSO（描く先は毎回まっさらな作業用の絵なので、重ねずに上書きする。裏面・深度も使わない）---
	const PSOKey psoKey{req.programId, BlendMode::None, RasterizerType::SolidNone, DepthMode::Disable};
	cmdList->SetPipelineState(PSOManager::GetPSO(psoKey).Get());
	RenderContext::DrawPostEffect(req, frame);
}


//=============================================================================
// Particleの描画を並び変えて発行
//=============================================================================
void RenderQueue::FlushParticle(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, bool isBeforeDepthOfField) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// SRVヒープセット
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	// 並び替え条件
	std::sort(instance_->particleRequests_.begin(), instance_->particleRequests_.end(), 
		[](const ParticleRequest& a, const ParticleRequest& b) { return a.sortKey < b.sortKey; });
	// 並び替え初期値
	uint64_t currentParticleKey = UINT64_MAX;
	uint32_t scopeIndex = UINT32_MAX;
	bool particleRSSet = false;

	// ===== リクエストが来た分だけループ =====
	for (const ParticleRequest& req : instance_->particleRequests_) {
		// このビューで描かない物は飛ばす（別のウィンドウ・切ってある層・目で隠した物）
		if (!IsDrawnInView(req, windowTitle)) {
			continue;
		}
		// 被写界深度の前・後のうち、今描く方だけ（前の粒は SceneRenderer::RenderOpaque、後の粒は RenderTransparent で描く）
		if (req.isBeforeDepthOfField != isBeforeDepthOfField) {
			continue;
		}
		// --- 最初の1回だけRootSignatureを設定 ---
		if (!particleRSSet) {
			// RootSignature
			const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(PSOManager::GetShaderProgramID(DrawCategory::Particle));
			cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
			// カメラ
			auto camSlot = rs.slotOf.find(RootBind::Camera);
			if (cameraCB && camSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
			}
			// Texture
			auto texSlot = rs.slotOf.find(RootBind::BindlessTexture);
			if (texSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
			}
			particleRSSet = true;
		}

		// --- PSOが変わったとき ---
		if (req.sortKey != currentParticleKey) {
			// GPUProfiler: 前の区間を閉じてから新しい区間を開く
			if (scopeIndex != UINT32_MAX) {
				GPUProfiler::End(cmdList, scopeIndex);
			}

			PSOKey psoKey = PSOManager::GetPSOKey(DrawCategory::Particle, ShadingType::Unlit, req.blendMode, RasterizerType::SolidNone, DepthMode::TestNoWrite);
			scopeIndex = GPUProfiler::Begin(cmdList, PSOManager::GetStateName(psoKey));
			cmdList->SetPipelineState(PSOManager::GetPSO(psoKey).Get()); // PSOセット
			currentParticleKey = req.sortKey;
		}
		// DrawCallする関数へ
		RenderContext::DrawParticles(req);
	}
	// GPUProfiler: 計測終了
	if (scopeIndex != UINT32_MAX) {
		GPUProfiler::End(cmdList, scopeIndex);
	}
}


//=============================================================================
// Lineの描画を並び変えて発行
//=============================================================================
void RenderQueue::FlushLine(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// SRVヒープセット
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	const uint32_t program = PSOManager::GetShaderProgramID(DrawCategory::Line); // 線のシェーダー
	// 並び替え初期値
	bool lineStateSet = false;        // 最初だけセットするため
	uint32_t scopeIndex = UINT32_MAX; // GPUProfiler用
	DepthMode currentDepth = DepthMode::TestWrite; // 今セットしているPSOの深度設定
	// 線のPSOをセットする
	auto setLinePSO = [cmdList](DepthMode depth) {
		cmdList->SetPipelineState(PSOManager::GetPSO(PSOManager::GetPSOKey(DrawCategory::Line, ShadingType::Unlit, 
			BlendMode::Normal, RasterizerType::SolidBack, depth)).Get());
	};

	// ===== リクエストが来た分だけループ =====
	for (const LineRequest& req : instance_->lineRequests_) {
		// このビューで描かない物は飛ばす（別のウィンドウ・切ってある層・目で隠した物）
		if (!IsDrawnInView(req, windowTitle)) {
			continue;
		}
		// --- 最初のみ RootSignature, PipelineState を切り替える ---
		if (!lineStateSet) {
			// GPUProfiler: 新しい区間のスタート
			PSOKey psoKey = PSOManager::GetPSOKey(DrawCategory::Line, ShadingType::Unlit);
			scopeIndex = GPUProfiler::Begin(cmdList, PSOManager::GetStateName(psoKey));
			// RootSignature
			const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(program);
			cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
			// カメラ
			auto camSlot = rs.slotOf.find(RootBind::Camera);
			if (cameraCB && camSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
			}
			// PSO
			setLinePSO(req.depthMode);
			currentDepth = req.depthMode;
			lineStateSet = true;
		} else if (req.depthMode != currentDepth) {
			setLinePSO(req.depthMode);
			currentDepth = req.depthMode;
		}

		// Draw Callする関数へ
		RenderContext::DrawLines(req, program, req.materialData);
	}
	// GPUProfiler: 計測終了
	if (scopeIndex != UINT32_MAX) {
		GPUProfiler::End(cmdList, scopeIndex);
	}
}


//=============================================================================
// ギズモの線の描画を発行
//=============================================================================
// ポストエフェクトの後の絵（SDR）に描く。深度は結ばず（描画先と 3D の絵は大きさが違う）、シェーダーが depthIndex の深度を読んで比べる
void RenderQueue::FlushGizmoLine(const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, uint32_t depthIndex) {
	auto* cmdList = DirectXCommon::GetCommandList();
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	const uint32_t program = PSOManager::GetShaderProgramID(DrawCategory::GizmoLine);
	// 深度はシェーダーで比べるので、PSO はいつも Disable（線の DepthMode は、testsDepth にして送る）
	const PSOKey psoKey = PSOManager::GetPSOKey(DrawCategory::GizmoLine, ShadingType::Unlit, BlendMode::Normal, RasterizerType::SolidBack, DepthMode::Disable);
	bool isStateSet = false;          // 最初の1本でだけ、RootSignature・PSO を結ぶ
	uint32_t scopeIndex = UINT32_MAX; // GPUProfiler用

	for (const LineRequest& req : instance_->gizmoLineRequests_) {
		// このビューで描かない物は飛ばす（別のウィンドウ・切ってある層・目で隠した物）
		if (!IsDrawnInView(req, windowTitle)) {
			continue;
		}
		// --- 最初のみ RootSignature, PipelineState を結ぶ ---
		if (!isStateSet) {
			scopeIndex = GPUProfiler::Begin(cmdList, PSOManager::GetStateName(psoKey));
			const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(program);
			cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
			// カメラ（VS の位置・PS の深度から戻す行列）
			if (auto camSlot = rs.slotOf.find(RootBind::Camera); cameraCB && camSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootConstantBufferView(camSlot->second, cameraCB);
			}
			// テクスチャ（深度を gTextures[] で読む）
			if (auto texSlot = rs.slotOf.find(RootBind::BindlessTexture); texSlot != rs.slotOf.end()) {
				cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
			}
			cmdList->SetPipelineState(PSOManager::GetPSO(psoKey).Get());
			isStateSet = true;
		}
		// --- 深度の番号と、比べるかどうかを入れた写しを送る ---
		MaterialLineData material = req.materialData;
		material.depthIndex = depthIndex;
		material.testsDepth = (req.depthMode != DepthMode::Disable) ? 1u : 0u;
		RenderContext::DrawLines(req, program, material);
	}
	// GPUProfiler: 計測終了
	if (scopeIndex != UINT32_MAX) {
		GPUProfiler::End(cmdList, scopeIndex);
	}
}


//=============================================================================
// 2dの描画を並び変えて発行
//=============================================================================
namespace {
// ===== 2Dの描画で、今コマンドリストにセットしている物（同じ間はセットし直さない）=====
struct State2d {
	bool isSet = false;                                // まだ何もセットしていなければ false
	DrawCategory category = DrawCategory::Sprite;      // シェーダー（スプライト・文字・図形）
	BlendMode blend = BlendMode::Normal;               // PSO のブレンド
	RasterizerType raster = RasterizerType::SolidBack; // PSO のラスタライザ
	StencilMode stencil = StencilMode::None;           // PSO のステンシル（UI のマスク）
	bool isStencilRefSet = false;                      // ステンシルの参照値をセットしたか
	uint32_t stencilRef = 0;                           // セットしたステンシルの参照値
};

// ===== 2Dのリクエストの描き分けの情報（どの種類も Draw2dTarget を受け継ぐので、std::visit で1つにする）=====
const Draw2dTarget& TargetOf(const RenderQueue::Request2d& request) {
	return std::visit([](const auto& r) -> const Draw2dTarget& { return r; }, request);
}

// ===== 2Dのリクエストの重ねる順 =====
const UIDrawKey& KeyOf(const RenderQueue::Request2d& request) { return TargetOf(request).drawKey; }

// ===== 描く物に合わせて RootSignature・PSO・ステンシルの参照値をセットする（スプライト・文字・図形が交互に来ても、変わった所だけセットし直す）=====
void Bind2d(ID3D12GraphicsCommandList* cmdList, D3D12_GPU_DESCRIPTOR_HANDLE heapStart, State2d& current, DrawCategory category, BlendMode blend, RasterizerType raster, const Draw2dTarget& target) {
	// --- シェーダーが変わったら、RootSignature とテクスチャの表を付け替える ---
	const bool isCategoryChanged = !current.isSet || current.category != category;
	if (isCategoryChanged) {
		const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(PSOManager::GetShaderProgramID(category));
		cmdList->SetGraphicsRootSignature(rs.rootSignature.Get());
		auto texSlot = rs.slotOf.find(RootBind::BindlessTexture);
		if (texSlot != rs.slotOf.end()) {
			cmdList->SetGraphicsRootDescriptorTable(texSlot->second, heapStart);
		}
	}
	// --- PSO（2dは深度無効なので DepthMode::Disable 固定。ステンシルはマスクの使い方で変わる）---
	if (isCategoryChanged || current.blend != blend || current.raster != raster || current.stencil != target.stencil) {
		cmdList->SetPipelineState(PSOManager::GetPSO(PSOManager::GetPSOKey(category, ShadingType::Unlit, blend, raster, DepthMode::Disable, target.stencil)).Get());
	}
	// --- ステンシルの参照値（PSO ではなくコマンドリストに持つ値。マスクの入れ子の段で変わる）---
	if (target.stencil != StencilMode::None && (!current.isStencilRefSet || current.stencilRef != target.stencilRef)) {
		cmdList->OMSetStencilRef(target.stencilRef);
		current.isStencilRefSet = true;
		current.stencilRef = target.stencilRef;
	}
	current.isSet = true;
	current.category = category;
	current.blend = blend;
	current.raster = raster;
	current.stencil = target.stencil;
}
} // namespace

void RenderQueue::Flush2d(const std::wstring& windowTitle) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// SRVヒープセット
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);

	// drawKey の順（奥から）に並べる。ウィンドウの数だけ呼ばれるが、2回目からは並んでいるので順番は変わらない
	// 同じ drawKey（文字の影と文字など）は積んだ順のまま（stable_sort）
	std::ranges::stable_sort(instance_->requests2d_, [](const UIDrawKey& a, const UIDrawKey& b) { return a < b; }, KeyOf);

	State2d current;
	for (const Request2d& request : instance_->requests2d_) {
		// このビューで描かない物は飛ばす（別のウィンドウ・切ってある層・目で隠した UI）
		if (!IsDrawnInView(TargetOf(request), windowTitle)) {
			continue;
		}
		// --- スプライト ---
		if (const SpriteRequest* sprite = std::get_if<SpriteRequest>(&request)) {
			Bind2d(cmdList, heapStart, current, DrawCategory::Sprite, sprite->blendMode, sprite->rasterizerType, *sprite);
			RenderContext::DrawSprite(*sprite);
			continue;
		}
		// --- 文字（両面を描く。回して裏返っても消えないように）---
		if (const TextRequest* text = std::get_if<TextRequest>(&request)) {
			Bind2d(cmdList, heapStart, current, DrawCategory::Text, text->blendMode, RasterizerType::SolidNone, *text);
			RenderContext::DrawText2d(*text);
			continue;
		}
		// --- 図形（両面を描く。回して裏返っても消えないように）---
		if (const VectorShapeRequest* shape = std::get_if<VectorShapeRequest>(&request)) {
			Bind2d(cmdList, heapStart, current, DrawCategory::VectorShape, shape->blendMode, RasterizerType::SolidNone, *shape);
			RenderContext::DrawVectorShape(*shape);
			continue;
		}
		// --- 折れ線（三角形の向きはそろえていないので、両面を描く）---
		if (const PolylineRequest* polyline = std::get_if<PolylineRequest>(&request)) {
			Bind2d(cmdList, heapStart, current, DrawCategory::Polyline, polyline->blendMode, RasterizerType::SolidNone, *polyline);
			RenderContext::DrawPolyline(*polyline);
		}
	}
}