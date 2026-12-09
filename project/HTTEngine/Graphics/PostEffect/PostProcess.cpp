#include "PostProcess.h"
#include "HTTEngine/UI/GlobalVariables.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/Profiling/GPUScope.h"
#include "HTTEngine/Graphics/Renderer/RenderQueue.h"

//=============================================================================
// 初期化
//=============================================================================
void PostProcess::Initialize(uint32_t width, uint32_t height) {
	// どちらも HDR（シーンの絵のまま、1 を超える明るさを残す。画面の 0〜1 に収めるのは最後のレンズのパス）
	depthOfFieldRT_ = std::make_unique<RenderTexture>(width, height, RenderTextureFormat::HDR, false);
	work_ = std::make_unique<RenderTexture>(width, height, RenderTextureFormat::HDR, false);
	customWork_ = std::make_unique<RenderTexture>(width, height, RenderTextureFormat::HDR, false);
	depthOfField_.Initialize(width, height);
	bloom_.Initialize(width, height);
	lens_.Initialize();
	fxaa_.Initialize();
	RegisterGV();
	GlobalVariables::GetInstance()->LoadGroup("PostEffect"); // 保存済みがあれば読む
	ApplyGV();
	LogManager::Log(std::format("PostEffect Bloom={} Lens={} Threshold={:.2f} Intensity={:.2f} Vignette={:.2f} ToneMap={} Exposure={:.2f} Saturation={:.2f} AntiAliasing={}", kBloomEnabled, kLensEnabled,
	        bloom_.kThreshold, bloom_.kIntensity, lens_.kVignette, static_cast<int>(lens_.toneMap), lens_.kExposure, lens_.kSaturation, static_cast<int>(antiAliasing_)));
}

//=============================================================================
// 準備（描画先を張り替えるので、この後に描画先を設定すること）
//=============================================================================
void PostProcess::Prepare(RenderTexture& scene, RenderTexture& depthSource, const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB, const PostOverrides& cameraOverrides,
    PostEffectMode mode) {
	ApplyGV(); // ImGuiでいじった値がその場で効くように毎フレーム反映する
	ApplyCameraOverrides(cameraOverrides);
	source_ = &scene;

	// --- ブルーム：明るい所を滲ませて work_ へ合成する ---
	if (mode != PostEffectMode::None && isBloomActive_) {
		bloom_.Record(scene);
		work_->PreDraw();
		bloom_.Composite(scene, static_cast<float>(work_->GetWidth()), static_cast<float>(work_->GetHeight()));
		work_->PostDraw();
		source_ = work_.get();
	}

	// --- 自分のポストエフェクト：Game ビュー・製品版だけ（Scene ビューは、レンズと同じく掛けない。ギズモ・クリックの位置とずれる効果があるため）---
	if (mode == PostEffectMode::All) {
		ApplyCustomEffects(depthSource, windowTitle, cameraCB);
	}

	// --- アンチエイリアス：HDR の最後（レンズの前）。Scene ビューにも掛ける（絵が動かないので、ギズモ・クリックの位置とずれない）---
	if (mode != PostEffectMode::None) {
		ApplyAntiAliasing();
	}
}

