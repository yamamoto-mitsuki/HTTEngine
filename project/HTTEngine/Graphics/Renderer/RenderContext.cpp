#include "RenderContext.h"

#include <array>
#include <vector>
#include <format>
#include <string>
#include <iterator>

#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Graphics/GPU/UploadContext.h"
#include "HTTEngine/Graphics/Pipeline/PSOManager.h"
#include "HTTEngine/Graphics/Pipeline/RenderStates.h"
#include "HTTEngine/Graphics/Profiling/GPUScope.h"
#include "HTTEngine/Graphics/RenderTarget/RenderWindow.h"
#include "HTTEngine/Graphics/Texture/TextureManager.h"
#include "HTTEngine/Particle/ParticleManager.h"

// 静的メンバ変数
std::unique_ptr<RenderContext> RenderContext::instance_ = nullptr;

static UINT SlotOf(const RootSignatureInfo& rs, RootBind bind) {
	auto it = rs.slotOf.find(bind);
	HTT_ASSERT_MSG(it != rs.slotOf.end(), std::format("slotOf に RootBind::{} がありません。NameToRoleの名前とHLSLの変数名が不一致の可能性があります。", 
		magic_enum::enum_name(bind)));
	return it->second;
}

// ===== 2Dの四角の板1枚（頂点4つ）を、このフレーム用のバッファに書いてセットする。戻り値はインデックスの数（スプライトと図形と同じ）=====
static UINT BindQuad2d(ID3D12GraphicsCommandList* cmdList, FrameUploadBuffer& upload, const std::array<Vertex2dData, 4>& quad) {
	static constexpr std::array<uint32_t, 6> kIndices = {0, 1, 2, 1, 3, 2};
	FrameUploadBuffer::Allocation vertices = upload.PushArray(quad.data(), quad.size());
	FrameUploadBuffer::Allocation indices = upload.PushArray(kIndices.data(), kIndices.size());
	// VertexBufferView
	D3D12_VERTEX_BUFFER_VIEW vbv{};
	vbv.BufferLocation = vertices.gpuAddress;
	vbv.SizeInBytes = static_cast<UINT>(vertices.size);
	vbv.StrideInBytes = sizeof(Vertex2dData);
	// IndexBufferView
	D3D12_INDEX_BUFFER_VIEW ibv{};
	ibv.BufferLocation = indices.gpuAddress;
	ibv.SizeInBytes = static_cast<UINT>(indices.size);
	ibv.Format = DXGI_FORMAT_R32_UINT;

	cmdList->IASetVertexBuffers(0, 1, &vbv);
	cmdList->IASetIndexBuffer(&ibv);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	return static_cast<UINT>(kIndices.size());
}

// ===== シェーダーが使っている定数だけを結ぶ。使っていない定数バッファはコンパイルで消えるので、スロットが無い =====
static void BindConstantIfUsed(ID3D12GraphicsCommandList* cmdList, const RootSignatureInfo& rs, RootBind bind, D3D12_GPU_VIRTUAL_ADDRESS address) {
	auto it = rs.slotOf.find(bind);
	if (it != rs.slotOf.end()) {
		cmdList->SetGraphicsRootConstantBufferView(it->second, address);
	}
}

// ===== 物ごとの行列（gObjectTransforms）を、このフレーム用のバッファに書いて結ぶ =====
// StructuredBuffer なので、定数バッファ（256 バイトずつ）と違って、すき間無く並べて書ける（1つ 144 バイト）
static void BindObjectTransforms(ID3D12GraphicsCommandList* cmdList, const RootSignatureInfo& rs, FrameUploadBuffer& upload, std::span<const ObjectTransformData> transforms) {
	const FrameUploadBuffer::Allocation allocation = upload.PushArray(transforms.data(), transforms.size());
	cmdList->SetGraphicsRootShaderResourceView(SlotOf(rs, RootBind::ObjectTransform), allocation.gpuAddress);
}


