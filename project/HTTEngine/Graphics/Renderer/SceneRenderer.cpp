#include "SceneRenderer.h"
#include "HTTEngine/Camera/Camera.h"
#include "HTTEngine/Diagnostics/LogManager.h"
#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/Profiling/GPUScope.h"
#include "HTTEngine/Graphics/RenderTarget/RenderTexture.h"
#include "HTTEngine/Graphics/RenderTarget/RenderWindow.h"
#include "HTTEngine/Graphics/Renderer/GameScreen.h"
#include "HTTEngine/Graphics/Renderer/RenderContext.h"
#include "HTTEngine/Graphics/Renderer/RenderQueue.h"
#include "HTTEngine/Scene/Skybox.h"

std::unique_ptr<SceneRenderer> SceneRenderer::instance_ = nullptr;


//=============================================================================
// 初期化 / 解放
//=============================================================================
// ===== 初期化 =====
void SceneRenderer::Initialize() {
	HTT_ASSERT_MSG(instance_ == nullptr, "Initialize()が2回以上呼ばれています");
	instance_ = std::make_unique<SceneRenderer>(ConstructorKey());
	// 天球生成。初期化はまだ
	instance_->skybox_ = std::make_unique<Skybox>();
	LogManager::Log("Initialized");
}

// ===== 天球 =====
void SceneRenderer::InitializeSkybox() { instance_->skybox_->Initialize(); }

// ===== ポストエフェクト =====
void SceneRenderer::InitializePost(uint32_t width, uint32_t height) {
	// 3D を描く置き場。HDR（1 を超える明るさを残す。3D の PSO の描画先の形式と同じ）。被写界深度が深度を読むので、深度を読める形で作る
	instance_->postRT_ = std::make_unique<RenderTexture>(width, height, RenderTextureFormat::HDR, true, true);
	instance_->postProcess_ = std::make_unique<PostProcess>();
	instance_->postProcess_->Initialize(width, height);
	// 影
	instance_->shadow_ = std::make_unique<ShadowRenderer>(width, height);
}

// ===== 解放 =====
void SceneRenderer::Release() { instance_.reset(); }

// ===== フレームの終わり =====
// 全部のウィンドウ・ビューを描いた後に1回だけ（ブルーム・レンズの上乗せを、全部のビューに届けてから消す）
void SceneRenderer::EndFrame() {
	if (instance_ != nullptr && instance_->postProcess_ != nullptr) {
		instance_->postProcess_->EndFrame();
	}
}

//=============================================================================
// ビューごとの設定
//=============================================================================
// ===== このビューだけの設定を覚える =====
void SceneRenderer::ApplyViewOptions(const SceneViewOptions& options) {
	instance_->viewOptions_ = options;
	RenderQueue::SetLayerVisible(DrawLayer::EditorGrid, options.editorGrid); // グリッドは描く物を1回だけ積み、ビューごとに飛ばす
	RenderQueue::SetLayerVisible(DrawLayer::EditorGizmo, options.editorGizmo); // ギズモは描く物を1回だけ積み、ビューごとに飛ばす
	RenderQueue::SetLayerVisible(DrawLayer::GameViewGuide, options.gameViewGuide); // Game ビューだけの線も同じ（Scene ビューで飛ばす）
	RenderQueue::SetSceneHiddenVisible(options.sceneHidden); // 目で隠した物も同じ（積むのは1回、Scene ビューだけ飛ばす）
}

// ===== このビューに掛けるカメラの上書き =====
PostOverrides SceneRenderer::GetViewPostOverrides() { return instance_->viewOptions_.cameraVolume ? instance_->cameraPostOverrides_ : PostOverrides{}; }

// ===== このビューに掛ける被写界深度 =====
DepthOfFieldSettings SceneRenderer::GetViewDepthOfField() {
	DepthOfFieldSettings settings = instance_->depthOfField_;
	const PostOverrides camera = GetViewPostOverrides();
	settings.focusOverride = camera[PostParam::FocusDistance];
	settings.focusRange = camera.Apply(PostParam::FocusRange, settings.focusRange);
	settings.farTransition = camera.Apply(PostParam::FarTransition, settings.farTransition);
	settings.nearTransition = camera.Apply(PostParam::NearTransition, settings.nearTransition);
	// 全体で切ってある被写界深度は「ぼけ 0」として混ぜる（Max Blur を上書きしたカメラの間だけ掛かる）
	settings.maxBlur = camera.Apply(PostParam::MaxBlur, settings.enabled ? settings.maxBlur : 0.0f);
	if (camera.HasAny({PostParam::MaxBlur})) {
		settings.enabled = settings.maxBlur > 0.0f;
	}
	settings.enabled = settings.enabled && instance_->viewOptions_.depthOfField;
	return settings;
}