//=============================================================================
// 自分のポストエフェクト（ブルームの後・レンズの前。HDR のうちに掛ける）
//=============================================================================
void PostProcess::ApplyCustomEffects(RenderTexture& depthSource, const std::wstring& windowTitle, D3D12_GPU_VIRTUAL_ADDRESS cameraCB) {
	RenderQueue::GatherPostEffects(windowTitle, customEffects_);
	if (customEffects_.empty()) {
		return; // 1つも無ければ今までと同じ道（深度を読む状態にも切り替えない）
	}
	GPU_SCOPE(DirectXCommon::GetCommandList(), "Post Effect (Custom)");

	// --- 共通の値（前の段の絵の番号は、効果ごとに入れ替える）---
	PostEffectFrameData frame;
	const float width = static_cast<float>(work_->GetWidth());
	const float height = static_cast<float>(work_->GetHeight());
	frame.depthIndex = depthSource.GetDepthSRVSlot();
	frame.screenSize = {width, height};
	frame.texelSize = {1.0f / width, 1.0f / height};
	frame.aspect = width / height;

	// 深度を PS から読める状態にする（ギズモの線と同じ使い方。読み終わったら書く状態に戻す）
	depthSource.BeginShaderRead();
	for (const PostEffectRequest* effect : customEffects_) {
		// 描く先は、今読む絵（source_）でない方の作業用の絵。3D の絵（scene）には書かない（後でギズモの線が、その深度を読む）
		RenderTexture* target = OtherWork(source_);
		frame.sourceIndex = source_->GetSRVSlot();
		target->PreDraw();
		RenderQueue::FlushPostEffect(*effect, frame, cameraCB);
		target->PostDraw();
		source_ = target; // 次の効果・レンズは、今描いた絵を読む
	}
	depthSource.EndShaderRead();
}

//=============================================================================
// アンチエイリアス（自分のポストエフェクトの後・レンズの前。HDR のうちに、ゲームの解像度のまま掛ける）
//=============================================================================
void PostProcess::ApplyAntiAliasing() {
	if (antiAliasing_ == AntiAliasingMode::None) {
		return;
	}
	// 縮めた絵の置き場は source_ でない方、描く先はその反対（source_ と同じ絵になってもよい。source_ は縮めるパスで読み終わる）
	// 3D の絵（scene）には書かない（後でギズモの線が、その深度を読む）。source_ が scene なら、縮めた絵は work_・描く先は customWork_
	RenderTexture* encoded = OtherWork(source_);
	RenderTexture* output = OtherWork(encoded);
	fxaa_.Render(*source_, *encoded, *output, lens_.kExposure); // 露出はカメラの上書きを混ぜた後の値（画面で見える明るさで縁を探す）
	source_ = output;
}

// ===== 作業用の絵のうち、current でない方 =====
RenderTexture* PostProcess::OtherWork(const RenderTexture* current) const {
	return (current == work_.get()) ? customWork_.get() : work_.get();
}

//=============================================================================
// フレームの終わり
//=============================================================================
void PostProcess::EndFrame() {
	bloom_.ClearAdditions();
	lens_.ClearAdditions();
}

//=============================================================================
// 被写界深度（3D の途中で掛ける）
//=============================================================================
// ブルームより先（ぼけた明るい所が、ぼけた形のまま光るように）
RenderTexture* PostProcess::ApplyDepthOfField(RenderTexture& scene, const Camera& camera, const DepthOfFieldSettings& settings) {
	depthOfField_.Record(scene, camera, settings);
	depthOfFieldRT_->PreDraw();
	depthOfField_.Composite(static_cast<float>(depthOfFieldRT_->GetWidth()), static_cast<float>(depthOfFieldRT_->GetHeight()));
	// この後に描く半透明が、不透明な物の後ろに隠れるように、scene の深度を張る（Composite の中で、深度は書く状態に戻っている）
	depthOfFieldRT_->BindWithDepthOf(scene);
	return depthOfFieldRT_.get();
}

//=============================================================================
// 最終出力（描画先は呼び出し側が設定済み）
//=============================================================================
void PostProcess::Composite(const ViewRect& rect, PostEffectMode mode) {
	// 切っていても最終出力として通す（HDR の絵を、露出・トーンマップで画面の 0〜1 に収めるのもここ）
	// 色の調整は Scene ビュー（NoLens）にも掛ける（色は絵の歪みと違い、ギズモ・クリックの位置とずれないので。Unity の Scene ビューと同じ）
	const bool useLens = (mode == PostEffectMode::All) && isLensActive_;
	const bool useColorAdjust = (mode != PostEffectMode::None);
	lens_.Render(*source_, rect, useLens, useColorAdjust);
}

