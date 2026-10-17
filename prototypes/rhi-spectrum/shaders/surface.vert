#version 440
layout(location = 0) in float height;
layout(location = 1) in vec2 gridPosition;
layout(location = 0) out float normalizedHeight;
layout(location = 1) out vec2 meshPosition;
// surfaceScale: 世界高度、X/Y 方向网格间隔数，末项保留。
layout(std140, binding = 0) uniform Camera { mat4 mvp; vec4 surfaceScale; } camera;
void main()
{
    normalizedHeight = height;
    meshPosition = (gridPosition + 1.0) * 0.5 * camera.surfaceScale.yz;
    vec3 worldPosition = vec3(gridPosition, height * camera.surfaceScale.x);
    gl_Position = camera.mvp * vec4(worldPosition, 1.0);
}