// ===== このビューの背景 =====
SceneBackground SceneRenderer::GetViewBackground() { return instance_->viewOptions_.background.value_or(instance_->cameraBackground_); }

//=============================================================================
// Viewport と Scissorの設定
//=============================================================================
void SceneRenderer::SetViewportAndScissor(const ViewRect& rect) {
	D3D12_VIEWPORT vp{rect.x, rect.y, rect.width, rect.height, 0.0f, 1.0f};
	D3D12_RECT sc{static_cast<LONG>(rect.x), static_cast<LONG>(rect.y), static_cast<LONG>(rect.x + rect.width), static_cast<LONG>(rect.y + rect.height)};
	auto* cmdList = DirectXCommon::GetCommandList();
	cmdList->RSSetViewports(1, &vp);
	cmdList->RSSetScissorRects(1, &sc);
}


//=============================================================================
// シーン描画の本体
//=============================================================================
// ===== 3D。HDR の postRT_ へ描き、被写界深度まで掛けた絵を返す =====
// 3D の PSO は HDR の絵に描く形なので、ポストエフェクトを切ったビューもここを通る（その後、トーンマップだけ掛けて画面へ）
RenderTexture* SceneRenderer::RenderWorldForPost(const Camera* camera, D3D12_GPU_VIRTUAL_ADDRESS camCB, const std::wstring& windowTitle) {
	RenderTexture* work = instance_->postRT_.get();
	const ViewRect workRect = {0.0f, 0.0f, static_cast<float>(work->GetWidth()), static_cast<float>(work->GetHeight())};
	const DepthOfFieldSettings depthOfField = GetViewDepthOfField();
	// --- 影の深度 ---
	instance_->shadow_->RenderShadowMap(camera, instance_->directionalShadow_, windowTitle);
	// --- 不透明な物と空 ---
	work->PreDraw();
	SetViewportAndScissor(workRect);
	RenderOpaque(camera, camCB, windowTitle, *work);
	// --- 被写界深度を掛けないなら、そのまま半透明も描く ---
	if (!depthOfField.enabled || camera == nullptr) {
		RenderTransparent(camCB, windowTitle);
		work->PostDraw();
		return work;
	}
	// --- 被写界深度：ぼかした絵へ、元の深度で前後を比べながら半透明を描く ---
	work->PostDraw();
	RenderTexture* blurred = instance_->postProcess_->ApplyDepthOfField(*work, *camera, depthOfField);
	SetViewportAndScissor(workRect);
	RenderTransparent(camCB, windowTitle);
	blurred->PostDraw();
	return blurred;
}

// ===== 不透明な物・デカール・空 =====
void SceneRenderer::RenderOpaque(const Camera* camera, D3D12_GPU_VIRTUAL_ADDRESS camCB, const std::wstring& windowTitle, RenderTexture& work) {
	auto* cmdList = DirectXCommon::GetCommandList();
	// 先に手前の深度をそろえ、影の量の画面を作る
	if (camCB != 0) {
		RenderDepthPrepass(camCB, windowTitle, work);
	}
	RenderQueue::FlushOpaqueMesh(windowTitle, camCB, instance_->shadow_->PushOpaqueReceiver()); // 不透明Model（関数内で計測済み）
	// --- デカール：不透明な物の深度を読んで、箱の中にある所に塗る（空・粒より先。どちらも深度を書かないので塗られない）---
	// 深度は読むだけの窓口で結び直す（同じ深度を SRV で読みながら、ステンシルで受けない物を除く）
	if (camCB != 0 && RenderQueue::HasDecal()) {
		GPU_SCOPE(cmdList, "Decal");
		work.BeginDepthRead();
		RenderQueue::FlushDecal(windowTitle, camCB, work.GetDepthSRVSlot());
		work.EndDepthRead();
	}
	if (instance_->skybox_) {
		GPU_SCOPE(cmdList, "Skybox");
		instance_->skybox_->Draw(camera, camCB, GetViewBackground()); // 天球か1色（Camera の Background・Scene ビューの Skybox）
	}
	// UseDepthOfFieldの粒は、ここ（被写界深度の前）で描いて一緒にぼかす。深度は書かないので、ぼけ方は粒の後ろにある物の距離で決まる
	{
		GPU_SCOPE(cmdList, "Particle (Before DOF)");
		RenderQueue::FlushParticle(windowTitle, camCB, true);
	}
}