//=============================================================================
// 調整項目
//=============================================================================
void PostProcess::RegisterGV() {
	auto post = GlobalVariables::GetInstance()->Group("PostEffect");

	post.Category("Bloom")
	    .Add("Enabled", kBloomEnabled)
	    .Add("Threshold", bloom_.kThreshold)
	    .Add("Knee", bloom_.kKnee)
	    .Add("Intensity", bloom_.kIntensity)
	    // ぼかし方（Dual：今までの／Kawase：川瀬式）と、川瀬式の段ごとの重み（Weight1 が 1/4 の段 … Weight4 が 1/32 の段）
	    .Add("Mode", GlobalVariables::MakeEnumCombo(bloom_.mode))
	    .Add("Weight1", bloom_.kKawaseWeights[0])
	    .Add("Weight2", bloom_.kKawaseWeights[1])
	    .Add("Weight3", bloom_.kKawaseWeights[2])
	    .Add("Weight4", bloom_.kKawaseWeights[3]);
	post.Category("Lens")
		.Add("Enabled", kLensEnabled)
		.Add("Distortion", lens_.kDistortion)
		.Add("Aberration", lens_.kAberration)
		.Add("RadialBlur", lens_.kRadialBlur)
		.Add("Vignette", lens_.kVignette);
	// 露出・トーンマップ（HDR の絵 → 画面）。Enabled は無い（3D の絵は HDR なので、いつも掛ける。None なら 1 で切るだけ＝今までの見た目）
	// Dither は画面の 256 段に丸める前に粒を足して、ビネット・空のようななめらかな明るさが帯（等高線）に見えないようにする（0/1。初めは 1）
	post.Category("ToneMap")
		.Add("Mode", GlobalVariables::MakeEnumCombo(lens_.toneMap))
		.Add("Exposure", lens_.kExposure)
		.Add("Dither", kDitherEnabled);
	// 色の調整。Enabled は無い（Saturation 1 で何も変わらない＝切ったのと同じ）
	post.Category("ColorAdjust")
		.Add("Saturation", lens_.kSaturation);
	// アンチエイリアス。Mode が None なら掛けない。Subpix 以下は FXAA の調整（初めの値は FXAA 3.11 と同じ）
	// Debug を Edges にすると、FXAA が混ぜた所だけを色で出す（赤＝横向きの縁・緑＝縦向きの縁）
	post.Category("AntiAliasing")
		.Add("Mode", GlobalVariables::MakeEnumCombo(antiAliasing_))
		.Add("Subpix", fxaa_.kSubpix)
		.Add("EdgeThreshold", fxaa_.kEdgeThreshold)
		.Add("EdgeThresholdMin", fxaa_.kEdgeThresholdMin)
		.Add("Debug", GlobalVariables::MakeEnumCombo(fxaa_.debugView));
}

