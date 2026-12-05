#pragma once
#include <span>
#include <array>
#include <memory>
#include <cstdint>
#include <optional>

#include <d3d12.h>
#include <wrl.h>

#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/FrameUploadBuffer.h"
#include "HTTEngine/Graphics/Renderer/DrawRequest.h"

// 前方宣言
class RenderWindow;


/// <summary>
/// 描画1回分のデータをGPU用のバッファに書き、DrawCallを発行するだけの実行層
/// <para>状態切替（RootSignature/PSO）はRenderQueueの仕事</para>
/// <para>CPU が毎フレーム書く GPU 用のデータは、全部ここ（今の枠の FrameUploadBuffer）に書く。置き場は枠の数だけあり、GPU が読んでいる枠には書かない</para>
/// </summary>
class RenderContext {
public:
	// ===== Passkey Idiom =====
	class ConstructorKey {
	private:
		ConstructorKey() = default;
		friend class RenderContext;
	};
	explicit RenderContext(ConstructorKey) {} // 鍵を受け取るコンストラクタ

	// 1フレームに書けるGPU用データの合計（頂点・インデックス・定数・パーティクルの合計）。置き場は枠の数だけあるので、確保する量はこの kFramesInFlight 倍
	static constexpr size_t kFrameUploadBytes = 64 * 1024 * 1024;

	RenderContext(const RenderContext&) = delete;
	RenderContext& operator=(const RenderContext&) = delete;
	// 初期化・解放
	static void Initialize();
	static void Release();

	/// <summary>
	/// 3Dメッシュを描画する（動的=頂点を毎フレーム渡す形 / 静的=GPU に置いた形（Model・Primitive）の両対応）
	/// <para>形・マテリアル・描き方は req の物を使い、transforms の数だけ1回の描画で描く（インスタンシング。VS が SV_InstanceID 番目の行列を読む）</para>
	/// </summary>
	/// <param name="transforms">物ごとの行列（1つ以上。1つだけなら、ふつうの1回の描画と同じ）</param>
	static void DrawMesh(const MeshRequest& req, std::span<const ObjectTransformData> transforms);

	/// <summary>
	/// デカールを1つ描画する（1辺 1 の箱を描き、PS が深度から塗る所を決める）
	/// </summary>
	/// <param name="depthIndex">不透明な物の深度の SRV の番号（gDecal に入れる）</param>
	static void DrawDecal(const DecalRequest& req, uint32_t depthIndex);

	/// <summary>
	/// 自分のポストエフェクトを1つ描画する（画面全体を覆う三角形1枚。ビューポートは frame.screenSize に合わせる）
	/// </summary>
	/// <param name="frame">gPostEffect に入れる値（weight・time は req の物で上書きする）</param>
	static void DrawPostEffect(const PostEffectRequest& req, const PostEffectFrameData& frame);

	/// <summary>
	/// 2Dスプライトを1つ描画する
	/// </summary>
	static void DrawSprite(const SpriteRequest& req);

	/// <summary>
	/// 2Dの文字を描画する（1回の描画で、全部の文字を出す）
	/// <para>名前を DrawText にしないのは、windows.h に同じ名前のマクロ（DrawTextW に置き換わる）があるため</para>
	/// </summary>
	static void DrawText2d(const TextRequest& req);

	/// <summary>
	/// 2Dの図形を描く（四角形の板一枚。形はシェーダーが計算する）
	/// </summary>
	static void DrawVectorShape(const VectorShapeRequest& req);

	/// <summary>
	/// 2Dの折れ線を描く（PolylineSystem が作ったメッシュの、indexStart から indexCount 個の番号）
	/// </summary>
	static void DrawPolyline(const PolylineRequest& req);

	/// <summary>
	/// パーティクルを描画する
	/// </summary>
	static void DrawParticles(const ParticleRequest& req);

	/// <summary>
	/// 3Dライン群を描画する（LINELIST。奇数個の頂点は最後を切り捨て）
	/// <para>programId：線のシェーダー（Line か GizmoLine）。material：送るマテリアル（ギズモの線は深度の番号を入れた写し）</para>
	/// </summary>
	static void DrawLines(const LineRequest& req, uint32_t programId, const MaterialLineData& material);

	/// <summary>
	/// GPUページフォルトのアドレスがどのバッファ内かログに出力する
	/// </summary>
	static void LogFaultResource(D3D12_GPU_VIRTUAL_ADDRESS faultVA);

