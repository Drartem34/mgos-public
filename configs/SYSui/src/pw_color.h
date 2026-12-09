// pw_color.h — спільна база піксельних шпалер: RGB, hsl/hex, easing (namespace pw). Включається з pixel_waves.h.
#pragma once
#include <cairo.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <atomic>
#include <thread>

namespace pw {

struct RGB { double r, g, b; };

inline bool parse_hex(const std::string& h, RGB& out) {
    if (h.size() != 7 || h[0] != '#') return false;
    unsigned v = 0;
    if (sscanf(h.c_str() + 1, "%06x", &v) != 1) return false;
    out = {((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0};
    return true;
}

inline void rgb_hsl(RGB c, double& h, double& s, double& l) {
    double mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b});
    l = (mx + mn) / 2; h = s = 0;
    if (mx == mn) return;
    double d = mx - mn;
    s = l > 0.5 ? d / (2 - mx - mn) : d / (mx + mn);
    if (mx == c.r) h = (c.g - c.b) / d + (c.g < c.b ? 6 : 0);
    else if (mx == c.g) h = (c.b - c.r) / d + 2;
    else h = (c.r - c.g) / d + 4;
    h *= 60;
}

inline double hue2(double p, double q, double t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.0 / 6) return p + (q - p) * 6 * t;
    if (t < 0.5) return q;
    if (t < 2.0 / 3) return p + (q - p) * (2.0 / 3 - t) * 6;
    return p;
}

inline RGB hsl_rgb(double h, double s, double l) {
    h = std::fmod(std::fmod(h, 360) + 360, 360) / 360;
    if (s <= 0) return {l, l, l};
    double q = l < 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
    return {hue2(p, q, h + 1.0 / 3), hue2(p, q, h), hue2(p, q, h - 1.0 / 3)};
}

inline std::string to_hex(RGB c) {
    char b[8];
    snprintf(b, sizeof b, "#%02x%02x%02x", (int)std::lround(std::clamp(c.r, 0.0, 1.0) * 255),
             (int)std::lround(std::clamp(c.g, 0.0, 1.0) * 255), (int)std::lround(std::clamp(c.b, 0.0, 1.0) * 255));
    return b;
}
// rgba() без локалі (uk_UA пише кому — CSS ламається)
inline std::string to_rgba(RGB c, double a) {
    int m = (int)std::lround(std::clamp(a, 0.0, 1.0) * 1000);
    char b[64];
    snprintf(b, sizeof b, "rgba(%d,%d,%d,%d.%03d)", (int)std::lround(c.r * 255), (int)std::lround(c.g * 255),
             (int)std::lround(c.b * 255), m / 1000, m % 1000);
    return b;
}

inline double ease_out_cubic(double x) { x = std::clamp(x, 0.0, 1.0); return 1 - std::pow(1 - x, 3); }
inline double smooth(double x) { x = std::clamp(x, 0.0, 1.0); return x * x * (3 - 2 * x); }

}  // namespace pw

