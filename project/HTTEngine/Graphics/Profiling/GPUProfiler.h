#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>
#include <cstdint>

#include <wrl.h>
#include <d3d12.h>

#include "HTTEngine/Graphics/GPU/DirectXCommon.h"

/// <summary>
/// GPUが各処理にかけた時間を測るプロファイラ
/// <para>tick は枠（DirectXCommon::kFramesInFlight）ごとのクエリヒープ・読み戻しのバッファに入れ、GPU が終わった枠の物だけを読む。
/// そのため、表示は1フレーム遅れる（1つ前のフレームの時間）</para>
/// </summary>
class GPUProfiler {
public:
	// ===== Passkey Idiom =====
	class ConstructorKey {
	private:
		ConstructorKey() = default;
		friend class GPUProfiler;
	};
	explicit GPUProfiler(ConstructorKey) {} // 鍵を受け取るコンストラクタ

	// 1区間の計測結果
	struct Result {
		std::string name;
		double ms;
	};

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name = "maxScopes">1フレームで測れる区間の最大数</param>
	static void Initialize(UINT maxScopes = 128);
	// 解放（GPU を待った後に呼ぶ）
	static void Release();

	// フレームの最初に呼ぶ（Release でも）。今の枠を選び、使った区間数のカウンタを0に戻す
	static void BeginFrame();

	/// <summary>
	/// 区間の開始
	/// </summary>
	static uint32_t Begin(ID3D12GraphicsCommandList* cmd, const char* name);
	
	// 区間の終了
	static void End(ID3D12GraphicsCommandList* cmd, uint32_t scopeIndex);
	
	// 記録したtickを、今の枠の ReadbackBuffer へコピーする
	// コマンドリストをCloseする前に呼ぶこと
	static void Resolve(ID3D12GraphicsCommandList* cmd);
	
	// GPU が終わった枠（DirectXCommon::MoveToNextFrame で待った枠）の tick を ms に変換して results_ にいれる
	// MoveToNextFrame の後、次の BeginFrame の前に呼ぶ
	static void Readback();

	static const std::vector<Result>& GetResults() { return instance_->results_; };

private:
	// ===== 1つの枠の計測 =====
	struct FrameQueries {
		Microsoft::WRL::ComPtr<ID3D12QueryHeap> queryHeap;     // GPUのtickを記録する
		Microsoft::WRL::ComPtr<ID3D12Resource> readbackBuffer; // クエリ結果（tick群）を読むバッファ
		UINT64* mappedTicks = nullptr;                         // ReadbackBufferを永続マップしたポインタ
		std::vector<std::string> names;                        // 各区間の名前
		UINT scopeCount = 0;                                   // この枠のフレームで使った区間数
	};

	// シングルトン
	friend struct std::default_delete<GPUProfiler>;
	~GPUProfiler() = default;
	GPUProfiler(const GPUProfiler&) = delete;
	GPUProfiler& operator=(const GPUProfiler&) = delete;
	static std::unique_ptr<GPUProfiler> instance_;

	// 今記録している枠
	static FrameQueries& Current() { return instance_->frames_[instance_->frameIndex_]; }

	std::array<FrameQueries, DirectXCommon::kFramesInFlight> frames_; // 枠ごとの計測
	uint32_t frameIndex_ = 0;      // 今記録している枠（BeginFrame で DirectXCommon の枠に合わせる）
	UINT64 frequency_ = 0;         // GPUのtickが1秒に何回進むか
	UINT maxScopes_ = 0;           // 測れる区間の最大数
	std::vector<Result> results_;  // 換算後の結果一覧
};
