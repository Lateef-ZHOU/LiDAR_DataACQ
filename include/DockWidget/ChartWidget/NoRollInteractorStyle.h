#pragma once
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>

#include "Algorithm/Geometry.h" // OrthonormalFrame / Vec3（无滚转视基，与标定共用同一纯算法）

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

    // 旋转/平移后把相机翻滚归零：视线 + 世界上向 → 无滚转视基的 up，写回 ViewUp。
    // 无滚转视基的纯几何构造，统一走 LinAlg::OrthonormalFrame（前向 + 参考上向 → 正交基，只取 up）。
    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        double pos[3], focal[3];
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);

        const LinAlg::Vec3 viewDir{focal[0] - pos[0], focal[1] - pos[1], focal[2] - pos[2]};
        if (const auto frame = LinAlg::OrthonormalFrame(viewDir, worldUp_)) // 视线∥上向→nullopt，退化不修
            camera->SetViewUp(frame->up.x, frame->up.y, frame->up.z);
    }
};
