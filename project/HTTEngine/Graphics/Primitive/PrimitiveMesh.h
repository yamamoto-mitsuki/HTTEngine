#pragma once
#include <map>
#include <cstdint>
#include <utility>

#include <d3d12.h>
#include <wrl.h>

/// <summary>
/// コードで作る形（球・円柱・筒・カプセル・箱）の頂点と番号を、GPU に置いたまま使い回す
/// <para>形と分割数ごとに、初めて使うときに1回だけ作って GPU へ送る。描くときはモデルと同じく、置いてあるバッファを指すだけ（毎フレーム頂点を写さない）</para>
/// <para>同じ形・同じ見た目の物は、RenderQueue がインスタンシングで1回の描画にまとめる</para>
/// <para>形は「半径 1」の大きさで作る。大きさ・向き・位置はワールド行列で変える</para>
/// <para>持ち主は Renderer（Renderer::Release で一緒に消える）</para>
/// </summary>
class PrimitiveMeshCache {
public:
	/// <summary>
	/// 形（大きさは全部、真ん中が原点）
	/// </summary>
	enum class Shape {
		Sphere,   // 球（半径 1）
		Cylinder, // 円柱（半径 1・高さ 2。Y が -1〜1。上下のふたあり）
		Tube,     // 筒（円柱のふたを外し、内向きの壁を足した物）
		Capsule,  // カプセル（半径 1・高さ 4。Y が -2〜2。-1〜1 が円柱で、その上下に半球）
		Box,      // 箱（1辺 2。-1〜1。分割数は使わない）
	};

	/// <summary>
	/// GPU に置いた形1つ（頂点バッファ・インデックスバッファと、それを指すビュー）
	/// </summary>
	struct GpuMesh {
		Microsoft::WRL::ComPtr<ID3D12Resource> vertexBuffer; // 頂点（Vertex3dData）
		Microsoft::WRL::ComPtr<ID3D12Resource> indexBuffer;  // 三角形の頂点の番号（uint32_t）
		D3D12_VERTEX_BUFFER_VIEW vbv{};                      // 頂点バッファのビュー（描くときに結ぶ）
		D3D12_INDEX_BUFFER_VIEW ibv{};                       // インデックスバッファのビュー
		uint32_t indexCount = 0;                             // 番号の数（DrawIndexedInstanced に渡す）
	};

	// 丸い形（球・円柱・筒・カプセル）の分割数の下限（3 より少ないと円にならない）
	static constexpr int kMinSubdivision = 3;

	/// <summary>
	/// 形を返す。まだ作っていなければ、ここで作って GPU へ送る（送り終わるまで待つ。形ごとに1回だけ）
	/// </summary>
	/// <param name="subdivision">丸い形の周りの分割数（球は縦も同じ数で割る）。箱では使わない</param>
	/// <returns>分割数が kMinSubdivision より少ないときは nullptr（描かない）</returns>
	const GpuMesh* Get(Shape shape, int subdivision);

private:
	// 形と分割数ごとの GPU の形（std::map：鍵の大小で並べて探す。std::pair には std::hash が無いので unordered_map にしない。数個しか入らない）
	std::map<std::pair<Shape, int>, GpuMesh> meshes_;
};