//=============================================================================
// 初期化・解放
//=============================================================================
// ===== 初期化 =====
void RenderContext::Initialize() {
	HTT_ASSERT_MSG(instance_ == nullptr, "Initialize()が2回以上呼ばれています");
	instance_ = std::make_unique<RenderContext>(ConstructorKey());
	instance_->InitInternal();
	LogManager::Log("Initialized");
}

// ===== 解放 =====
void RenderContext::Release() {
	instance_.reset();
	LogManager::Log("Released");
}


//=============================================================================
// このフレームのライト
//=============================================================================
// ===== 覚える =====
void RenderContext::SetFrameLights(const DirectionalLightData& directionalLight, const PointLightListData& pointLights, const SpotLightListData& spotLights) {
	RenderContext& self = *instance_;
	self.directionalLight_ = directionalLight;
	self.pointLights_ = pointLights;
	self.spotLights_ = spotLights;
	// GPU 用の置き場には、次に使うとき（GetFrameLightAddresses）に書く。同じフレームにもう一度呼ばれたら、新しい値で書き直す
	self.frameLightAddresses_.reset();
}

// ===== 今の枠に書いた場所 =====
// 固定の場所に毎フレーム上書きすると、GPU がまだ前のフレームの値を読んでいるうちに書き換えてしまう。だから枠の置き場に書く
const RenderContext::FrameLightAddresses& RenderContext::GetFrameLightAddresses() {
	RenderContext& self = *instance_;
	if (!self.frameLightAddresses_) {
		FrameUploadBuffer& upload = CurrentUpload();
		FrameLightAddresses addresses;
		addresses.directional = upload.PushConstant(self.directionalLight_);
		addresses.pointLights = upload.PushConstant(self.pointLights_);
		addresses.spotLights = upload.PushConstant(self.spotLights_);
		self.frameLightAddresses_ = addresses;
	}
	return *self.frameLightAddresses_;
}


//=============================================================================
// フレームの終わり
//=============================================================================
void RenderContext::ResetFrame() {
	RenderContext& self = *instance_;
	// --- 書き終わった枠の量を残す（Profiler 用）---
	self.lastFrameUploadBytes_ = CurrentUpload().GetUsedBytes();
	// --- 新しい枠へ切り替えて、先頭から書く（その枠を前に使ったフレームの GPU の処理は、MoveToNextFrame で終わっている）---
	self.frameIndex_ = DirectXCommon::GetFrameIndex();
	CurrentUpload().Reset();
	// --- ライトは、新しい枠の置き場に書き直す（次に描くとき）---
	self.frameLightAddresses_.reset();
}


