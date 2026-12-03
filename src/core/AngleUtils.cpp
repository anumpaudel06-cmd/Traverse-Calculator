#include "AngleUtils.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace traverse {

namespace {
constexpr double PI = 3.141592653589793238462643383279502884;

std::string trimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}
} // namespace

double degToRad(double deg) { return deg * (PI / 180.0); }
double radToDeg(double rad) { return rad * (180.0 / PI); }
double degToGrad(double deg) { return deg * (200.0 / 180.0); }
double gradToDeg(double grad) { return grad * (180.0 / 200.0); }

double normalizeBearing(double deg) {
    if (!std::isfinite(deg)) return 0.0;
    double r = std::fmod(deg, 360.0);
    if (r < 0.0) r += 360.0;
    if (r >= 360.0 || std::abs(r - 360.0) < 1e-12) r = 0.0;
    return r;
}

double shortestAngularDiff(double a, double b) {
    double diff = normalizeBearing(a) - normalizeBearing(b);
    if (diff > 180.0) diff -= 360.0;
    if (diff < -180.0) diff += 360.0;
    return diff;
}

void decomposeDms(
    double decimalDeg,
    bool wrap360,
    bool wholeSeconds,
    int& outSign,
    int& outDeg,
    int& outMin,
    double& outSec
) {
    outSign = 1;
    double val = decimalDeg;
    if (wrap360) {
        val = normalizeBearing(val);
    } else if (val < 0.0) {
        outSign = -1;
        val = -val;
    }

    if (wholeSeconds) {
        long long totalSec = std::llround(val * 3600.0);
        if (wrap360) {
            constexpr long long FULL_CIRCLE_S = 360LL * 3600LL;
            totalSec = ((totalSec % FULL_CIRCLE_S) + FULL_CIRCLE_S) % FULL_CIRCLE_S;
        }
        outDeg = static_cast<int>(totalSec / 3600LL);
        long long rem = totalSec % 3600LL;
        outMin = static_cast<int>(rem / 60LL);
        outSec = static_cast<double>(rem % 60LL);
    } else {
        long long totalCentisec = std::llround(val * 360000.0);
        if (wrap360) {
            constexpr long long FULL_CIRCLE_CS = 360LL * 360000LL;
            totalCentisec = ((totalCentisec % FULL_CIRCLE_CS) + FULL_CIRCLE_CS) % FULL_CIRCLE_CS;
        }
        outDeg = static_cast<int>(totalCentisec / 360000LL);
        long long rem = totalCentisec % 360000LL;
        outMin = static_cast<int>(rem / 6000LL);
        outSec = static_cast<double>(rem % 6000LL) / 100.0;
    }
}

std::string formatDms(
    double decimalDeg,
    bool wrap360,
    bool deflectionMode,
    bool wholeSeconds
) {
    int sign = 1, d = 0, m = 0;
    double s = 0.0;
    decomposeDms(decimalDeg, wrap360, wholeSeconds, sign, d, m, s);

    char buf[80];
    if (wholeSeconds) {
        int isec = static_cast<int>(std::llround(s));
        if (deflectionMode) {
            const char* dirTag = (sign >= 0) ? " R" : " L";
            std::snprintf(buf, sizeof(buf), "%d\xC2\xB0 %02d' %02d\"%s", d, m, isec, dirTag);
        } else if (wrap360) {
            std::snprintf(buf, sizeof(buf), "%03d\xC2\xB0 %02d' %02d\"", d, m, isec);
        } else {
            const char* prefix = (sign < 0) ? "-" : "";
            std::snprintf(buf, sizeof(buf), "%s%d\xC2\xB0 %02d' %02d\"", prefix, d, m, isec);
        }
    } else {
        if (deflectionMode) {
            const char* dirTag = (sign >= 0) ? " R" : " L";
            std::snprintf(buf, sizeof(buf), "%d\xC2\xB0 %02d' %05.2f\"%s", d, m, s, dirTag);
        } else if (wrap360) {
            std::snprintf(buf, sizeof(buf), "%03d\xC2\xB0 %02d' %05.2f\"", d, m, s);
        } else {
            const char* prefix = (sign < 0) ? "-" : "";
            std::snprintf(buf, sizeof(buf), "%s%d\xC2\xB0 %02d' %05.2f\"", prefix, d, m, s);
        }
    }
    return std::string(buf);
}

void wcbToQuadrant(double wcbDeg, char& ns, double& qAngleDeg, char& ew) {
    double b = normalizeBearing(wcbDeg);
    if (b <= 90.0) {
        ns = 'N';
        ew = 'E';
        qAngleDeg = b;
    } else if (b <= 180.0) {
        ns = 'S';
        ew = 'E';
        qAngleDeg = 180.0 - b;
    } else if (b <= 270.0) {
        ns = 'S';
        ew = 'W';
        qAngleDeg = b - 180.0;
    } else {
        ns = 'N';
        ew = 'W';
        qAngleDeg = 360.0 - b;
    }
}

double quadrantToWcb(char ns, double qAngleDeg, char ew) {
    char nsu = static_cast<char>(std::toupper(static_cast<unsigned char>(ns)));
    char ewu = static_cast<char>(std::toupper(static_cast<unsigned char>(ew)));
    double a = std::clamp(qAngleDeg, 0.0, 90.0);
    if (nsu == 'N' && ewu == 'E') return normalizeBearing(a);
    if (nsu == 'S' && ewu == 'E') return normalizeBearing(180.0 - a);
    if (nsu == 'S' && ewu == 'W') return normalizeBearing(180.0 + a);
    if (nsu == 'N' && ewu == 'W') return normalizeBearing(360.0 - a);
    return normalizeBearing(a);
}

