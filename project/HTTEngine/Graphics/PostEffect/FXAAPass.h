#pragma once
#include <cstdint>
#include <d3d12.h>
#include <wrl.h>
#include "HTTEngine/Graphics/RenderTarget/RenderTexture.h"
#include "HTTEngine/Graphics/Pipeline/RootSignatureManager.h"

/// <summary>
/// FXAA の途中を、目で確かめる用に出す
/// </summary>
enum class FXAADebugView {
	None,  // ふつうに掛ける
	Edges, // 混ぜた所だけを色で出す（赤＝横向きの縁・緑＝縦向きの縁。濃いほど多く混ぜた。縁でない所は暗くした元の絵）
};


/// <summary>
/// FXAA（1 枚の絵の明るさの差から縁を探し、縁を横切る向きに隣と混ぜるアンチエイリアス）
/// <para>HDR の絵を 0〜1 に縮めてから掛け、後で戻す（シェーダーは Post/AntiAliasing/ の下）</para>
/// </summary>
class FXAAPass {
public:
	// --- 調整項目（GlobalVariables から入る。初めの値は FXAA 3.11 と同じ）---
	float kSubpix = 0.75f;             // 細かいギザギザ（1 ピクセルの点・線）をぼかす強さ（0〜1）。下げるとくっきり、上げるとなめらか
	float kEdgeThreshold = 0.166f;     // 縁とみなす明るさの差（近くの一番明るい所に対する割合）。0.125 で多く拾う・0.25 で少し
	float kEdgeThresholdMin = 0.0833f; // 暗い所で、これより小さい差は縁としない（暗い所の細かい模様を残す）
	FXAADebugView debugView = FXAADebugView::None;

	void Initialize();

	/// <summary>
	/// source を読んで、アンチエイリアスを掛けた絵を output へ描く
	/// </summary>
	/// <param name="source">掛ける前の絵（HDR。PS で読める状態）</param>
	/// <param name="encoded">途中で縮めた絵を置く作業用の絵（source・output と同じ大きさの HDR。source と同じ絵は渡さない）</param>
	/// <param name="output">描く先（HDR。source と同じ絵でもよい。source は縮めるパスで読み終わっている）</param>
	/// <param name="exposure">露出（画面で見える明るさで縁を探すため、縮める前に掛け、戻した後に割る）</param>
	void Render(RenderTexture& source, RenderTexture& encoded, RenderTexture& output, float exposure);

private:
	// シェーダーの FXAAParam と同じ並びにすること
	struct Param {
		float texelSize[2] = {0.0f, 0.0f}; // 1 ピクセルの UV（1/幅, 1/高さ）
		uint32_t sourceIndex = 0;          // HDR の絵（縮めるパスが読む）
		uint32_t encodedIndex = 0;         // 縮めた絵（FXAA のパスが読む。a に明るさ）
		float exposure = 1.0f;
		float subpix = 0.75f;
		float edgeThreshold = 0.166f;
		float edgeThresholdMin = 0.0833f;
		uint32_t debugView = 0; // FXAADebugView の番号
		float padding[3] = {0.0f, 0.0f, 0.0f};
	};
	static_assert(sizeof(Param) == 48, "シェーダーの FXAAParam（16 バイト × 3）と大きさをそろえる");

	void CreateRootSignature();
	Microsoft::WRL::ComPtr<ID3D12PipelineState> CreatePSO(const char* psName);
	void Draw(RenderTexture& target, ID3D12PipelineState* pso, D3D12_GPU_VIRTUAL_ADDRESS paramCB); // 描く先を張り、その大きさで三角形を 1 枚描く

	RootSignatureInfo rsInfo_{};
	Microsoft::WRL::ComPtr<ID3D12PipelineState> encodePSO_; // 0：縮める（HDR → 0〜1。a に明るさ）
	Microsoft::WRL::ComPtr<ID3D12PipelineState> fxaaPSO_;   // 1：FXAA を掛けて、HDR へ戻す
};
