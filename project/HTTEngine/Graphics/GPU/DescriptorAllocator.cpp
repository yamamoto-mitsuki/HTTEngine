#include "HTTEngine/Graphics/GPU/DescriptorAllocator.h"

#include <algorithm>

#include "HTTEngine/Diagnostics/HTTAssert.h"
#include "HTTEngine/Graphics/GPU/DirectXCommon.h"
#include "HTTEngine/Graphics/GPU/GpuResources.h"


//=============================================================================
// 作成
//=============================================================================
DescriptorAllocator::DescriptorAllocator(uint32_t capacity, uint32_t reservedCount, const std::wstring& name) : capacity_(capacity), reservedCount_(reservedCount), next_(reservedCount) {
	HTT_ASSERT_MSG(reservedCount < capacity, "取っておく番号の数が、ヒープの大きさ以上です");
	// シェーダーから見えるヒープ（SetDescriptorHeaps で積めるのはこの種類だけ）
	heap_ = GpuResources::CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, capacity, true);
	heap_->SetName(name.c_str());
}


//=============================================================================
// 配る・返す
//=============================================================================
// ===== 配る =====
// 返してもらった番号があれば、それを先に使う（無ければ新しい番号）
uint32_t DescriptorAllocator::Allocate() {
	// --- 返してもらった番号を使い回す ---
	if (!free_.empty()) {
		const uint32_t slot = free_.back();
		free_.pop_back();
		return slot;
	}
	// --- 無ければ新しい番号 ---
	HTT_ASSERT_MSG(next_ < capacity_, "DescriptorHeapのスロットが不足しています");
	return next_++;
}

// ===== 返す =====
// GPU がもう読まない番号だけが来る（待つのは DirectXCommon::FreeSRVSlot）ので、すぐに配れる列へ戻す
void DescriptorAllocator::Free(uint32_t slot) {
	// 取っておいた番号は、ここからは配っていない
	if (IsReserved(slot)) {
		return;
	}
	HTT_ASSERT_MSG(slot < next_, "配っていないスロットが返されました");
	// 同じ番号を2回返すと、別々の2つに同じ番号が配られてしまう
	HTT_ASSERT_MSG(std::find(free_.begin(), free_.end(), slot) == free_.end(), "同じスロットが2回返されました");
	free_.push_back(slot);
}

//=============================================================================
// 今配っている番号の数
//=============================================================================
uint32_t DescriptorAllocator::GetUsedCount() const {
	// 配った数（reservedCount_番〜next_-1番）から、返してもらった数を引く
	const uint32_t issued = next_ - reservedCount_;
	return issued - static_cast<uint32_t>(free_.size());
}