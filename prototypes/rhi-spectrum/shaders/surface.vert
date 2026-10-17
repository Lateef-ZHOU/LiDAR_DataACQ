#version 440
layout(location = 0) in float height;
layout(location = 1) in vec2 gridPosition;
layout(location = 0) out float normalizedHeight;
layout(std140, binding = 0) uniform Camera { mat4 mvp; vec4 worldScale; } camera;
void main()
{
    normalizedHeight = height;
    vec3 worldPosition = vec3(gridPosition, height * camera.worldScale.x);
    gl_Position = camera.mvp * vec4(worldPosition, 1.0);
}
