#pragma once
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkObjectFactory.h>

class NoRollInteractorStyle : public vtkInteractorStyleTrackballCamera {
public:
    static NoRollInteractorStyle *New();
    vtkTypeMacro(NoRollInteractorStyle, vtkInteractorStyleTrackballCamera);

    void SetWorldUp(double x, double y, double z);

protected:
    NoRollInteractorStyle();
    ~NoRollInteractorStyle() override = default;

    void Rotate() override;
    void Pan() override;

private:
    double WorldUp[3];
    void FixRoll();

    double pos[3], focal[3], viewDir[3], right[3], newUp[3];
};
