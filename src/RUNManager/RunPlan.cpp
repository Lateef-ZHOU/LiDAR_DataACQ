#include "RunPlan.h"
#include <cmath>

std::shared_ptr<RunPlan> RunPlan::makeDAQTest(const bool saveData, const int durSec,
                                               const double lon, const double lat) {
    auto p = std::make_shared<RunPlan>();
    p->sessionName = "Test"; p->sessionTime = QDateTime::currentDateTime(); p->durationSec = durSec;
    p->axes.resize(1);
    p->axes[0].ptz.presetLongitude = lon; p->axes[0].ptz.presetLatitude = lat;
    p->axes[0].daq.isLoop = true; p->axes[0].daq.saveData = saveData;
    return p;
}

std::shared_ptr<RunPlan> RunPlan::makePTZAngleTest(const double lon, const double lat) {
    auto p = std::make_shared<RunPlan>();
    p->ptzMode = PTZMode::Angle;
    p->sessionName = "PTZTest"; p->sessionTime = QDateTime::currentDateTime();
    p->axes.resize(1);
    p->axes[0].ptz.presetLongitude = lon; p->axes[0].ptz.presetLatitude = lat;
    return p;
}

std::shared_ptr<RunPlan> RunPlan::makePTZDirecTest(const PTZStaticToolkit::Direction dir,
                                                    const int hSpeed, const int vSpeed) {
    auto p = std::make_shared<RunPlan>();
    p->ptzMode = PTZMode::Direc;
    p->ptzDirec = dir; p->ptzHSpeed = hSpeed; p->ptzVSpeed = vSpeed;
    p->sessionName = "PTZTest"; p->sessionTime = QDateTime::currentDateTime();
    p->axes.resize(1);
    return p;
}

std::shared_ptr<RunPlan> RunPlan::makeFixedAxis(const double h, const double v, const int dur) {
    auto p = std::make_shared<RunPlan>();
    p->sessionName = "FixedAxis"; p->sessionTime = QDateTime::currentDateTime(); p->durationSec = dur;
    p->axes.resize(1);
    p->axes[0].ptz.presetLongitude = h; p->axes[0].ptz.presetLatitude = v;
    return p;
}

std::shared_ptr<RunPlan> RunPlan::makeManualFourAxis(const double h1, const double h2, const double h3, const double h4,
                                                      const double v, const int dur) {
    auto p = std::make_shared<RunPlan>();
    p->sessionName = "ManualFourAxis"; p->sessionTime = QDateTime::currentDateTime(); p->durationSec = dur;
    p->axes.resize(4);
    p->axes[0].ptz.presetLongitude = h1; p->axes[0].ptz.presetLatitude = v;
    p->axes[1].ptz.presetLongitude = h2; p->axes[1].ptz.presetLatitude = v;
    p->axes[2].ptz.presetLongitude = h3; p->axes[2].ptz.presetLatitude = v;
    p->axes[3].ptz.presetLongitude = h4; p->axes[3].ptz.presetLatitude = v;
    return p;
}

std::shared_ptr<RunPlan> RunPlan::makeOffsetFourAxis(const double offset, const double v, const int dur) {
    auto p = std::make_shared<RunPlan>();
    p->sessionName = "OffsetFourAxis"; p->sessionTime = QDateTime::currentDateTime(); p->durationSec = dur;
    p->axes.resize(4);
    p->axes[0].ptz.presetLongitude = offset;                       p->axes[0].ptz.presetLatitude = v;
    p->axes[1].ptz.presetLongitude = fmod(offset + 90.0, 360.0); p->axes[1].ptz.presetLatitude = v;
    p->axes[2].ptz.presetLongitude = fmod(offset + 180.0, 360.0); p->axes[2].ptz.presetLatitude = v;
    p->axes[3].ptz.presetLongitude = fmod(offset + 270.0, 360.0); p->axes[3].ptz.presetLatitude = v;
    return p;
}
