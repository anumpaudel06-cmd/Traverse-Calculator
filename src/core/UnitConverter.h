#ifndef UNIT_CONVERTER_H
#define UNIT_CONVERTER_H

#include "TraverseTypes.h"

namespace traverse {

class UnitConverter {
public:
    static constexpr double METERS_PER_FOOT = 0.3048;
    static constexpr double METERS_PER_US_SURVEY_FOOT = 1200.0 / 3937.0;
    static constexpr double SQ_METERS_PER_HECTARE = 10000.0;
    static constexpr double SQ_METERS_PER_ACRE = 4046.8564224;
    static constexpr double SQ_FEET_PER_ACRE = 43560.0;

    static double convertDistance(double value, DistanceUnit from, DistanceUnit to);
    static double toMeters(double value, DistanceUnit unit);
    static double fromMeters(double meters, DistanceUnit unit);

    static double convertArea(double sqUnits, DistanceUnit fromUnit, DistanceUnit toUnit);
    static double areaToHectares(double sqUnits, DistanceUnit unit);
    static double areaToAcres(double sqUnits, DistanceUnit unit);

    static const char* unitSymbol(DistanceUnit unit);
    static const char* unitName(DistanceUnit unit);
    static const char* areaUnitSymbol(DistanceUnit unit);
};

} // namespace traverse

#endif // UNIT_CONVERTER_H
