#pragma once
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>

#include "Algorithm/Geometry.h" // NoRollUp / Vec3（去 roll 上向，纯算法原语）

class NoRollInteractorStyle : public vtkInteractorStyleTrackballCamera {
public:
    NoRollInteractorStyle() = default;

    void SetWorldUp(const LinAlg::Vec3 &up) { worldUp_ = up; }

    void Rotate() override {
        vtkInteractorStyleTrackballCamera::Rotate();
        FixRoll();
    }

    void Pan() override {
        vtkInteractorStyleTrackballCamera::Pan();
        FixRoll();
    }

private:
    LinAlg::Vec3 worldUp_{0.0, 0.0, 1.0};

    // 旋转/平移后把相机翻滚归零：视线 + 世界上向 → 无滚转上向，写回 ViewUp。
    // 纯几何构造统一走 Geometry::NoRollUp（前向 + 参考上向 → 去 roll 的单位上向）。
    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        double pos[3], focal[3];
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);

        const LinAlg::Vec3 viewDir{focal[0] - pos[0], focal[1] - pos[1], focal[2] - pos[2]};
        const LinAlg::Vec3 up = Geometry::NoRollUp(viewDir, worldUp_);
        if (up) // 视线∥上向→Empty()，退化不修
            camera->SetViewUp(up.x(), up.y(), up.z());
    }
};
