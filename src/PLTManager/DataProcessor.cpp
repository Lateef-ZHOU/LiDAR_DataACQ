#include "DataProcessor.h"
#include "AppConfig.h"
#include "DAQ/DAQPacketReceiver.h"
#include "PLTStaticToolkit.h"
#include "PLTTabWidget/QCP2DBase.h"
#include "PLTTabWidget/VTK3DBase.h"
#include "RUNManager/RunPlan.h"
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif

DataProcessor::DataProcessor(const DAQPacketReceiver &receiver,
                             VTK3DBase &hom3D, VTK3DBase &cdl3D,
                             QCP2DBase &hom2D, QCP2DBase &cdl2D,
                             QObject *parent) : QThread(parent), receiver_(receiver) {
    qRegisterMetaType<vtkSmartPointer<vtkUnsignedLongLongArray> >();
    qRegisterMetaType<std::shared_ptr<const QVector<double>> >();
    connect(this, &DataProcessor::homSpectrumUpdated, &hom3D, &VTK3DBase::updateSpectrum);
    connect(this, &DataProcessor::cdlSpectrumUpdated, &cdl3D, &VTK3DBase::updateSpectrum);
    connect(this, &DataProcessor::homWSUpdated, &hom2D, &QCP2DBase::updateWS);
    connect(this, &DataProcessor::homCNRUpdated, &hom2D, &QCP2DBase::updateCNR);
    connect(this, &DataProcessor::cdlWSUpdated, &cdl2D, &QCP2DBase::updateWS);
    connect(this, &DataProcessor::cdlCNRUpdated, &cdl2D, &QCP2DBase::updateCNR);
    start();
}

DataProcessor::~DataProcessor() { stop(); }

void DataProcessor::setCurrentPlan(std::shared_ptr<RunPlan> plan) { currentPlan_ = std::move(plan); }

void DataProcessor::run() {
    const QObject ctx;
    const auto conn = connect(&receiver_, &DAQPacketReceiver::oneSPECReceived, &ctx, [this](
                          const std::shared_ptr<const QByteArray> &frame, const bool & /*saveDataFlag*/,
                          const QString & /*sessionName*/, const QDateTime & /*sessionTime*/,
                          const QDateTime &specTime, const double &longitude, const double &latitude) {
                                  using namespace AppConfig::DataProcessConfig;
                                  const auto homSpec = extractHOM(frame, homSpecElement, 0);
                                  const auto cdlSpec = extractCDL(frame, cdlSpecElement, homSpecElement);
                                  emit homSpectrumUpdated(homSpec);
                                  emit cdlSpectrumUpdated(cdlSpec);

                                  const auto [homWS, homCNR] = computeWindCNR(
                                      homSpec, homSpecDbin, homSpecFreq, homFreq2WsSlope, homFreq2WsIntercept);
                                  emit homWSUpdated(homWS);
                                  emit homCNRUpdated(homCNR);

                                  const auto [cdlWS, cdlCNR] = computeWindCNR(
                                      cdlSpec, cdlSpecDbin, cdlSpecFreq, cdlFreq2WsSlope, cdlFreq2WsIntercept);
                                  emit cdlWSUpdated(cdlWS);
                                  emit cdlCNRUpdated(cdlCNR);

                                  if (currentPlan_ && !currentPlan_->isComplete()) {
                                      auto &ax = currentPlan_->current();
                                      ax.actualLongitude = longitude;
                                      ax.actualLatitude = latitude;
                                      ax.rawFrame = frame;
                                      ax.homSpec = homSpec;
                                      ax.cdlSpec = cdlSpec;
                                      ax.homWS = homWS;
                                      ax.homCNR = homCNR;
                                      ax.cdlWS = cdlWS;
                                      ax.cdlCNR = cdlCNR;
                                      ax.dataTime = specTime;
                                      emit axisDataReady(currentPlan_);
                                  }
                              }, Qt::QueuedConnection);
    exec();
    disconnect(conn);
}

void DataProcessor::stop() {
    if (!isRunning()) { return; }
    quit();
    wait();
}

vtkSmartPointer<vtkUnsignedLongLongArray> DataProcessor::extractHOM(const std::shared_ptr<const QByteArray> &frame,
                                                                    const int &n, const int &offset) {
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i) {
        const quint64 raw = qbswap(rawPtr[i]);
        const auto raw1 = static_cast<uint32_t>(raw >> 21 & 0x1FFFFFULL);
        const auto raw2 = static_cast<uint32_t>(raw & 0x1FFFFFULL);
        const qint64 val1 = static_cast<int>(raw1 << 11) >> 11;
        const qint64 val2 = static_cast<int>(raw2 << 11) >> 11;
        out[i] = val1 * val1 + val2 * val2;
    }
    return arr;
}

vtkSmartPointer<vtkUnsignedLongLongArray> DataProcessor::extractCDL(const std::shared_ptr<const QByteArray> &frame,
                                                                    const int &n, const int &offset) {
    const auto *rawPtr = reinterpret_cast<const quint64 *>(frame->constData()) + offset;
    auto arr = vtkSmartPointer<vtkUnsignedLongLongArray>::New();
    arr->SetNumberOfComponents(1);
    arr->SetNumberOfTuples(n);
    quint64 *out = arr->GetPointer(0);
#pragma omp parallel for
    for (int i = 0; i < n; ++i) { out[i] = qbswap(rawPtr[i]) & 0x3FFFFFFFFFFULL; }
    return arr;
}

DataProcessor::WindCNR DataProcessor::computeWindCNR(const vtkSmartPointer<vtkUnsignedLongLongArray> &spec,
                                                     const int &rows, const int &cols, const double &slope,
                                                     const double &intercept) {
    const quint64 *buf = spec->GetPointer(0);
    auto ws = std::make_shared<QVector<double> >(rows);
    auto cnr = std::make_shared<QVector<double> >(rows);
#pragma omp parallel for
    for (int row = 0; row < rows; ++row) {
        const quint64 *rowBuf = buf + row * cols;
        const auto init = PLTStaticToolkit::EstimateInitialParams(rowBuf, cols);
        const auto result = PLTStaticToolkit::GaussFitLM(rowBuf, cols, init);
        const double signal = std::sqrt(2.0 * M_PI) * std::abs(result.params.A * result.params.w);
        const double noise = std::abs(result.params.d) * cols;
        (*ws)[row] = result.params.x0 * slope + intercept;
        (*cnr)[row] = noise > 1e-30 ? 10.0 * std::log10(signal / noise) : 0.0;
    }
    return {ws, cnr};
}