// ===== 深度プリパスと影の量の画面 =====
void SceneRenderer::RenderDepthPrepass(D3D12_GPU_VIRTUAL_ADDRESS camCB, const std::wstring& windowTitle, RenderTexture& work) { 
	auto* cmdList = DirectXCommon::GetCommandList();
	// --- 不透明な物の深度だけ ---
	{
		GPU_SCOPE(cmdList, "Depth Prepass");
		work.BindDepthOnly();
		RenderQueue::FlushDepthPrepass(windowTitle, camCB);
	}
	// --- 影の量の画面（今の深度をCSで読む）---
	instance_->shadow_->BuildShadowMask(work, camCB);
	// --- 色を塗る描画先に戻す ---
	work.BindColorAndDepth();
}


// ===== 深度を書かない物（半透明・線・パーティクル）=====
void SceneRenderer::RenderTransparent(D3D12_GPU_VIRTUAL_ADDRESS camCB, const std::wstring& windowTitle) {
	auto* cmdList = DirectXCommon::GetCommandList();
	RenderQueue::FlushTransparentMesh(windowTitle, camCB, instance_->shadow_->PushTransparentReceiver()); // 半透明Model（関数内で計算済み）
	{
		GPU_SCOPE(cmdList, "Line");
		RenderQueue::FlushLine(windowTitle, camCB);
	}
	{
		GPU_SCOPE(cmdList, "Particle");
		RenderQueue::FlushParticle(windowTitle, camCB, false); // 普通の粒（被写界深度の後。ぼけない）
	}
}

// ===== ギズモの線。トーンマップの後に重ねるので、選んだ色のまま出る（ブルームで光らない・被写界深度でぼけない）=====
// 描画先は 3D の絵（postRT_）と大きさが違うので、深度は結べない。postRT_ の深度を SRV で読める状態にして、シェーダーで比べる
void SceneRenderer::RenderGizmoLines(D3D12_GPU_VIRTUAL_ADDRESS camCB, const std::wstring& windowTitle, const ViewRect& rect) {
	if (camCB == 0) {
		return; // カメラが無い（線の位置を画面へ戻せない）
	}
	auto* cmdList = DirectXCommon::GetCommandList();
	SetViewportAndScissor(rect);
	GPU_SCOPE(cmdList, "Gizmo Line");
	// ここでの postRT_ は、色が PS で読む状態・深度が書く状態（被写界深度を掛けたときも、DepthOfFieldPass が戻している）
	RenderTexture* scene = instance_->postRT_.get();
	scene->BeginShaderRead();
	RenderQueue::FlushGizmoLine(windowTitle, camCB, scene->GetDepthSRVSlot());
	scene->EndShaderRead();
}

// ===== 2D。ポストエフェクトの後に重ねるので、ぼけたり歪んだりしない =====
void SceneRenderer::RenderUI(const std::wstring& windowTitle, const ViewRect& rect) {
	auto* cmdList = DirectXCommon::GetCommandList();
	SetViewportAndScissor(rect);
	GPU_SCOPE(cmdList, "2D");
	RenderQueue::Flush2d(windowTitle);
}

