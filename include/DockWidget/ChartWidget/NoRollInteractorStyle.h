#pragma once
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>

#include "Algorithm/Matrix.h" // LinAlg::Vec3（只需向量代数；本类不碰朝向/云台，故不依赖 Geometry）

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

    // 去 roll = 两次叉积：up' = (forward×up)×forward。**不归一**（相机 SetViewUp 自会归一），仅在结果
    // 过小（forward∥up 或视线≈0）时返 Empty。判退化用模方、免 sqrt——本函数每帧高频调用，越简越好。
    [[nodiscard]] static LinAlg::Vec3 noRollUp(const LinAlg::Vec3 &forward, const LinAlg::Vec3 &up) {
        const LinAlg::Vec3 up2 = LinAlg::Vec3::cross(LinAlg::Vec3::cross(forward, up), forward);
        return up2.norm2() < 1e-12 ? LinAlg::Vec3::Empty() : up2;
    }

    // 旋转/平移后把相机翻滚归零：视线 + 世界上向 → 无滚转上向，写回 ViewUp。
    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        double pos[3], focal[3];
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);

        const LinAlg::Vec3 viewDir{focal[0] - pos[0], focal[1] - pos[1], focal[2] - pos[2]};
        const LinAlg::Vec3 up = noRollUp(viewDir, worldUp_);
        if (up) // 视线∥上向→Empty()，退化不修
            camera->SetViewUp(up.x(), up.y(), up.z());
    }
};
