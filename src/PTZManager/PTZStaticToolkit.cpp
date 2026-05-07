#include "PTZStaticToolkit.h"

quint16 PTZStaticToolkit::Longitude2Code(const quint16 longitude) {
    return longitude % 36000;
}

quint16 PTZStaticToolkit::Latitude2Code(const quint16 latitude) {
    return 36000 - latitude % 36000;
}

quint16 PTZStaticToolkit::Code2Longitude(const quint16 code) {
    return code % 36000;
}

quint16 PTZStaticToolkit::Code2Latitude(const quint16 code) {
    int latitude = 36000 - static_cast<int>(code);
    if (latitude < -18000) {
        latitude += 36000;
    } else if (latitude >= 18000) {
        latitude -= 36000;
    }
    return static_cast<quint16>(latitude);
}
