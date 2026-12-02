#ifndef FUZZER_HISTORY_HPP
#define FUZZER_HISTORY_HPP

#include <cstdint>
#include <map>
#include <string>

using History = std::map<std::string, std::uint64_t>;

// Missing history is empty. On failure, output is unchanged and error is set.
bool read_history(History& history, std::string& error);
// Atomically increment an ID, preserving all other IDs. Empty IDs are invalid.
bool increment_history(const std::string& id, std::string& error);

#endif
