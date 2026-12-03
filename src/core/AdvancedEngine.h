#ifndef ADVANCED_ENGINE_H
#define ADVANCED_ENGINE_H

#include "TraverseTypes.h"
#include <vector>

namespace traverse {

class AdvancedEngine {
public:
    static TraverseResult compute(
        const TraverseProjectConfig& config,
        const std::vector<StationInput>& stations
    );
};

} // namespace traverse

#endif // ADVANCED_ENGINE_H