//=============================================================================
// メッシュ描画
//=============================================================================
void RenderContext::DrawMesh(const MeshRequest& req, std::span<const ObjectTransformData> transforms) {
	if (transforms.empty()) {
		return;
	}
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();

	// ===== 定数（動的・静的共通。まとめて描く物はみんな同じマテリアル） =====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);

	// ===== ジオメトリ =====
	uint32_t indexCount = 0;
	if (req.isStatic) {
		// --- 静的（Model）: GPU常駐バッファをバインドする ---
		cmdList->IASetVertexBuffers(0, 1, &req.vbv); // 頂点バッファ（スキンのあるメッシュは、CS で曲げた頂点）
		cmdList->IASetIndexBuffer(&req.ibv);         // インデックスバッファ
		indexCount = req.indexCount;                 // インデックス数
	} else {
		// --- 動的（Primitive）: 頂点とインデックスをこのフレーム用のバッファに書いて VBV / IBV を組む ---
		FrameUploadBuffer::Allocation vertices = upload.PushArray(req.vertices.data(), req.vertices.size());
		FrameUploadBuffer::Allocation indices = upload.PushArray(req.indices.data(), req.indices.size());
		// VertexBufferView（型の区別は StrideInBytes で伝える）
		D3D12_VERTEX_BUFFER_VIEW vbv{};
		vbv.BufferLocation = vertices.gpuAddress;
		vbv.SizeInBytes = static_cast<UINT>(vertices.size);
		vbv.StrideInBytes = sizeof(Vertex3dData);
		// IndexBufferView（型の区別は Format で伝える）
		D3D12_INDEX_BUFFER_VIEW ibv{};
		ibv.BufferLocation = indices.gpuAddress;
		ibv.SizeInBytes = static_cast<UINT>(indices.size);
		ibv.Format = DXGI_FORMAT_R32_UINT;

		cmdList->IASetVertexBuffers(0, 1, &vbv);
		cmdList->IASetIndexBuffer(&ibv);
		indexCount = static_cast<uint32_t>(req.indices.size());
	}
	// トポロジ
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// ===== ShaderConstantsバインド =====
	// RootSignature
	uint32_t prog = PSOManager::GetShaderProgramID(req.category, req.shadingType);
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(prog);
	// Material
	cmdList->SetGraphicsRootConstantBufferView(SlotOf(rs, RootBind::Material), materialAddress);
	// 物ごとの行列（まとめて描く物の数だけ）
	BindObjectTransforms(cmdList, rs, upload, transforms);
	// --- ライト（そのシェーダーが使っている種類だけ結ぶ） ---
	const FrameLightAddresses& lights = GetFrameLightAddresses();
	BindConstantIfUsed(cmdList, rs, RootBind::DirectionalLight, lights.directional);
	BindConstantIfUsed(cmdList, rs, RootBind::PointLights, lights.pointLights);
	BindConstantIfUsed(cmdList, rs, RootBind::SpotLights, lights.spotLights);
	// --- IBL（PBRのRootSignatureにだけ存在する） ---
	if (req.shadingType == ShadingType::PBR) {
		auto it = rs.slotOf.find(RootBind::IBL);
		HTT_ASSERT_MSG(it != rs.slotOf.end(), "PBRのRootSignatureにIBLスロットがありません");
		HTT_ASSERT_MSG(req.iblParamsAddress != 0, "PBRにはIBLEnvironmentの設定が必要です");
		cmdList->SetGraphicsRootConstantBufferView(it->second, req.iblParamsAddress);
	}

	// ===== DrawCall =====
#ifdef _DEBUG
	// 例: "suzanne / Material.001"
	std::string marker = req.debugName ? *req.debugName : std::string("Primitive");
	if (req.debugSubName && !req.debugSubName->empty()) {
		marker += " / " + *req.debugSubName;
	}
	GPU_MARKER(cmdList, marker.c_str());
#endif
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(indexCount, static_cast<UINT>(transforms.size()), 0, 0, 0);
}


