#pragma once
#include <vtkCamera.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkRenderer.h>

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
    double pos[3]{}, focal[3]{}, viewDir[3]{}, right[3]{}, newUp[3]{};

    void FixRoll() {
        if (!this->CurrentRenderer) { return; }
        vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
        if (!camera) { return; }
        camera->GetPosition(pos);
        camera->GetFocalPoint(focal);
        viewDir[0] = focal[0] - pos[0];
        viewDir[1] = focal[1] - pos[1];
        viewDir[2] = focal[2] - pos[2];

        right[0] = viewDir[1] * WorldUp[2] - viewDir[2] * WorldUp[1];
        right[1] = viewDir[2] * WorldUp[0] - viewDir[0] * WorldUp[2];
        right[2] = viewDir[0] * WorldUp[1] - viewDir[1] * WorldUp[0];

        newUp[0] = right[1] * viewDir[2] - right[2] * viewDir[1];
        newUp[1] = right[2] * viewDir[0] - right[0] * viewDir[2];
        newUp[2] = right[0] * viewDir[1] - right[1] * viewDir[0];

        if (const double rightLen = right[0] * right[0] + right[1] * right[1] + right[2] * right[2]; rightLen < 1e-10) {
            return;
        }
        camera->SetViewUp(newUp[0], newUp[1], newUp[2]);
    }
};
