#include "RunPlan.h"
#include <cmath>

std::shared_ptr<RunPlan> RunPlan::makeFixedAxis(const double hAngle, const double vAngle, const int durationSec) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = FixedAxis;
    plan->sessionName = "FixedAxis";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->durationSec = durationSec;
    plan->axes.resize(1);
    plan->axes[0].presetLongitude = hAngle;
    plan->axes[0].presetLatitude = vAngle;
    return plan;
}

std::shared_ptr<RunPlan> RunPlan::makeManualFourAxis(const double h1, const double h2, const double h3, const double h4,
                                                      const double vAngle, const int durationSec) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = ManualFourAxis;
    plan->sessionName = "ManualFourAxis";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->durationSec = durationSec;
    plan->axes.resize(4);
    plan->axes[0].presetLongitude = h1; plan->axes[0].presetLatitude = vAngle;
    plan->axes[1].presetLongitude = h2; plan->axes[1].presetLatitude = vAngle;
    plan->axes[2].presetLongitude = h3; plan->axes[2].presetLatitude = vAngle;
    plan->axes[3].presetLongitude = h4; plan->axes[3].presetLatitude = vAngle;
    return plan;
}

std::shared_ptr<RunPlan> RunPlan::makeOffsetFourAxis(const double offset, const double vAngle, const int durationSec) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = OffsetFourAxis;
    plan->sessionName = "OffsetFourAxis";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->durationSec = durationSec;
    plan->axes.resize(4);
    plan->axes[0].presetLongitude = offset;                            plan->axes[0].presetLatitude = vAngle;
    plan->axes[1].presetLongitude = std::fmod(offset + 90.0, 360.0); plan->axes[1].presetLatitude = vAngle;
    plan->axes[2].presetLongitude = std::fmod(offset + 180.0, 360.0); plan->axes[2].presetLatitude = vAngle;
    plan->axes[3].presetLongitude = std::fmod(offset + 270.0, 360.0); plan->axes[3].presetLatitude = vAngle;
    return plan;
}

std::shared_ptr<RunPlan> RunPlan::makeDAQTest(const bool saveDataFlag, const int durationSec,
                                               const double longitude, const double latitude) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = DAQTest;
    plan->sessionName = "Test";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->saveData = saveDataFlag;
    plan->isLoop = true;
    plan->durationSec = durationSec;
    plan->axes.resize(1);
    plan->axes[0].presetLongitude = longitude;
    plan->axes[0].presetLatitude = latitude;
    return plan;
}

std::shared_ptr<RunPlan> RunPlan::makePTZAngleTest(const double longitude, const double latitude) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = PTZAngleTest;
    plan->sessionName = "PTZTest";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->axes.resize(1);
    plan->axes[0].presetLongitude = longitude;
    plan->axes[0].presetLatitude = latitude;
    return plan;
}

std::shared_ptr<RunPlan> RunPlan::makePTZDirecTest(const int hSpeed, const int vSpeed) {
    auto plan = std::make_shared<RunPlan>();
    plan->mode = PTZDirecTest;
    plan->sessionName = "PTZTest";
    plan->sessionTime = QDateTime::currentDateTime();
    plan->ptzHSpeed = hSpeed;
    plan->ptzVSpeed = vSpeed;
    plan->axes.resize(1);
    return plan;
}