//=============================================================================
// デカール描画
//=============================================================================
void RenderContext::DrawDecal(const DecalRequest& req, uint32_t depthIndex) {
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();

	// ===== 箱（1辺 1 の立方体。角 i の x・y・z は、i のビット 1・2・4 が立っていれば +0.5、無ければ -0.5）=====
	// 三角形は外から見て時計回り（表）。描くときは表を捨てて裏を描く（SolidFront）ので、カメラが箱の中にあっても塗れる
	static const std::array<Vertex3dData, 8> kCorners = [] {
		std::array<Vertex3dData, 8> corners{};
		for (size_t i = 0; i < corners.size(); ++i) {
			corners[i].position = {(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f, 1.0f};
		}
		return corners;
	}();
	static constexpr std::array<uint32_t, 36> kIndices = {
	    0, 2, 1, 2, 3, 1, // -Z
	    4, 5, 6, 5, 7, 6, // +Z
	    0, 4, 2, 4, 6, 2, // -X
	    1, 3, 5, 3, 7, 5, // +X
	    0, 1, 4, 1, 5, 4, // -Y
	    2, 6, 3, 6, 7, 3, // +Y
	};
	FrameUploadBuffer::Allocation vertices = upload.PushArray(kCorners.data(), kCorners.size());
	FrameUploadBuffer::Allocation indices = upload.PushArray(kIndices.data(), kIndices.size());
	D3D12_VERTEX_BUFFER_VIEW vbv{vertices.gpuAddress, static_cast<UINT>(vertices.size), sizeof(Vertex3dData)};
	D3D12_INDEX_BUFFER_VIEW ibv{indices.gpuAddress, static_cast<UINT>(indices.size), DXGI_FORMAT_R32_UINT};
	cmdList->IASetVertexBuffers(0, 1, &vbv);
	cmdList->IASetIndexBuffer(&ibv);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// ===== 定数（シェーダーが使っている物だけ結ぶ）=====
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(req.programId);
	// 箱の位置（VS）
	const ObjectTransformData transform = MakeObjectTransform(req.worldMatrix);
	BindObjectTransforms(cmdList, rs, upload, {&transform, 1});
	// 箱の中へ戻す行列と深度（PS。全部のデカールで共通）
	DecalData decal;
	decal.worldToDecal = Inverse(req.worldMatrix);
	decal.depthIndex = depthIndex;
	BindConstantIfUsed(cmdList, rs, RootBind::Decal, upload.PushConstant(decal));
	// マテリアルの値（gMaterial の並びに詰めた物）
	if (!req.materialConstants.empty()) {
		BindConstantIfUsed(cmdList, rs, RootBind::Material, upload.PushConstantBytes(req.materialConstants));
	}
	// 描き手の値（形など。読む Shader か・大きさが合うかは Renderer::DrawDecal で確かめてある）
	if (!req.drawData.empty()) {
		BindConstantIfUsed(cmdList, rs, RootBind::DrawData, upload.PushConstantBytes(req.drawData));
	}

	// ===== DrawCall =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(static_cast<UINT>(kIndices.size()), 1, 0, 0, 0);
}


//=============================================================================
// 自分のポストエフェクト描画
//=============================================================================
void RenderContext::DrawPostEffect(const PostEffectRequest& req, const PostEffectFrameData& frame) {
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(req.programId);

	// ===== 定数（シェーダーが使っている物だけ結ぶ）=====
	// 共通の値（前の段の絵・深度・画面の大きさは呼び出し側、強さ・時間はこの依頼の物）
	PostEffectFrameData data = frame;
	data.weight = req.weight;
	data.time = req.time;
	BindConstantIfUsed(cmdList, rs, RootBind::PostEffect, upload.PushConstant(data));
	// マテリアルの値（gMaterial の並びに詰めた物）
	if (!req.materialConstants.empty()) {
		BindConstantIfUsed(cmdList, rs, RootBind::Material, upload.PushConstantBytes(req.materialConstants));
	}

	// ===== ビューポートは描く先の絵の大きさ =====
	const D3D12_VIEWPORT viewport{0.0f, 0.0f, frame.screenSize.x, frame.screenSize.y, 0.0f, 1.0f};
	const D3D12_RECT scissor{0, 0, static_cast<LONG>(frame.screenSize.x), static_cast<LONG>(frame.screenSize.y)};
	cmdList->RSSetViewports(1, &viewport);
	cmdList->RSSetScissorRects(1, &scissor);

	// ===== DrawCall（頂点バッファなしで、画面全体を覆う三角形を1枚。FullscreenVS が SV_VertexID から作る）=====
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawInstanced(3, 1, 0, 0);
}


//=============================================================================
// パーティクル描画
//=============================================================================
void RenderContext::DrawParticles(const ParticleRequest& req) {
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();
	// RootSignature
	uint32_t prog = PSOManager::GetShaderProgramID(DrawCategory::Particle);
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(prog);

	// ===== このフレーム用のバッファに書く =====
	// インスタンス配列（VSがStructuredBufferとして読む）
	FrameUploadBuffer::Allocation instances = upload.PushArray(req.instances.data(), req.instances.size());
	// グループのマテリアル
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);

	// ===== バインド =====
	// VSのParticle
	cmdList->SetGraphicsRootShaderResourceView(rs.slotOf.at(RootBind::Particles), instances.gpuAddress);
	// マテリアル
	cmdList->SetGraphicsRootConstantBufferView(rs.slotOf.at(RootBind::Material), materialAddress);

	// quadをインスタンス数分
	UINT count = static_cast<UINT>(req.instances.size());
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmdList->IASetVertexBuffers(0, 1, &instance_->particleQuadVBV_);
	cmdList->IASetIndexBuffer(&instance_->particleQuadIBV_);
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(6, count, 0, 0, 0);
}


