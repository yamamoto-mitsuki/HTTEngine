#include "HTTEngine/Graphics/Profiling/GPUProfiler.h"
#include <algorithm>
#include <format>
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/GpuResources.h"

// 静的メンバ変数
std::unique_ptr<GPUProfiler> GPUProfiler::instance_ = nullptr;


//=============================================================================
// 初期化
//=============================================================================
void GPUProfiler::Initialize(UINT maxScopes) { 
	HTT_ASSERT_MSG(instance_ == nullptr, "Initialize()が2回以上呼ばれています");
	instance_ = std::make_unique<GPUProfiler>(ConstructorKey());

	auto* device = DirectXCommon::GetDevice();
	instance_->maxScopes_ = maxScopes; 
	// --- 枠ごとに、クエリヒープと読み戻しのバッファを作る（GPU がまだ書いている枠の tick を、CPU が読まないように）---
	for (size_t i = 0; i < instance_->frames_.size(); ++i) {
		FrameQueries& frame = instance_->frames_[i];
		frame.names.resize(maxScopes);
		// クエリヒープ
		D3D12_QUERY_HEAP_DESC queryDesc{};
		queryDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
		queryDesc.Count = maxScopes * 2;
		device->CreateQueryHeap(&queryDesc, IID_PPV_ARGS(&frame.queryHeap));
		frame.queryHeap->SetName(std::format(L"GPUProfiler_TimestampQueryHeap{}", i).c_str());
		// ReadbackBuffer
		frame.readbackBuffer = GpuResources::CreateReadbackBuffer(maxScopes * 2 * sizeof(UINT64));
		frame.readbackBuffer->SetName(std::format(L"GPUProfiler_ReadbackBuffer{}", i).c_str());
		frame.readbackBuffer->Map(0, nullptr, reinterpret_cast<void**>(&frame.mappedTicks));
	}
	// 換算係数（1秒あたりのtick数）
	DirectXCommon::GetCommandQueue()->GetTimestampFrequency(&instance_->frequency_);
	LogManager::Log("Initialized");
}

//=============================================================================
// 解放
//=============================================================================
// GPU がまだ書いているかもしれないので、Engine::Finalize の最初の WaitForGPU の後に呼ぶ
void GPUProfiler::Release() { instance_.reset(); }

//=============================================================================
// フレームの最初に呼ぶ
//=============================================================================
void GPUProfiler::BeginFrame() {
	// 今の枠（その枠を前に使ったフレームの tick は、MoveToNextFrame の後の Readback で読み終わっている）
	instance_->frameIndex_ = DirectXCommon::GetFrameIndex();
	Current().scopeCount = 0;
}

//=============================================================================
// 区間開始
//=============================================================================
uint32_t GPUProfiler::Begin(ID3D12GraphicsCommandList* cmd, const char* name) { 
	FrameQueries& frame = Current();
	uint32_t index = frame.scopeCount++; 
	if (index >= instance_->maxScopes_) {
		return index;
	}
	frame.names[index] = name;
	// 開始tick
	cmd->EndQuery(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index * 2);
	return index;
}

//=============================================================================
// 区間終了
//=============================================================================
void GPUProfiler::End(ID3D12GraphicsCommandList* cmd, uint32_t scopeIndex) { 
	if (scopeIndex >= instance_->maxScopes_) {
		return;
	}
	// 終了tick
	cmd->EndQuery(Current().queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, scopeIndex * 2 + 1);
}

//=============================================================================
// 記録したtickを ReadbackBufferへコピー
//=============================================================================
void GPUProfiler::Resolve(ID3D12GraphicsCommandList* cmd) {
	const FrameQueries& frame = Current();
	// 早期リターン
	if (frame.scopeCount == 0) {
		return;
	}
	UINT count = std::min(frame.scopeCount, instance_->maxScopes_) * 2;
	// Queryヒープの内容を、この枠のReadbackバッファへコピー
	cmd->ResolveQueryData(frame.queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, count, frame.readbackBuffer.Get(), 0);
}

//=============================================================================
// msに変換してresults_にいれる
//=============================================================================
void GPUProfiler::Readback() {
	instance_->results_.clear(); 
	// MoveToNextFrame の後の今の枠は、GPU が終わった（待った）枠。中身は1つ前のフレームの tick
	const FrameQueries& frame = instance_->frames_[DirectXCommon::GetFrameIndex()];
	UINT count = std::min(frame.scopeCount, instance_->maxScopes_);
	// 早期リターン
	if (count == 0 || instance_->frequency_ == 0) {
		return;
	}
	// 永続ポインタから読む
	for (UINT i = 0; i < count; ++i) {
		UINT64 begin = frame.mappedTicks[i * 2];
		UINT64 end = frame.mappedTicks[i * 2 + 1];
		double ms = (end > begin) ? double(end - begin) * 1000.0 / double(instance_->frequency_) : 0.0;
		instance_->results_.push_back({frame.names[i], ms});
	}
}
