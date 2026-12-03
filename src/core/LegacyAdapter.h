#ifndef LEGACY_ADAPTER_H
#define LEGACY_ADAPTER_H

#include "TraverseTypes.h"
#include <vector>

namespace traverse {

class LegacyAdapter {
public:
    static TraverseResult compute(
        const TraverseProjectConfig& config,
        const std::vector<StationInput>& stations
    );
};

} // namespace traverse

#endif // LEGACY_ADAPTER_H