//=============================================================================
// 2Dスプライト描画
//=============================================================================
void RenderContext::DrawSprite(const SpriteRequest& req) {
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();

	// ===== このフレーム用のバッファに書く =====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);
	const UINT indexCount = BindQuad2d(cmdList, upload, req.vertices);

	// ===== ShaderConstantsバインド =====
	// RootSignatureID
	uint32_t prog = PSOManager::GetShaderProgramID(DrawCategory::Sprite);
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(prog);
	// Material
	cmdList->SetGraphicsRootConstantBufferView(rs.slotOf.at(RootBind::Material), materialAddress);

	// ===== Draw Call =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(indexCount, 1, 0, 0, 0);
}


//=============================================================================
// 2Dの文字描画
//=============================================================================
void RenderContext::DrawText2d(const TextRequest& req) {
	const uint32_t quadCount = static_cast<uint32_t>(req.vertices.size() / 4); // 1文字に頂点4つ
	if (quadCount == 0) {
		return;
	}
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();

	// ===== 頂点の番号（1文字に三角形2つ。スプライトと同じ並びを、4つずつずらして並べる）=====
	std::vector<uint32_t> indices;
	indices.reserve(static_cast<size_t>(quadCount) * 6);
	for (uint32_t i = 0; i < quadCount; ++i) {
		const uint32_t first = i * 4;
		indices.insert(indices.end(), {first + 0, first + 1, first + 2, first + 1, first + 3, first + 2});
	}

	// ===== このフレーム用のバッファに書く =====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);
	FrameUploadBuffer::Allocation vertices = upload.PushArray(req.vertices.data(), req.vertices.size());
	FrameUploadBuffer::Allocation indexBuffer = upload.PushArray(indices.data(), indices.size());

	// ===== ジオメトリ =====
	D3D12_VERTEX_BUFFER_VIEW vbv{};
	vbv.BufferLocation = vertices.gpuAddress;
	vbv.SizeInBytes = static_cast<UINT>(vertices.size);
	vbv.StrideInBytes = sizeof(Vertex2dData);
	D3D12_INDEX_BUFFER_VIEW ibv{};
	ibv.BufferLocation = indexBuffer.gpuAddress;
	ibv.SizeInBytes = static_cast<UINT>(indexBuffer.size);
	ibv.Format = DXGI_FORMAT_R32_UINT;
	cmdList->IASetVertexBuffers(0, 1, &vbv);
	cmdList->IASetIndexBuffer(&ibv);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// ===== ShaderConstantsバインド =====
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(PSOManager::GetShaderProgramID(DrawCategory::Text));
	cmdList->SetGraphicsRootConstantBufferView(SlotOf(rs, RootBind::Material), materialAddress);

	// ===== Draw Call =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(static_cast<UINT>(indices.size()), 1, 0, 0, 0);
}


//=============================================================================
// 2Dの図形描画
//=============================================================================
void RenderContext::DrawVectorShape(const VectorShapeRequest& req) {
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();

	// ===== このフレーム用のバッファに書く（毎フレーム値が変わっても、確保済みのバッファの続きに書くだけ）=====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);
	const UINT indexCount = BindQuad2d(cmdList, upload, req.vertices);

	// ===== ShaderConstantsバインド =====
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(PSOManager::GetShaderProgramID(DrawCategory::VectorShape));
	cmdList->SetGraphicsRootConstantBufferView(SlotOf(rs, RootBind::Material), materialAddress);

	// ===== Draw Call =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(indexCount, 1, 0, 0, 0);
}


