#version 440
layout(location = 0) in float normalizedHeight;
layout(location = 0) out vec4 fragColor;
void main()
{
    // 固定蓝紫—青绿—黄一条色带，颜色只随显示高度变化。
    float t = clamp(normalizedHeight, 0.0, 1.0);
    vec3 low = vec3(0.24, 0.18, 0.52);
    vec3 mid = vec3(0.08, 0.66, 0.61);
    vec3 high = vec3(0.98, 0.88, 0.30);
    vec3 color = t < 0.5 ? mix(low, mid, t * 2.0) : mix(mid, high, (t - 0.5) * 2.0);
    fragColor = vec4(color, 1.0);
}
