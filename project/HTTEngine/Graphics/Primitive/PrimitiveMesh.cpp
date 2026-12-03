#include "HTTEngine/Graphics/Primitive/PrimitiveMesh.h"

#include <array>
#include <cmath>
#include <format>
#include <string>
#include <vector>
#include <algorithm>

#include <externals/magic_enum/magic_enum.hpp>

#include "HTTEngine/Graphics/GPU/UploadContext.h"
#include "HTTEngine/Graphics/Model/OutlineNormal.h"
#include "HTTEngine/Graphics/Pipeline/VertexFormat.h"
#include "HTTEngine/Math/MathIncludes.h"
#include "HTTEngine/Math/MathUtility.h"
#include "HTTEngine/String/ConvertString.h"

namespace {
// コードで作った形の頂点と番号（GPU へ送るまでの間だけ使う）
struct MeshGeometry {
	std::vector<Vertex3dData> vertices;
	std::vector<uint32_t> indices;
};

constexpr float kHalfPi = MathUtility::kPi * 0.5f; // 90 度（ラジアン）
constexpr float kCapsuleHalfHeight = 2.0f;         // カプセルの高さの半分（半径 1 の半球 ＋ 円柱の高さの半分 1）

// ===== 緯線と経線で区切った格子に、三角形を並べる（球・カプセルで共通）=====
// 行（rowCount 行）は下から上へ、1行に columnCount + 1 個の頂点（最後の頂点は最初と同じ位置で、U だけ 1）が並んでいる前提
// 巻き順は、外から見て時計回りが表（裏面カリング D3D12_CULL_MODE_BACK と整合）
void AddGridIndices(MeshGeometry& geo, int rowCount, int columnCount) {
	const uint32_t vertPerRow = static_cast<uint32_t>(columnCount) + 1;
	for (int row = 0; row + 1 < rowCount; ++row) {
		for (int column = 0; column < columnCount; ++column) {
			const uint32_t lb = static_cast<uint32_t>(row) * vertPerRow + static_cast<uint32_t>(column);
			const uint32_t lt = lb + vertPerRow; // 1つ上の行
			const uint32_t rb = lb + 1;          // 次の経線
			const uint32_t rt = lt + 1;
			geo.indices.insert(geo.indices.end(), {lb, lt, rb, lt, rt, rb});
		}
	}
}

// ===== 緯線1本ぶんの頂点を積む（球・カプセルで共通）=====
// latitude：緯度（ラジアン。-90 度が下の極）。yOffset：Y をずらす量（カプセルの半球を上下に離す）。v：絵の縦の位置
// 法線は半径 1 の球の上の向きそのまま（カプセルも、ずらす前の球の向き）。輪郭線の向きも法線のまま（継ぎ目・極で分かれた頂点も法線が同じなので割れない）
void AddLatitudeRow(MeshGeometry& geo, int subdivision, float latitude, float yOffset, float v) {
	const float lonEvery = MathUtility::kTwoPi / static_cast<float>(subdivision);
	const float ringRadius = std::cos(latitude);
	const float normalY = std::sin(latitude);
	for (int lonIndex = 0; lonIndex <= subdivision; ++lonIndex) {
		const float lon = lonEvery * static_cast<float>(lonIndex);
		const float u = static_cast<float>(lonIndex) / static_cast<float>(subdivision);
		const Vector3 normal = {ringRadius * std::cos(lon), normalY, ringRadius * std::sin(lon)};
		geo.vertices.push_back({
		    {normal.x, normal.y + yOffset, normal.z, 1.0f},
		    {u, v},
		    normal,
		    normal,
		});
	}
}


//=============================================================================
// 形を作る
//=============================================================================
// ===== 球（半径 1）。subdivision：経線・緯線の分割数 =====
MeshGeometry GenerateSphere(int subdivision) {
	const float latEvery = MathUtility::kPi / static_cast<float>(subdivision);
	MeshGeometry geo;
	geo.vertices.reserve(static_cast<size_t>(subdivision + 1) * static_cast<size_t>(subdivision + 1));
	geo.indices.reserve(static_cast<size_t>(subdivision) * static_cast<size_t>(subdivision) * 6);
	// 下の極（-90 度）から上の極（90 度）へ
	for (int latIndex = 0; latIndex <= subdivision; ++latIndex) {
		const float latitude = -kHalfPi + latEvery * static_cast<float>(latIndex);
		const float v = 1.0f - static_cast<float>(latIndex) / static_cast<float>(subdivision); // 上が 0
		AddLatitudeRow(geo, subdivision, latitude, 0.0f, v);
	}
	AddGridIndices(geo, subdivision + 1, subdivision);
	return geo;
}

// ===== カプセル（半径 1・高さ 4。Y が -1〜1 の円柱の上下に半球）。subdivision：周りの分割数 =====
// 下の半球（下の極 → 赤道。Y を -1 ずらす）と、上の半球（赤道 → 上の極。Y を +1 ずらす）の行を続けて並べる
// 下の半球の赤道と上の半球の赤道の間の帯が、円柱の側面になる（どちらの赤道の頂点も法線が水平なので、つなぎ目もなめらか）
MeshGeometry GenerateCapsule(int subdivision) {
	const int ringCount = (std::max)(subdivision / 4, 2); // 半球1つの縦の分割数（周りの 1/4。90 度ぶんなので、球と同じくらいの細かさ）
	const float latEvery = kHalfPi / static_cast<float>(ringCount);
	const int rowCount = (ringCount + 1) * 2;
	MeshGeometry geo;
	geo.vertices.reserve(static_cast<size_t>(rowCount) * static_cast<size_t>(subdivision + 1));
	geo.indices.reserve(static_cast<size_t>(rowCount - 1) * static_cast<size_t>(subdivision) * 6);
	for (int row = 0; row < rowCount; ++row) {
		const bool isTop = row > ringCount;                    // 上の半球の行か
		const int ringIndex = isTop ? row - (ringCount + 1) : row; // 半球の中での行の番号
		const float latitude = isTop ? latEvery * static_cast<float>(ringIndex) : -kHalfPi + latEvery * static_cast<float>(ringIndex);
		const float yOffset = isTop ? 1.0f : -1.0f;
		const float y = std::sin(latitude) + yOffset;
		const float v = (kCapsuleHalfHeight - y) / (kCapsuleHalfHeight * 2.0f); // 絵は高さに合わせて貼る（上が 0）
		AddLatitudeRow(geo, subdivision, latitude, yOffset, v);
	}
	AddGridIndices(geo, rowCount, subdivision);
	return geo;
}

// ===== 円柱（半径 1・高さ 2。Y が -1〜1）。hasCaps が false なら、ふたの代わりに内向きの壁を作る（筒）=====
// 内向きの壁は、法線を内向き・巻き順を逆にした壁なので、裏面カリングのまま中から見え、光も正しく当たる
MeshGeometry GenerateCylinder(int subdivision, bool hasCaps) {
	const float angleEvery = MathUtility::kTwoPi / static_cast<float>(subdivision);
	MeshGeometry geo;

	// --- 側面の壁を 1 枚足す（outward が true なら外向き、false なら内向き）---
	// 角度ごとに「下・上」の 2 頂点を積む。i が subdivision の所は i が 0 の所と同じ位置で、U だけ 1（絵の継ぎ目で U が 1 → 0 と戻らないように）
	const auto addWall = [&geo, subdivision, angleEvery](bool outward) {
		const uint32_t base = static_cast<uint32_t>(geo.vertices.size());
		const float normalSign = outward ? 1.0f : -1.0f;
		for (int i = 0; i <= subdivision; ++i) {
			const float angle = angleEvery * static_cast<float>(i);
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			const float u = static_cast<float>(i) / static_cast<float>(subdivision);
			const Vector3 normal = {x * normalSign, 0.0f, z * normalSign}; // 中心から外へ（内向きの壁は中心へ）
			geo.vertices.push_back({{x, -1.0f, z, 1.0f}, {u, 1.0f}, normal}); // 下（V = 1。画像の下）
			geo.vertices.push_back({{x, 1.0f, z, 1.0f}, {u, 0.0f}, normal});  // 上（V = 0。画像の上）
		}
		for (int i = 0; i < subdivision; ++i) {
			const uint32_t lb = base + static_cast<uint32_t>(i) * 2; // 左下（今の角度の下）
			const uint32_t lt = lb + 1;                              // 左上（今の角度の上）
			const uint32_t rb = lb + 2;                              // 右下（次の角度の下）
			const uint32_t rt = lb + 3;                              // 右上（次の角度の上）
			if (outward) {
				geo.indices.insert(geo.indices.end(), {lb, lt, rb, lt, rt, rb}); // 外から見て時計回り（球と同じ並び）
			} else {
				geo.indices.insert(geo.indices.end(), {lb, rb, lt, lt, rb, rt}); // 逆回り＝中から見て時計回り
			}
		}
	};

	// --- ふたを 1 枚足す（y が 1 なら上、-1 なら下）---
	// 真ん中の点と、周りの点を結んだ三角形（ピザの形）。ふたには絵の継ぎ目が無いので、周りの点は subdivision 個
	const auto addCap = [&geo, subdivision, angleEvery](float y) {
		const uint32_t center = static_cast<uint32_t>(geo.vertices.size());
		const Vector3 normal = {0.0f, y, 0.0f}; // まっすぐ上（下のふたはまっすぐ下）
		geo.vertices.push_back({{0.0f, y, 0.0f, 1.0f}, {0.5f, 0.5f}, normal});
		for (int i = 0; i < subdivision; ++i) {
			const float angle = angleEvery * static_cast<float>(i);
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			geo.vertices.push_back({{x, y, z, 1.0f}, {x * 0.5f + 0.5f, z * 0.5f + 0.5f}, normal}); // 絵の真ん中の円を貼る
		}
		for (int i = 0; i < subdivision; ++i) {
			const uint32_t current = center + 1 + static_cast<uint32_t>(i);
			const uint32_t next = center + 1 + static_cast<uint32_t>((i + 1) % subdivision); // 最後は最初の点へ戻る
			if (y > 0.0f) {
				geo.indices.insert(geo.indices.end(), {center, next, current}); // 上のふた：真上から見ると角度は反時計回りに増えるので、逆に並べて時計回り
			} else {
				geo.indices.insert(geo.indices.end(), {center, current, next}); // 下のふた：真下から見ると角度は時計回りに増える
			}
		}
	};

	addWall(true);
	if (hasCaps) {
		addCap(1.0f);
		addCap(-1.0f);
	} else {
		addWall(false); // ふたが無いと中が見えるので、内向きの壁を足す（両面描きにすると、内側の法線が外向きのままで陰が逆になる）
	}
	// 輪郭線で押し出す向き（ふたと壁の境目で頂点が分かれているので、同じ位置なら同じ向きにする）
	OutlineNormal::Build(geo.vertices, geo.indices);
	return geo;
}

// ===== 箱（1辺 2。-1〜1）。面ごとに頂点を分ける（6面 × 4頂点・36 番号）=====
// 角の番号は AABB::GetCorners と同じ（1・2・4 のビットで、X・Y・Z の＋側か−側か）
MeshGeometry GenerateBox() {
	std::array<Vector3, 8> corners{};
	for (int i = 0; i < 8; ++i) {
		corners[i] = {(i & 1) ? 1.0f : -1.0f, (i & 2) ? 1.0f : -1.0f, (i & 4) ? 1.0f : -1.0f};
	}
	// 各面の頂点を（lb, lt, rb, rt）の順で指定する。cross（rb - lb, lt - lb）が外向きになる並び
	static constexpr std::array<std::array<int, 4>, 6> kFaces = {{
	    {1, 5, 3, 7}, // +X
	    {0, 2, 4, 6}, // -X
	    {2, 3, 6, 7}, // +Y
	    {0, 4, 1, 5}, // -Y
	    {4, 6, 5, 7}, // +Z
	    {0, 1, 2, 3}, // -Z
	}};
	MeshGeometry geo;
	geo.vertices.reserve(24);
	geo.indices.reserve(36);
	for (const std::array<int, 4>& face : kFaces) {
		const Vector3& lb = corners[face[0]];
		const Vector3& lt = corners[face[1]];
		const Vector3& rb = corners[face[2]];
		const Vector3& rt = corners[face[3]];
		// 箱の真ん中が原点なので、面の真ん中の位置がそのまま外向きの法線の向き
		const Vector3 normal = Normalize((lb + lt + rb + rt) * 0.25f);
		const uint32_t base = static_cast<uint32_t>(geo.vertices.size());
		// 輪郭線の向きは、箱の真ん中から角へ（角の3面で分かれた頂点が同じ向きになり、つながったまま膨らむ）
		geo.vertices.push_back({{lb.x, lb.y, lb.z, 1.0f}, {0.0f, 1.0f}, normal, Normalize(lb)});
		geo.vertices.push_back({{lt.x, lt.y, lt.z, 1.0f}, {0.0f, 0.0f}, normal, Normalize(lt)});
		geo.vertices.push_back({{rb.x, rb.y, rb.z, 1.0f}, {1.0f, 1.0f}, normal, Normalize(rb)});
		geo.vertices.push_back({{rt.x, rt.y, rt.z, 1.0f}, {1.0f, 0.0f}, normal, Normalize(rt)});
		geo.indices.insert(geo.indices.end(), {base + 0, base + 2, base + 1, base + 2, base + 3, base + 1});
	}
	return geo;
}

// ===== 形の種類で作り分ける =====
MeshGeometry Generate(PrimitiveMeshCache::Shape shape, int subdivision) {
	switch (shape) {
	case PrimitiveMeshCache::Shape::Sphere:
		return GenerateSphere(subdivision);
	case PrimitiveMeshCache::Shape::Cylinder:
		return GenerateCylinder(subdivision, true);
	case PrimitiveMeshCache::Shape::Tube:
		return GenerateCylinder(subdivision, false);
	case PrimitiveMeshCache::Shape::Capsule:
		return GenerateCapsule(subdivision);
	case PrimitiveMeshCache::Shape::Box:
		return GenerateBox();
	}
	return {};
}
} // namespace