//=============================================================================
// 2Dの折れ線描画
//=============================================================================
void RenderContext::DrawPolyline(const PolylineRequest& req) {
	if (req.mesh == nullptr || req.indexCount == 0 || req.mesh->vertices.empty()) {
		return;
	}
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();
	const PolylineMeshData& mesh = *req.mesh;

	// ===== このフレーム用のバッファに書く（頂点は全部、番号は描く範囲だけ）=====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(req.materialData);
	FrameUploadBuffer::Allocation vertices = upload.PushArray(mesh.vertices.data(), mesh.vertices.size());
	FrameUploadBuffer::Allocation indices = upload.PushArray(mesh.indices.data() + req.indexStart, req.indexCount);

	// ===== ジオメトリ =====
	D3D12_VERTEX_BUFFER_VIEW vbv{};
	vbv.BufferLocation = vertices.gpuAddress;
	vbv.SizeInBytes = static_cast<UINT>(vertices.size);
	vbv.StrideInBytes = sizeof(VertexPolylineData);
	D3D12_INDEX_BUFFER_VIEW ibv{};
	ibv.BufferLocation = indices.gpuAddress;
	ibv.SizeInBytes = static_cast<UINT>(indices.size);
	ibv.Format = DXGI_FORMAT_R32_UINT;
	cmdList->IASetVertexBuffers(0, 1, &vbv);
	cmdList->IASetIndexBuffer(&ibv);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// ===== ShaderConstantsバインド（VS と PS の両方が同じ定数を読む）=====
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(PSOManager::GetShaderProgramID(DrawCategory::Polyline));
	cmdList->SetGraphicsRootConstantBufferView(SlotOf(rs, RootBind::Material), materialAddress);

	// ===== Draw Call =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawIndexedInstanced(req.indexCount, 1, 0, 0, 0);
}


//=============================================================================
// Line3D描画
//=============================================================================
void RenderContext::DrawLines(const LineRequest& req, uint32_t programId, const MaterialLineData& material) {
	// 奇数は切り捨て。描く線が無ければ何もしない
	size_t vertexCount = req.vertices.size() & ~size_t(1);
	if (vertexCount == 0) {
		return;
	}
	auto* cmdList = DirectXCommon::GetCommandList();
	FrameUploadBuffer& upload = CurrentUpload();
	const RootSignatureInfo& rs = PSOManager::GetRootSignatureInfo(programId);

	// ===== このフレーム用のバッファに書く =====
	D3D12_GPU_VIRTUAL_ADDRESS materialAddress = upload.PushConstant(material);
	FrameUploadBuffer::Allocation vertices = upload.PushArray(req.vertices.data(), vertexCount);

	// ===== ジオメトリ =====
	// VertexBufferView
	D3D12_VERTEX_BUFFER_VIEW vbv{};
	vbv.BufferLocation = vertices.gpuAddress;
	vbv.SizeInBytes = static_cast<UINT>(vertices.size);
	vbv.StrideInBytes = sizeof(VertexLineData);
	cmdList->IASetVertexBuffers(0, 1, &vbv);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);

	// ===== ShaderConstantsバインド =====
	// Material
	cmdList->SetGraphicsRootConstantBufferView(rs.slotOf.at(RootBind::Material), materialAddress);
	// 線の行列（1つだけ）
	BindObjectTransforms(cmdList, rs, upload, {&req.objectTransformData, 1});

	// ===== Draw Call =====
	DirectXCommon::IncrementDrawCallCount();
	cmdList->DrawInstanced(static_cast<UINT>(vertexCount), 1, 0, 0);
}


