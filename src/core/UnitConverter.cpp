#include "UnitConverter.h"

namespace traverse {

double UnitConverter::convertDistance(double value, DistanceUnit from, DistanceUnit to) {
    if (from == to) return value;
    if (from == DistanceUnit::Meters && to == DistanceUnit::Feet) {
        return value / METERS_PER_FOOT;
    }
    return value * METERS_PER_FOOT;
}

double UnitConverter::toMeters(double value, DistanceUnit unit) {
    return convertDistance(value, unit, DistanceUnit::Meters);
}

double UnitConverter::fromMeters(double meters, DistanceUnit unit) {
    return convertDistance(meters, DistanceUnit::Meters, unit);
}

double UnitConverter::convertArea(double sqUnits, DistanceUnit fromUnit, DistanceUnit toUnit) {
    if (fromUnit == toUnit) return sqUnits;
    double factor = METERS_PER_FOOT * METERS_PER_FOOT;
    if (fromUnit == DistanceUnit::Feet && toUnit == DistanceUnit::Meters) {
        return sqUnits * factor;
    }
    return sqUnits / factor;
}

double UnitConverter::areaToHectares(double sqUnits, DistanceUnit unit) {
    double sqm = convertArea(sqUnits, unit, DistanceUnit::Meters);
    return sqm / SQ_METERS_PER_HECTARE;
}

double UnitConverter::areaToAcres(double sqUnits, DistanceUnit unit) {
    double sqm = convertArea(sqUnits, unit, DistanceUnit::Meters);
    return sqm / SQ_METERS_PER_ACRE;
}

const char* UnitConverter::unitSymbol(DistanceUnit unit) {
    return unit == DistanceUnit::Meters ? "m" : "ft";
}

const char* UnitConverter::unitName(DistanceUnit unit) {
    return unit == DistanceUnit::Meters ? "Meters" : "Feet";
}

const char* UnitConverter::areaUnitSymbol(DistanceUnit unit) {
    return unit == DistanceUnit::Meters ? "m\xC2\xB2" : "ft\xC2\xB2";
}

} // namespace traverse
