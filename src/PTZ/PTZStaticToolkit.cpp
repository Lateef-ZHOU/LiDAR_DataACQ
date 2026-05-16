#include "PTZStaticToolkit.h"

#include <cmath>

quint16 PTZStaticToolkit::Longitude2Code(const double &longitude) {
    return static_cast<quint16>(std::lround(longitude * 100.0)) % 36000;
}

quint16 PTZStaticToolkit::Latitude2Code(const double &latitude) {
    return 36000 - static_cast<quint16>(std::lround(latitude * 100.0)) % 36000;
}

double PTZStaticToolkit::Code2Longitude(const quint16 &code) {
    return code % 36000 / 100.0;
}

double PTZStaticToolkit::Code2Latitude(const quint16 &code) {
    int latitude = 36000 - static_cast<int>(code);
    if (latitude < -18000) {
        latitude += 36000;
    } else if (latitude >= 18000) {
        latitude -= 36000;
    }
    return latitude / 100.0;
}
