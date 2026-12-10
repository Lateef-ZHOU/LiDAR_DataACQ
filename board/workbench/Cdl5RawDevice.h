#pragma once
#include <AcquisitionHandle.h>
#include <DAQFamily/DAQDevice.h>

#include <array>
#include <cstring>
#include <functional>

class Cdl5RawCollector final : public DAQCollector
{
public:
    static constexpr std::size_t frameBytes = (Cdl5::Rows * Cdl5::Columns + 1) * Cdl5::RecordBytes;
    using Frame = std::array<unsigned char, frameBytes>;

    Cdl5RawCollector(const DAQParamsKey &, int seconds, Runtime timing = {})
        : DAQCollector(std::move(timing)), accumSec(seconds) {}

    const int accumSec;
    [[nodiscard]] bool settled() const override { return received_ == frameBytes; }
    [[nodiscard]] const Frame &frame() const noexcept { return *frame_; }
    [[nodiscard]] int timeoutMs() const override { return (accumSec + 5) * 1000; }

    [[nodiscard]] std::shared_ptr<Cdl5RawCollector> makeSelf() const
    {
        return std::make_shared<Cdl5RawCollector>(static_cast<const DAQParamsKey &>(*this), accumSec, runtime);
    }
    [[nodiscard]] std::vector<std::vector<unsigned char>> buildStart() const override
    {
        const auto command = Cdl5::command(static_cast<quint32>(accumSec));
        return {{command.cbegin(), command.cend()}};
    }
    [[nodiscard]] std::vector<std::vector<unsigned char>> buildStop() const override
    {
        const auto command = Cdl5::command(0);
        return {{command.cbegin(), command.cend()}};
    }

private:
    void onFeed(const Feed &block, RxTime time) override
    {
        if (block.empty() || block.size() % Cdl5::RecordBytes || block.size() > frameBytes - received_) return;
        if (!frame_) {
            const auto *header = block.data();
            if (Cdl5::word(header) != Cdl5::FrameMagic || Cdl5::word(header + 4) != Cdl5::FrameFormat
                || Cdl5::word(header + 8) != ((quint32(Cdl5::Rows) << 16) | Cdl5::Columns)
                || ((Cdl5::word(header + 16) >> 12) & 15) != quint32(Cdl5::Profile)) return;
            frame_ = std::make_unique_for_overwrite<Frame>();
            frameTime_ = time;
        }
        std::memcpy(frame_->data() + received_, block.data(), block.size());
        received_ += block.size();
    }

    std::unique_ptr<Frame> frame_;
    std::size_t received_ = 0;
};

// 任务和单卡使用同一份 DAQ 族对象与 DMA Handle，完成帧原样交给浏览器处理。
class Cdl5RawDevice final
#ifdef Q_MOC_RUN
    : public Cdl5DmaHandle
#else
    : public DAQDevice<Cdl5DmaHandle, Cdl5RawCollector>
#endif
{
    Q_OBJECT
    using Base = DAQDevice<Cdl5DmaHandle, Cdl5RawCollector>;

public:
    explicit Cdl5RawDevice(std::function<void(const Cdl5RawCollector &)> consumer)
        : Base("采集·国实CDL5", "10 kHz", nullptr), consumer_(std::move(consumer))
    {
        setObjectName(QStringLiteral("Cdl5"));
    }
    ~Cdl5RawDevice() override { PreDestruction(); }

    [[nodiscard]] std::shared_ptr<DAQCollector> paramsFor(int accumSec) const override
    {
        if (accumSec < 1 || accumSec > Cdl5::MaxAccumSeconds) {
            Q_EMIT logMessage("CDL5 累积时间超出范围");
            return {};
        }
        return parametersForModel(accumSec);
    }

Q_SIGNALS:
    void lockChanged(HandleCore::ResourcePhase phase) override;

private:
    void onConsume(const std::shared_ptr<const Cdl5RawCollector> &frame) override { consumer_(*frame); }
    void PreDestruction() noexcept final
    {
        static_assert(FinalLifecycleLayer<Cdl5RawDevice, decltype(&Cdl5RawDevice::PreDestruction), HandleBase, DeviceBase>);
        Base::PreDestruction();
    }
    std::function<void(const Cdl5RawCollector &)> consumer_;
};

static_assert(DAQCollectorLike<Cdl5RawCollector> && StationaryObject<Cdl5RawCollector>);
static_assert(StationaryObject<Cdl5RawDevice>);