void PostProcess::ApplyGV() {
	auto gv = GlobalVariables::GetInstance();
	auto s = "PostEffect";
	kBloomEnabled = gv->Get<int32_t>(s, "Bloom", "Enabled");
	bloom_.kThreshold = gv->Get<float>(s, "Bloom", "Threshold");
	bloom_.kKnee = gv->Get<float>(s, "Bloom", "Knee");
	bloom_.kIntensity = gv->Get<float>(s, "Bloom", "Intensity");
	bloom_.mode = GlobalVariables::GetEnumCombo<BloomMode>(gv->Get<GlobalVariables::ComboItem>(s, "Bloom", "Mode"));
	bloom_.kKawaseWeights[0] = gv->Get<float>(s, "Bloom", "Weight1");
	bloom_.kKawaseWeights[1] = gv->Get<float>(s, "Bloom", "Weight2");
	bloom_.kKawaseWeights[2] = gv->Get<float>(s, "Bloom", "Weight3");
	bloom_.kKawaseWeights[3] = gv->Get<float>(s, "Bloom", "Weight4");

	kLensEnabled = gv->Get<int32_t>(s, "Lens", "Enabled");
	lens_.kDistortion = gv->Get<float>(s, "Lens", "Distortion");
	lens_.kAberration = gv->Get<float>(s, "Lens", "Aberration");
	lens_.kRadialBlur = gv->Get<float>(s, "Lens", "RadialBlur");
	lens_.kVignette = gv->Get<float>(s, "Lens", "Vignette");

	lens_.toneMap = GlobalVariables::GetEnumCombo<ToneMapMode>(gv->Get<GlobalVariables::ComboItem>(s, "ToneMap", "Mode"));
	lens_.kExposure = gv->Get<float>(s, "ToneMap", "Exposure");
	kDitherEnabled = gv->Get<int32_t>(s, "ToneMap", "Dither");
	lens_.dither = (kDitherEnabled != 0);

	lens_.kSaturation = gv->Get<float>(s, "ColorAdjust", "Saturation");

	antiAliasing_ = GlobalVariables::GetEnumCombo<AntiAliasingMode>(gv->Get<GlobalVariables::ComboItem>(s, "AntiAliasing", "Mode"));
	fxaa_.kSubpix = gv->Get<float>(s, "AntiAliasing", "Subpix");
	fxaa_.kEdgeThreshold = gv->Get<float>(s, "AntiAliasing", "EdgeThreshold");
	fxaa_.kEdgeThresholdMin = gv->Get<float>(s, "AntiAliasing", "EdgeThresholdMin");
	fxaa_.debugView = GlobalVariables::GetEnumCombo<FXAADebugView>(gv->Get<GlobalVariables::ComboItem>(s, "AntiAliasing", "Debug"));
}


//=============================================================================
// カメラごとの上書き
//=============================================================================
// 全体の設定で切ってある効果は「強さ 0」として混ぜる（上書きしたカメラの間だけ掛かり、補間の間は 0 からなめらかに強くなる）
void PostProcess::ApplyCameraOverrides(const PostOverrides& camera) {
	// --- ブルーム ---
	const bool isBloomEnabled = (kBloomEnabled != 0);
	bloom_.kThreshold = camera.Apply(PostParam::BloomThreshold, bloom_.kThreshold);
	bloom_.kKnee = camera.Apply(PostParam::BloomKnee, bloom_.kKnee);
	bloom_.kIntensity = camera.Apply(PostParam::BloomIntensity, isBloomEnabled ? bloom_.kIntensity : 0.0f);
	isBloomActive_ = isBloomEnabled || camera.HasAny({PostParam::BloomIntensity});
	// --- レンズ ---
	const bool isLensEnabled = (kLensEnabled != 0);
	lens_.kDistortion = camera.Apply(PostParam::LensDistortion, isLensEnabled ? lens_.kDistortion : 0.0f);
	lens_.kAberration = camera.Apply(PostParam::LensAberration, isLensEnabled ? lens_.kAberration : 0.0f);
	lens_.kRadialBlur = camera.Apply(PostParam::LensRadialBlur, isLensEnabled ? lens_.kRadialBlur : 0.0f);
	lens_.kVignette = camera.Apply(PostParam::LensVignette, isLensEnabled ? lens_.kVignette : 0.0f);
	isLensActive_ = isLensEnabled || camera.HasAny({PostParam::LensDistortion, PostParam::LensAberration, PostParam::LensRadialBlur, PostParam::LensVignette});
	// --- 露出（切る設定が無いので、いつも混ぜる）---
	lens_.kExposure = camera.Apply(PostParam::Exposure, lens_.kExposure);
	// --- 色の調整（これも切る設定が無いので、いつも混ぜる）---
	lens_.kSaturation = camera.Apply(PostParam::Saturation, lens_.kSaturation);
}