//=============================================================================
// 初期化（内部）
//=============================================================================
void RenderContext::InitInternal() {
	// ===== 描画ごとに増えるデータの置き場（枠ごとに1つ） =====
	// 名前に枠の番号を入れる（PIX・DRED のログで、どちらの枠か分かるように）
	for (size_t i = 0; i < frameUploadBuffers_.size(); ++i) {
		frameUploadBuffers_[i].Initialize(kFrameUploadBytes, std::format("frameUploadBuffers_[{}]", i));
	}
	// ライトは専用のバッファを持たない（最初に描くときに、今の枠の置き場へ書く）

	// ===== パーティクル用の共通Quad =====
	// 頂点フォーマットは Particle の InputLayout（POSITION + TEXCOORD） = VertexParticleData
	const std::array<Vertex2dData, 4> quadVertices = {
	    {
            {{-0.5f, +0.5f, 0.0f, 1.0f}, {0.0f, 0.0f}}, // 左上
	        {{+0.5f, +0.5f, 0.0f, 1.0f}, {1.0f, 0.0f}}, // 右上
	        {{-0.5f, -0.5f, 0.0f, 1.0f}, {0.0f, 1.0f}}, // 左下
	        {{+0.5f, -0.5f, 0.0f, 1.0f}, {1.0f, 1.0f}}, // 右下
	    }
    };
	const std::array<uint32_t, 6> quadIndices = {0, 1, 2, 1, 3, 2};
	// 二度と書き換えないので、モデルと同じ GPU 常駐バッファにする（毎フレーム GPU から読むので、Upload ヒープより速い）
	particleQuadVBV_ = UploadContext::CreateVertexBuffer(quadVertices, particleQuadVB_, L"ParticleQuadVB");
	particleQuadIBV_ = UploadContext::CreateIndexBuffer(quadIndices, particleQuadIB_, L"ParticleQuadIB");
	UploadContext::Flush(); // 送り終わるまで待つ
}


//=============================================================================
// GPUページフォルトのアドレスをどのリソースが原因かログに出力する
//=============================================================================
void RenderContext::LogFaultResource(D3D12_GPU_VIRTUAL_ADDRESS faultVA) {
	// 解放後に呼ばれたときは調べない
	if (!instance_) {
		return;
	}

	// --- faultVA がそのバッファの中なら、ログに出して true ---
	const auto logIfInside = [faultVA](const std::string& name, ID3D12Resource* resource) {
		if (!resource) {
			return false;
		}
		const D3D12_GPU_VIRTUAL_ADDRESS base = resource->GetGPUVirtualAddress(); // GPUアドレス
		const UINT64 size = resource->GetDesc().Width;                           // バッファのバイトサイズ
		if (faultVA < base || faultVA >= base + size) {
			return false;
		}
		LogManager::Error(std::format("[DRED] fault VA is inside '{}'  offset = {} / {} bytes", name, faultVA - base, size));
		return true;
	};

	// --- 枠ごとの置き場（使っていた範囲より後ろなら、確保していない場所を読んでいる）---
	for (size_t i = 0; i < instance_->frameUploadBuffers_.size(); ++i) {
		const FrameUploadBuffer& upload = instance_->frameUploadBuffers_[i];
		if (logIfInside(std::format("frameUploadBuffers_[{}]", i), upload.GetResource())) {
			LogManager::Error(std::format("[DRED] frameUploadBuffers_[{}] used = {} bytes（今書いている枠は {}）", i, upload.GetUsedBytes(), instance_->frameIndex_));
			return;
		}
	}
	// --- パーティクル用の共通Quad ---
	if (logIfInside("particleQuadVB_", instance_->particleQuadVB_.Get()) || logIfInside("particleQuadIB_", instance_->particleQuadIB_.Get())) {
		return;
	}
	LogManager::Error("[DRED] fault VA does not match any RenderContext buffer");
}