//=============================================================================
// シーン一括描画
//=============================================================================
// ===== Texture =====
void SceneRenderer::RenderToTexture(const Camera* camera, RenderTexture* target, const std::wstring& windowTitle, PostEffectMode mode, const SceneViewOptions& options) {
	HTT_ASSERT_MSG(instance_->postProcess_ != nullptr, "InitializePost を先に呼んでください（3D は HDR の絵に描いてから画面へ写すので、その置き場が要る）");
	// ポストエフェクトを掛けないビューは、被写界深度も掛けない（ブルーム・レンズは下で外す）
	SceneViewOptions viewOptions = options;
	if (mode == PostEffectMode::None) {
		viewOptions.depthOfField = false;
	}
	ApplyViewOptions(viewOptions);
	const ViewRect rect = {0.0f, 0.0f, static_cast<float>(target->GetWidth()), static_cast<float>(target->GetHeight())};
	// カメラの定数（霧はビューの設定で決まるので、ApplyViewOptions の後。3D とギズモの線の両方が使う）
	const D3D12_GPU_VIRTUAL_ADDRESS camCB = camera ? UploadCameraCB(camera) : 0;
	// 一旦 HDR の絵へ描き、光の層を作ってから target へ合成する（露出・トーンマップで 0〜1 に収める）
	RenderTexture* scene = RenderWorldForPost(camera, camCB, windowTitle);
	// 張り替える処理はここで全部済ませる（深度は、被写界深度でぼかす前の postRT_ の物）
	instance_->postProcess_->Prepare(*scene, *instance_->postRT_, windowTitle, camCB, GetViewPostOverrides(), mode);
	target->PreDraw();                                                      // その後に描画先を張る
	instance_->postProcess_->Composite(rect, mode);
	RenderGizmoLines(camCB, windowTitle, rect); // ギズモの線は効果の外側（UI の下）
	RenderUI(windowTitle, rect);                // UIは効果の外側に重ねる
	target->PostDraw();
}

// ===== Window =====
void SceneRenderer::RenderToWindow(const Camera* camera, RenderWindow* window, const std::wstring& windowTitle, float windowWidth, float windowHeight) {
	HTT_ASSERT_MSG(instance_->postProcess_ != nullptr, "InitializePost を先に呼んでください（3D は HDR の絵に描いてから画面へ写すので、その置き場が要る）");
	ApplyViewOptions({}); // ウィンドウ（製品版のゲーム）は全部掛ける
	const D3D12_GPU_VIRTUAL_ADDRESS camCB = camera ? UploadCameraCB(camera) : 0; // 3D とギズモの線の両方が使う
	RenderTexture* scene = RenderWorldForPost(camera, camCB, windowTitle);

	// 効果のパスでRTVが切り替わっているので、ウィンドウへ張り直す
	instance_->postProcess_->Prepare(*scene, *instance_->postRT_, windowTitle, camCB, GetViewPostOverrides());
	window->BindRenderTarget(); // 描画先はウィンドウ
	// ウィンドウの中の、ゲームの比率の四角にだけ描く（外は帯の色で塗る）
	const ViewRect rect = GameScreen::CalcFitRect(windowWidth, windowHeight);
	window->ClearBars(rect, windowWidth, windowHeight);
	instance_->postProcess_->Composite(rect);
	RenderGizmoLines(camCB, windowTitle, rect); // ギズモの線（Collider のギズモなどを出したとき）
	RenderUI(windowTitle, rect);                // UIは効果の外側に重ねる
}

//=============================================================================
// GPU転送用のカメラを書く
//=============================================================================
// ビューごとに、今の枠の置き場へ書く（Scene ビュー・Game ビュー・影で別の場所になる）
D3D12_GPU_VIRTUAL_ADDRESS SceneRenderer::UploadCameraCB(const Camera* camera) {
	CameraData data{};
	// --- 転送情報 ---
	const Matrix4x4& v = camera->GetViewMatrix();
	data.viewProj = v * camera->GetProjectionMatrix();
	data.inverseViewProj = Inverse(data.viewProj); // デカールが、深度からワールドの位置へ戻すのに使う
	data.worldPosition = camera->GetTranslation();
	data.right = {v.m[0][0], v.m[1][0], v.m[2][0]};
	data.up = {v.m[0][1], v.m[1][1], v.m[2][1]};
	// 霧：切ってあるビュー（エディタの Scene ビュー）には「霧なし」（濃さの上限が 0）を送る
	data.fog = instance_->viewOptions_.fog ? instance_->fog_ : FogData{};
	// 環境光：どのビューにも同じ値（Scene ビューでも、ゲームと同じ明るさで見る）
	data.environment = instance_->environment_;
	return RenderContext::PushFrameConstant(data);
}