//=============================================================================
// 形を返す（無ければ作って GPU へ送る）
//=============================================================================
const PrimitiveMeshCache::GpuMesh* PrimitiveMeshCache::Get(Shape shape, int subdivision) {
	// --- 鍵：箱は分割数を使わないので、どの値でも同じ形1つにまとめる ---
	if (shape == Shape::Box) {
		subdivision = 0;
	} else if (subdivision < kMinSubdivision) {
		return nullptr; // 円にならない
	}
	const std::pair<Shape, int> key = {shape, subdivision};
	if (auto it = meshes_.find(key); it != meshes_.end()) {
		return &it->second;
	}

	// --- 初めて使う形：頂点を作って GPU へ送る ---
	const MeshGeometry geometry = Generate(shape, subdivision);
	GpuMesh mesh;
	const std::wstring name = ConvertString(std::format("Primitive_{}_{}", magic_enum::enum_name(shape), subdivision)); // PIX・エラーのときに出る名前
	mesh.vbv = UploadContext::CreateVertexBuffer(geometry.vertices, mesh.vertexBuffer, name + L"_VB");
	mesh.ibv = UploadContext::CreateIndexBuffer(geometry.indices, mesh.indexBuffer, name + L"_IB");
	mesh.indexCount = static_cast<uint32_t>(geometry.indices.size());
	// 送り終わるまで待つ（この後すぐに描くので。形ごとに1回だけなので、待つのは初めの1回だけ）
	UploadContext::Flush();
	return &meshes_.emplace(key, std::move(mesh)).first->second;
}
