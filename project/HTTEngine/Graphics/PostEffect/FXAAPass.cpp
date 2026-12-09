#include "FXAAPass.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/Pipeline/ShaderPackageLoader.h"
#include "HTTEngine/Graphics/Profiling/GPUScope.h"
#include "HTTEngine/Graphics/Renderer/RenderContext.h"

using namespace Microsoft::WRL;

//=============================================================================
// 初期化
//=============================================================================
void FXAAPass::Initialize() {
	CreateRootSignature();
	encodePSO_ = CreatePSO("FXAAEncodePS");
	fxaaPSO_ = CreatePSO("FXAAPS");
	LogManager::Log("Initialized");
}


//=============================================================================
// RootSignature / PSO
//=============================================================================
// ===== RootSignature =====
// 2 つのパスで共有する（どちらも gFXAA・gTextures・gSamplerClamp だけ。全部を使う FXAAPS の反射から作る）
void FXAAPass::CreateRootSignature() {
	const ShaderReflection& vs = ShaderPackageLoader::GetShaderReflection("FullscreenVS");
	const ShaderReflection& ps = ShaderPackageLoader::GetShaderReflection("FXAAPS");
	auto resources = RootSignatureManager::MergeStages(vs.resources, ps.resources);
	rsInfo_ = RootSignatureManager::MakeRootSignatureInfo(resources);
}

// ===== PSO =====
ComPtr<ID3D12PipelineState> FXAAPass::CreatePSO(const char* psName) {
	IDxcBlob* vs = ShaderPackageLoader::GetShaderReflection("FullscreenVS").blob.Get();
	IDxcBlob* ps = ShaderPackageLoader::GetShaderReflection(psName).blob.Get();

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rsInfo_.rootSignature.Get();
	desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
	desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
	desc.InputLayout = {nullptr, 0}; // 頂点バッファを使わない
	desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.DepthStencilState.DepthEnable = FALSE;
	desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
	desc.NumRenderTargets = 1;
	// 縮めた絵も、戻した絵も HDR（PostProcess の work_・customWork_）
	desc.RTVFormats[0] = RenderTexture::ToDXGIFormat(RenderTextureFormat::HDR);
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

	ComPtr<ID3D12PipelineState> pso;
	HRESULT hr = DirectXCommon::GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
	HTT_ASSERT_MSG(SUCCEEDED(hr), "FXAA PSO作成失敗");
	return pso;
}


//=============================================================================
// 描画
//=============================================================================
// ===== 掛ける =====
void FXAAPass::Render(RenderTexture& source, RenderTexture& encoded, RenderTexture& output, float exposure) {
	HTT_ASSERT_MSG(&source != &encoded, "縮めた絵の置き場に、元の絵と同じ絵は渡せません（読みながら書くことになる）");
	GPU_SCOPE(DirectXCommon::GetCommandList(), "FXAA");

	// --- 2 つのパスで同じ値を使うので、番号を両方入れて 1 回だけ送る ---
	Param param;
	param.texelSize[0] = 1.0f / static_cast<float>(source.GetWidth());
	param.texelSize[1] = 1.0f / static_cast<float>(source.GetHeight());
	param.sourceIndex = source.GetSRVSlot();
	param.encodedIndex = encoded.GetSRVSlot();
	param.exposure = (exposure > 0.0f) ? exposure : 1.0f; // 0 だと戻すときに割れない
	param.subpix = kSubpix;
	param.edgeThreshold = kEdgeThreshold;
	param.edgeThresholdMin = kEdgeThresholdMin;
	param.debugView = static_cast<uint32_t>(debugView);
	const D3D12_GPU_VIRTUAL_ADDRESS paramCB = RenderContext::PushFrameConstant(param);

	// --- 0. 縮める（source → encoded）---
	Draw(encoded, encodePSO_.Get(), paramCB);
	// --- 1. FXAA を掛けて戻す（encoded → output）---
	Draw(output, fxaaPSO_.Get(), paramCB);
}

// ===== 1 つのパス =====
void FXAAPass::Draw(RenderTexture& target, ID3D12PipelineState* pso, D3D12_GPU_VIRTUAL_ADDRESS paramCB) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// --- 描く先を張り、ビューポートをその大きさに合わせる ---
	target.PreDraw();
	D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(target.GetWidth()), static_cast<float>(target.GetHeight()), 0.0f, 1.0f};
	D3D12_RECT scissor{0, 0, static_cast<LONG>(target.GetWidth()), static_cast<LONG>(target.GetHeight())};
	cmdList->RSSetViewports(1, &viewport);
	cmdList->RSSetScissorRects(1, &scissor);

	// --- バインドして、頂点バッファなしで画面全体を覆う三角形を 1 枚 ---
	const D3D12_GPU_DESCRIPTOR_HANDLE heapStart = DirectXCommon::BindSRVHeap(cmdList);
	cmdList->SetGraphicsRootSignature(rsInfo_.rootSignature.Get());
	cmdList->SetPipelineState(pso);
	cmdList->SetGraphicsRootConstantBufferView(rsInfo_.slotOf.at(RootBind::FXAA), paramCB);
	cmdList->SetGraphicsRootDescriptorTable(rsInfo_.slotOf.at(RootBind::BindlessTexture), heapStart);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	cmdList->DrawInstanced(3, 1, 0, 0);

	// 次のパス（とレンズ）が PS で読める状態に戻す
	target.PostDraw();
}
