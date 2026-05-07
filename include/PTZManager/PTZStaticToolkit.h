#pragma once
#include <QtGlobal>

// ============================================================
// PTZStaticToolkit — 纯静态 PTZ 工具函数
//
// V7 变化：
//   · 移除串口列表方法（已由 ListForComboBox 子类承担）
//   · 仅保留角度编解码（quint16 centi-degrees ↔ Pelco-D code）
// ============================================================
class PTZStaticToolkit {
public:
    PTZStaticToolkit() = delete;
    ~PTZStaticToolkit() = delete;

    static quint16 Longitude2Code(quint16 longitude);
    static quint16 Latitude2Code(quint16 latitude);
    static quint16 Code2Longitude(quint16 code);
    static quint16 Code2Latitude(quint16 code);
};
