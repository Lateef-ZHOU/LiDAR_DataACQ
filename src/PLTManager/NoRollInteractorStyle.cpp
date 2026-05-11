#include "NoRollInteractorStyle.h"
#include <vtkCamera.h>
#include <vtkObjectFactory.h>
#include <vtkRenderer.h>

vtkStandardNewMacro(NoRollInteractorStyle);

NoRollInteractorStyle::NoRollInteractorStyle() {
    WorldUp[0] = 0.;
    WorldUp[1] = 0.;
    WorldUp[2] = 1.0;
}

void NoRollInteractorStyle::SetWorldUp(double x, double y, double z) {
    WorldUp[0] = x;
    WorldUp[1] = y;
    WorldUp[2] = z;
}

void NoRollInteractorStyle::Rotate() {
    vtkInteractorStyleTrackballCamera::Rotate();
    FixRoll();
}

void NoRollInteractorStyle::Pan() {
    vtkInteractorStyleTrackballCamera::Pan();
    FixRoll();
}

void NoRollInteractorStyle::FixRoll() {
    if (!this->CurrentRenderer) return;
    vtkCamera *camera = this->CurrentRenderer->GetActiveCamera();
    if (!camera) return;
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

    double rightLen = right[0] * right[0] + right[1] * right[1] + right[2] * right[2];
    if (rightLen < 1e-10) return;
    camera->SetViewUp(newUp[0], newUp[1], newUp[2]);
}
