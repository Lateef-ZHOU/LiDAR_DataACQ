#pragma once
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "Device/Base/RxTime.h"

// 一层风：高度与速度为米、米/秒；风向为气象来向，真北顺时针。
// 层布局暂保留显式高度，真实反演与虚拟风场使用同一份值类型。
struct WindLayer
{
    double heightM;
    double speed;
    double dirDeg;
    double vertical;
};

// 一个时刻的一整列垂直风场。层数组按值属于本帧，发布后不再修改。
using VerticalWindProfileUnit = std::pair<RxTime, std::vector<WindLayer>>;
using VerticalWindProfilePtr = std::shared_ptr<const VerticalWindProfileUnit>;

// 定长历史：只保存完整帧的只读份额，满后覆盖最旧槽；同步由所属线程/使用方负责。
class VerticalWindProfileHistory
{
public:
    explicit VerticalWindProfileHistory(std::size_t capacity) : slots_(capacity)
    {
        if (capacity == 0) throw std::invalid_argument("Wind profile history capacity must be positive.");
    }
    [[nodiscard]] std::size_t size() const noexcept { return count_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return slots_.size(); }
    [[nodiscard]] std::size_t slotAt(std::size_t index) const noexcept { return (head_ + index) % slots_.size(); }
    [[nodiscard]] const VerticalWindProfilePtr &at(std::size_t index) const { return slots_[slotAt(index)]; }
    [[nodiscard]] VerticalWindProfilePtr latest() const { return count_ ? at(count_ - 1) : nullptr; }
    std::size_t append(VerticalWindProfilePtr frame)
    {
        if (!frame) throw std::invalid_argument("Wind profile history requires a frame.");
        const auto slot = slotAt(count_);
        slots_[slot] = std::move(frame);
        if (count_ < slots_.size()) ++count_;
        else head_ = (head_ + 1) % slots_.size();
        return slot;
    }

private:
    std::vector<VerticalWindProfilePtr> slots_;
    std::size_t head_ = 0;
    std::size_t count_ = 0;
};
