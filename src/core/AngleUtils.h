#ifndef ANGLE_UTILS_H
#define ANGLE_UTILS_H

#include <string>

namespace traverse {

struct ParsedAngle {
    bool valid = false;
    bool isQuadrantBearing = false;
    bool hasDeflectionDir = false;
    int deflectionDir = 1; // +1 Right, -1 Left
    int deg = 0;
    int min = 0;
    double sec = 0.0;
    double decimalDeg = 0.0;
    std::string errorMessage;
};

double normalizeBearing(double deg);
double shortestAngularDiff(double a, double b);

void decomposeDms(
    double decimalDeg,
    bool wrap360,
    bool wholeSeconds,
    int& outSign,
    int& outDeg,
    int& outMin,
    double& outSec
);

std::string formatDms(
    double decimalDeg,
    bool wrap360 = false,
    bool deflectionMode = false,
    bool wholeSeconds = false
);

std::string formatQuadrantBearing(double wcbDeg, bool wholeSeconds = false);
void wcbToQuadrant(double wcbDeg, char& ns, double& qAngleDeg, char& ew);
double quadrantToWcb(char ns, double qAngleDeg, char ew);

double dmsToDecimal(int deg, int min, double sec, int sign = 1);
ParsedAngle parseAngleString(const std::string& input);

double degToRad(double deg);
double radToDeg(double rad);
double degToGrad(double deg);
double gradToDeg(double grad);

} // namespace traverse

#endif // ANGLE_UTILS_H