std::string formatQuadrantBearing(double wcbDeg, bool wholeSeconds) {
    char ns = 'N', ew = 'E';
    double qDeg = 0.0;
    wcbToQuadrant(wcbDeg, ns, qDeg, ew);
    return std::string(1, ns) + " " + formatDms(qDeg, false, false, wholeSeconds) + " " + std::string(1, ew);
}

double dmsToDecimal(int deg, int min, double sec, int sign) {
    double mag = static_cast<double>(std::abs(deg))
               + static_cast<double>(std::abs(min)) / 60.0
               + std::abs(sec) / 3600.0;
    return (sign < 0) ? -mag : mag;
}

ParsedAngle parseAngleString(const std::string& input) {
    ParsedAngle res;
    std::string s = trimAscii(input);
    if (s.empty()) {
        res.errorMessage = "Empty angle value.";
        return res;
    }

    // Normalize Unicode symbols to ASCII spaces/separators
    s = replaceAll(s, "\xC2\xB0", " ");   // °
    s = replaceAll(s, "\xE2\x80\xB2", " "); // ′
    s = replaceAll(s, "\xE2\x80\xB3", " "); // ″
    s = replaceAll(s, "\xCB\x9A", " ");   // ˚
    s = replaceAll(s, "'", " ");
    s = replaceAll(s, "\"", " ");
    s = replaceAll(s, "d", " ");
    s = replaceAll(s, "D", " ");
    s = replaceAll(s, "m", " ");
    s = replaceAll(s, "M", " ");
    s = replaceAll(s, "s", " ");
    s = replaceAll(s, "S", " ");

    // Check Quadrant Bearing format: N ... E / S ... W (before removing letters)
    std::string origUpper = trimAscii(input);
    for (char& c : origUpper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if ((origUpper.front() == 'N' || origUpper.front() == 'S') &&
        (origUpper.back() == 'E' || origUpper.back() == 'W') &&
        origUpper.size() >= 3) {
        char ns = origUpper.front();
        char ew = origUpper.back();
        std::string inner = trimAscii(input.substr(1, input.size() - 2));
        ParsedAngle innerParsed = parseAngleString(inner);
        if (!innerParsed.valid || innerParsed.decimalDeg < 0.0 || innerParsed.decimalDeg > 90.0) {
            res.errorMessage = "Quadrant bearing angle must be between 0° and 90°.";
            return res;
        }
        double wcb = quadrantToWcb(ns, innerParsed.decimalDeg, ew);
        res.valid = true;
        res.isQuadrantBearing = true;
        res.decimalDeg = wcb;
        int sign = 1;
        decomposeDms(wcb, true, false, sign, res.deg, res.min, res.sec);
        return res;
    }

    // Check R/L deflection suffix
    int deflDir = 1;
    bool hasDefl = false;
    {
        std::string u = trimAscii(s);
        if (!u.empty()) {
            char last = static_cast<char>(std::toupper(static_cast<unsigned char>(u.back())));
            if (last == 'R' || last == 'L') {
                hasDefl = true;
                deflDir = (last == 'R') ? 1 : -1;
                s = trimAscii(u.substr(0, u.size() - 1));
            }
        }
    }

    // Check leading sign
    int sign = 1;
    s = trimAscii(s);
    if (!s.empty() && s.front() == '-') {
        sign = -1;
        s = trimAscii(s.substr(1));
    } else if (!s.empty() && s.front() == '+') {
        s = trimAscii(s.substr(1));
    }
    if (hasDefl && deflDir < 0) {
        sign = -1;
    }

    // Replace '-' or ':' inside DMS like 97-39-25 or 97:39:25 with spaces
    for (char& c : s) {
        if (c == '-' || c == ':') c = ' ';
    }

    std::istringstream iss(s);
    std::vector<double> parts;
    std::string tok;
    while (iss >> tok) {
        char* endPtr = nullptr;
        double v = std::strtod(tok.c_str(), &endPtr);
        if (endPtr == tok.c_str() || *endPtr != '\0' || !std::isfinite(v)) {
            res.errorMessage = "Invalid numeric token in angle: '" + tok + "'.";
            return res;
        }
        parts.push_back(v);
    }

    if (parts.empty() || parts.size() > 3) {
        res.errorMessage = "Angle must be decimal degrees (e.g. 97.5) or DMS (e.g. 97 30 00).";
        return res;
    }

    res.hasDeflectionDir = hasDefl;
    res.deflectionDir = hasDefl ? deflDir : sign;

    if (parts.size() == 1) {
        // Single number: decimal degrees
        double val = parts[0] * sign;
        if (std::abs(val) > 360.0) {
            res.errorMessage = "Angle cannot exceed 360 degrees.";
            return res;
        }
        res.valid = true;
        res.decimalDeg = val;
        int dSign = 1;
        decomposeDms(val, false, false, dSign, res.deg, res.min, res.sec);
        return res;
    }

    // 2 or 3 parts: D M [S]
    double dRaw = parts[0];
    double mRaw = parts[1];
    double sRaw = (parts.size() == 3) ? parts[2] : 0.0;

    if (std::floor(dRaw) != dRaw || std::floor(mRaw) != mRaw) {
        res.errorMessage = "Degrees and minutes in DMS must be whole integers.";
        return res;
    }
    int d = static_cast<int>(dRaw);
    int m = static_cast<int>(mRaw);
    if (d < 0 || d >= 360 || m < 0 || m >= 60 || sRaw < 0.0 || sRaw >= 60.0) {
        res.errorMessage = "DMS out of range (Deg 0-359, Min 0-59, Sec 0-<60).";
        return res;
    }

    res.valid = true;
    res.deg = d;
    res.min = m;
    res.sec = sRaw;
    res.decimalDeg = dmsToDecimal(d, m, sRaw, sign);
    return res;
}

} // namespace traverse
