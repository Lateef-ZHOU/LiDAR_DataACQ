#pragma once
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>

#include "Algorithm/Geometry.h" // OrthonormalFrame（无滚转视基，与标定共用同一纯算法）

class NoRollInteractorStyle : public vtkInteractorStyleTrackballCamera {
public:
    NoRollInteractorStyle() {
        WorldUp[0] = 0.;
        WorldUp[1] = 0.;
        WorldUp[2] = 1.0;
    }

    void SetWorldUp(const double x, const double y, const double z) {
        WorldUp[0] = x;
        WorldUp[1] = y;
        WorldUp[2] = z;
    }

    void Rotate() override {
        vtkInteractorStyleTrackballCamera::Rotate();
        FixRoll();
    }

    void Pan() override {
        vtkInteractorStyleTrackballCamera::Pan();
        FixRoll();
    }

private:
    double WorldUp[3]{};

    // 旋转/平移后把相机翻滚归零：视线 + 世界上向 → 无滚转视基的 up，写回 ViewUp。
    // 无滚转视基的纯几何构造，统一走 Geometry::OrthonormalFrame（前向 + 参考上向 → 右/上正交基）。
    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        double pos[3], focal[3];
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);

        const Geometry::Vec3 viewDir{focal[0] - pos[0], focal[1] - pos[1], focal[2] - pos[2]};
        const Geometry::Vec3 worldUp{WorldUp[0], WorldUp[1], WorldUp[2]};
        Geometry::Vec3 right, newUp;
        if (!Geometry::OrthonormalFrame(viewDir, worldUp, right, newUp)) { return; } // 视线∥上向，退化不修
        camera->SetViewUp(newUp.x, newUp.y, newUp.z);
    }
};
