#include "DataProcessor.h"
#include "AppConfig.h"
#include "PLTStaticToolkit.h"
#include "DAQManager/DAQManager.h"
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif

DataProcessor::DataProcessor(QObject *parent) : QThread(parent) {
    qRegisterMetaType<vtkSmartPointer<vtkUnsignedLongLongArray> >();
    qRegisterMetaType<std::shared_ptr<const QVector<double>> >();
    start();
}

DataProcessor::~DataProcessor() { stop(); }

void DataProcessor::run() { exec(); }

void DataProcessor::stop() {
    if (!isRunning()) { return; }
    quit();
    wait();
}

void DataProcessor::connectToDAQManager(const DAQManager &mgr) {
    mgr.connectToOneSpecReceived(this, &DataProcessor::processFrame);
}

void DataProcessor::processFrame(const std::shared_ptr<const QByteArray> &frame, const bool &saveDataFlag,
                                 const QString &sessionName, const QDateTime &sessionTime, const QDateTime &specTime,
                                 const double &longitude, const double &latitude) {
    Q_UNUSED(saveDataFlag)
    Q_UNUSED(sessionName)
    Q_UNUSED(sessionTime)
    Q_UNUSED(specTime)

    const auto homSpec = extractHOM(frame);
    emit homSpectrumUpdated(homSpec);

    const auto cdlSpec = extractCDL(frame);
    emit cdlSpectrumUpdated(cdlSpec);

    computeWindAndCNR(homSpec, cdlSpec, longitude, latitude);
}

vtkSmartPointer<vtkUnsignedLongLongArray> DataProcessor::extractHOM(
    const std::shared_ptr<const QByteArray> &frame) {
    constexpr int N = AppConfig::DataProcessConfig::homSpecElement;
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData());
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(N);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < N; ++i) {
        const quint64 raw = qbswap(rawPtr[i]);
        const auto raw1 = static_cast<uint32_t>((raw >> 21) & 0x1FFFFFULL);
        const auto raw2 = static_cast<uint32_t>(raw & 0x1FFFFFULL);
        const qint64 val1 = (static_cast<int>(raw1 << 11)) >> 11;
        const qint64 val2 = (static_cast<int>(raw2 << 11)) >> 11;
        out[i] = val1 * val1 + val2 * val2;
    }
    return arr;
}

vtkSmartPointer<vtkUnsignedLongLongArray> DataProcessor::extractCDL(
    const std::shared_ptr<const QByteArray> &frame) {
    constexpr int N = AppConfig::DataProcessConfig::cdlSpecElement;
    constexpr int OFFSET = AppConfig::DataProcessConfig::homSpecElement;
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData()) + OFFSET;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(N);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < N; ++i) { out[i] = qbswap(rawPtr[i]) & 0x3FFFFFFFFFFULL; }
    return arr;
}

void DataProcessor::computeWindAndCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &hom,
                                      const vtkSmartPointer<vtkUnsignedLongLongArray> &cdl, const double &longitude,
                                      const double &latitude) {
    using namespace AppConfig::DataProcessConfig;
    Q_UNUSED(longitude)
    Q_UNUSED(latitude)

    // HOM 通道
    const quint64 *homBuf = hom->GetPointer(0);
    auto homWS = std::make_shared<QVector<double> >(homSpecDbin);
    auto homCNR = std::make_shared<QVector<double> >(homSpecDbin);
#pragma omp parallel for
    for (int row = 0; row < homSpecDbin; ++row) {
        const quint64 *rowBuf = homBuf + row * homSpecFreq;
        const auto init = PLTStaticToolkit::EstimateInitialParams(rowBuf, homSpecFreq);
        const auto result = PLTStaticToolkit::GaussFitLM(rowBuf, homSpecFreq, init);
        const double signal = std::sqrt(2.0 * M_PI) * std::abs(result.params.A * result.params.w);
        const double noise = std::abs(result.params.d) * homSpecFreq;
        (*homWS)[row] = result.params.x0 * homFreq2WsSlope + homFreq2WsIntercept;
        (*homCNR)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    emit homWSUpdated(homWS);
    emit homCNRUpdated(homCNR);

    // CDL 通道
    const quint64 *cdlBuf = cdl->GetPointer(0);
    const auto cdlWS = std::make_shared<QVector<double> >(cdlSpecDbin);
    const auto cdlCNR = std::make_shared<QVector<double> >(cdlSpecDbin);
#pragma omp parallel for
    for (int row = 0; row < cdlSpecDbin; ++row) {
        const quint64 *rowBuf = cdlBuf + row * cdlSpecFreq;
        const auto init = PLTStaticToolkit::EstimateInitialParams(rowBuf, cdlSpecFreq);
        const auto result = PLTStaticToolkit::GaussFitLM(rowBuf, cdlSpecFreq, init);
        const double signal = std::sqrt(2.0 * M_PI) * std::abs(result.params.A * result.params.w);
        const double noise = std::abs(result.params.d) * cdlSpecFreq;
        (*cdlWS)[row] = result.params.x0 * cdlFreq2WsSlope + cdlFreq2WsIntercept;
        (*cdlCNR)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    emit cdlWSUpdated(cdlWS);
    emit cdlCNRUpdated(cdlCNR);
}