	/// <summary>
	/// GPU用データの書き込み先を、今の枠（DirectXCommon::GetFrameIndex）の置き場に切り替えて、先頭に戻す
	/// <para>フレームの終わりに1回、DirectXCommon::MoveToNextFrame の後に呼ぶ（その枠を GPU が読み終わってからでないと書けない）</para>
	/// </summary>
	static void ResetFrame();

	/// <summary>
	/// このフレームのライトを覚える。GPU用の置き場には最初に描くときに1回だけ書き、全描画で同じ場所を結ぶ
	/// <para>呼ばれなかったフレームは、最後に渡された値を使う</para>
	/// </summary>
	static void SetFrameLights(const DirectionalLightData& directionalLight, const PointLightListData& pointLights, const SpotLightListData& spotLights);

	/// <summary>
	/// このフレームだけ使う配列（スキンの行列パレットなど）を、GPU用のバッファに書いて場所を返す
	/// <para>このフレームのコマンドの中でだけ使う。次のフレームに持ち越さない（同じ枠が回ってきたときに上書きされる）</para>
	/// </summary>
	template<class T> 
	static D3D12_GPU_VIRTUAL_ADDRESS PushFrameArray(const T* data, size_t count) { 
		return CurrentUpload().PushArray(data, count).gpuAddress;
	}

	/// <summary>
	/// このフレームだけ使う定数を、GPU用のバッファに書いて場所を返す（256バイトの倍数にそろう）
	/// <para>カメラ・ポストエフェクトのパスなど、CPU が毎フレーム書く定数は全部これを使う（自分で Upload ヒープのバッファを持たない）</para>
	/// </summary>
	template<class T> 
	static D3D12_GPU_VIRTUAL_ADDRESS PushFrameConstant(const T& data) { return CurrentUpload().PushConstant(data); }


	// 前のフレームでGPU用に書いたデータの量（バイト）。Profiler用
	static size_t GetLastFrameUploadBytes() { return instance_->lastFrameUploadBytes_; }
	// 1フレームに書ける量（バイト。置き場1つ分）
	static size_t GetFrameUploadCapacity() { return CurrentUpload().GetCapacity(); }


private:
	~RenderContext() = default;

	// このフレームのライトを書いた場所
	struct FrameLightAddresses {
		D3D12_GPU_VIRTUAL_ADDRESS directional = 0;
		D3D12_GPU_VIRTUAL_ADDRESS pointLights = 0;
		D3D12_GPU_VIRTUAL_ADDRESS spotLights = 0;
	};

	// シングルトン
	friend struct std::default_delete<RenderContext>;
	static std::unique_ptr<RenderContext> instance_;

	void InitInternal();

	// 今の枠の置き場
	static FrameUploadBuffer& CurrentUpload() { return instance_->frameUploadBuffers_[instance_->frameIndex_]; }
	// このフレームのライトの場所（まだ書いていなければ、今の枠の置き場に書く）
	static const FrameLightAddresses& GetFrameLightAddresses();

	// --- パーティクル用の共通Quad（最初に1回だけ書く） ---
	Microsoft::WRL::ComPtr<ID3D12Resource> particleQuadVB_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> particleQuadIB_ = nullptr;
	D3D12_VERTEX_BUFFER_VIEW particleQuadVBV_{};
	D3D12_INDEX_BUFFER_VIEW particleQuadIBV_{};

	// --- 描画ごとに増えるデータ（定数・頂点・インデックス・パーティクル）。枠ごとに1つ持ち、今の枠の物に先頭から詰めて書く ---
	std::array<FrameUploadBuffer, DirectXCommon::kFramesInFlight> frameUploadBuffers_;
	uint32_t frameIndex_ = 0;         // 今書いている枠（ResetFrame で DirectXCommon の枠に合わせる）
	size_t lastFrameUploadBytes_ = 0; // 前のフレームで書いた量（Profiler 用）

	// --- ライト（1フレームに1回、今の枠の置き場に書く。全描画で同じ場所を結ぶ） ---
	DirectionalLightData directionalLight_{}; // 最後に SetFrameLights で渡された値（最初は白・真下・強さ1）
	PointLightListData pointLights_{};        // 同じ（最初はポイントライト0個）
	SpotLightListData spotLights_{};          // 同じ（最初はスポットライト0個）
	std::optional<FrameLightAddresses> frameLightAddresses_; // このフレームで書いた場所（まだ書いていなければ空）
};
