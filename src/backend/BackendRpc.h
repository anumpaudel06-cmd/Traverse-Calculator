#ifndef BACKEND_RPC_H
#define BACKEND_RPC_H

#include <string>

namespace traverse {

std::string handleBackendRequest(const std::string& requestJson, const std::string& dataDir);

} // namespace traverse

#endif // BACKEND_RPC_H
