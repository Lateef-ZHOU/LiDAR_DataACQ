#pragma once
#include <QtGlobal>

// ============================================================
// PTZStaticToolkit — 纯静态 PTZ 工具函数
//
// V7 变化：
//   · 移除串口列表方法（已由 ListForComboBox 子类承担）
//   · 角度编解码统一为 double（度），协议 code 仍为 quint16
// ============================================================
class PTZStaticToolkit {
public:
    PTZStaticToolkit() = delete;

    ~PTZStaticToolkit() = delete;

    // 角度(度) → Pelco-D code
    [[nodiscard]] static quint16 Longitude2Code(const double &longitude);

    [[nodiscard]] static quint16 Latitude2Code(const double &latitude);

    // Pelco-D code → 角度(度)
    [[nodiscard]] static double Code2Longitude(const quint16 &code);

    [[nodiscard]] static double Code2Latitude(const quint16 &code);
};
