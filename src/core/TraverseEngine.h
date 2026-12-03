#ifndef TRAVERSE_ENGINE_H
#define TRAVERSE_ENGINE_H

#include "TraverseTypes.h"
#include <vector>

namespace traverse {

class TraverseEngine {
public:
    static TraverseResult compute(
        const TraverseProjectConfig& config,
        const std::vector<StationInput>& stations
    );

    static TraverseProjectConfig createSampleProject();
    static TraverseProjectConfig createMandatoryTestProject(std::vector<StationInput>& outStations);
    static std::vector<StationInput> createSampleStations();
};

} // namespace traverse

#endif // TRAVERSE_ENGINE_H
