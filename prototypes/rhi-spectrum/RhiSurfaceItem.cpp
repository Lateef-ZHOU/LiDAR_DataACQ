#include "RhiSurfaceItem.h"
#include <QFile>
#include <QDebug>
#include <rhi/qrhi.h>
#include <array>

namespace {
QShader loadShader(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Cannot open shader: %s", qPrintable(path));
    const QShader shader = QShader::fromSerialized(file.readAll());
    if (!shader.isValid())
        qFatal("Invalid shader: %s", qPrintable(path));
    return shader;
}

class SurfaceRenderer final : public QQuickRhiItemRenderer
{
public:
    explicit SurfaceRenderer(std::shared_ptr<SurfaceRenderStats> stats) : stats_(std::move(stats))
    { ++stats_->created; }
    ~SurfaceRenderer() override { ++stats_->destroyed; }

protected:
    void initialize(QRhiCommandBuffer *) override
    {
        if (rhi_ != rhi()) {
            pipeline_.reset();
            pass_.reset();
            bindings_.reset();
            uniform_.reset();
            heights_.reset();
            positions_.reset();
            indices_.reset();
            rhi_ = rhi();
            uploaded_ = 0;
            stats_->backend = static_cast<int>(rhi_->backend());
            qInfo() << "Surface QRhi backend:" << rhi_->backend() << "adapter:" << rhi_->driverInfo().deviceName;
        }
        if (!uniform_) {
            uniform_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 64));
            heights_.reset(rhi_->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, SurfaceGrid::pointCount * sizeof(float)));
            positions_.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, SurfaceGrid::pointCount * 2 * sizeof(float)));
            indices_.reset(rhi_->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::IndexBuffer, indexCount_ * sizeof(quint32)));
            if (!uniform_->create() || !heights_->create() || !positions_->create() || !indices_->create())
                qFatal("Surface buffer creation failed");
            bindings_.reset(rhi_->newShaderResourceBindings());
            bindings_->setBindings({QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage, uniform_.get())});
            if (!bindings_->create())
                qFatal("Surface bindings creation failed");
            gridPending_ = true;
        }
        const auto *targetPass = renderTarget()->renderPassDescriptor();
        if (pipeline_ && (!pass_->isCompatible(targetPass) || samples_ != renderTarget()->sampleCount()))
            pipeline_.reset();
        if (!pipeline_) {
            pass_.reset(targetPass->newCompatibleRenderPassDescriptor());
            samples_ = renderTarget()->sampleCount();
            pipeline_.reset(rhi_->newGraphicsPipeline());
            pipeline_->setShaderStages({
                {QRhiShaderStage::Vertex, loadShader(QStringLiteral(":/shaders/surface.vert.qsb"))},
                {QRhiShaderStage::Fragment, loadShader(QStringLiteral(":/shaders/surface.frag.qsb"))}
            });
            QRhiVertexInputLayout layout;
            layout.setBindings({{sizeof(float)}, {2 * sizeof(float)}});
            layout.setAttributes({{0, 0, QRhiVertexInputAttribute::Float, 0}, {1, 1, QRhiVertexInputAttribute::Float2, 0}});
            pipeline_->setVertexInputLayout(layout);
            pipeline_->setTopology(QRhiGraphicsPipeline::Triangles);
            pipeline_->setCullMode(QRhiGraphicsPipeline::None);
            pipeline_->setDepthTest(true);
            pipeline_->setDepthWrite(true);
            pipeline_->setSampleCount(samples_);
            pipeline_->setShaderResourceBindings(bindings_.get());
            pipeline_->setRenderPassDescriptor(pass_.get());
            if (!pipeline_->create())
                qFatal("Surface pipeline creation failed");
        }
    }

    void synchronize(QQuickRhiItem *item) override
    {
        const auto *surfaceItem = static_cast<RhiSurfaceItem *>(item);
        surface_ = surfaceItem->surface();
        camera_ = surfaceItem->camera();
    }

    void render(QRhiCommandBuffer *commands) override
    {
        auto *updates = rhi_->nextResourceUpdateBatch();
        if (gridPending_) {
            QVector<float> xy;
            QVector<quint32> indices;
            xy.reserve(SurfaceGrid::pointCount * 2);
            indices.reserve(indexCount_);
            for (int row = 0; row < SurfaceGrid::rows; ++row) {
                for (int col = 0; col < SurfaceGrid::columns; ++col) {
                    xy.append(2.0f * col / (SurfaceGrid::columns - 1) - 1.0f);
                    xy.append(2.0f * row / (SurfaceGrid::rows - 1) - 1.0f);
                    if (row + 1 < SurfaceGrid::rows && col + 1 < SurfaceGrid::columns) {
                        const auto a = static_cast<quint32>(row * SurfaceGrid::columns + col);
                        const auto b = a + SurfaceGrid::columns;
                        indices.append({a, a + 1, b, a + 1, b + 1, b});
                    }
                }
            }
            updates->uploadStaticBuffer(positions_.get(), xy.constData());
            updates->uploadStaticBuffer(indices_.get(), indices.constData());
            gridPending_ = false;
        }
        const bool hasSurface = surface_.heights.size() == SurfaceGrid::pointCount;
        if (hasSurface && uploaded_ != surface_.revision) {
            updates->updateDynamicBuffer(heights_.get(), 0, SurfaceGrid::pointCount * sizeof(float), surface_.heights.constData());
            uploaded_ = surface_.revision;
            ++stats_->uploads;
        }
        const QSize size = renderTarget()->pixelSize();
        const QMatrix4x4 matrix = rhi_->clipSpaceCorrMatrix()
            * camera_.projection(static_cast<float>(size.width()) / size.height()) * camera_.view();
        updates->updateDynamicBuffer(uniform_.get(), 0, 64, matrix.constData());
        commands->beginPass(renderTarget(), QColor(18, 26, 39), {1.0f, 0}, updates);
        if (hasSurface) {
            commands->setGraphicsPipeline(pipeline_.get());
            commands->setViewport({0.0f, 0.0f, static_cast<float>(size.width()), static_cast<float>(size.height())});
            commands->setShaderResources(bindings_.get());
            const std::array<QRhiCommandBuffer::VertexInput, 2> input{{{heights_.get(), 0}, {positions_.get(), 0}}};
            commands->setVertexInput(0, static_cast<int>(input.size()), input.data(), indices_.get(), 0, QRhiCommandBuffer::IndexUInt32);
            commands->drawIndexed(indexCount_);
            stats_->sourceFrame = surface_.sourceFrame;
            stats_->revision = surface_.revision;
        }
        commands->endPass();
        ++stats_->draws;
        // 不自激连续绘制；新数据、相机、尺寸或场景恢复由 Item/Qt 请求下一帧。
    }

private:
    static constexpr int indexCount_ = (SurfaceGrid::rows - 1) * (SurfaceGrid::columns - 1) * 6;
    const std::shared_ptr<SurfaceRenderStats> stats_;
    QRhi *rhi_ = nullptr;
    std::unique_ptr<QRhiBuffer> positions_, heights_, indices_, uniform_;
    std::unique_ptr<QRhiShaderResourceBindings> bindings_;
    std::unique_ptr<QRhiRenderPassDescriptor> pass_;
    std::unique_ptr<QRhiGraphicsPipeline> pipeline_;
    PreparedSurface surface_;
    SurfaceCamera camera_;
    quint64 uploaded_ = 0;
    int samples_ = 0;
    bool gridPending_ = true;
};
}

QQuickRhiItemRenderer *RhiSurfaceItem::createRenderer() { return new SurfaceRenderer(stats_); }
