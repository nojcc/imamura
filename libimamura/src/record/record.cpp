#include "imamura/record.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include <SDL3/SDL_thread.h>

namespace Imamura {
namespace {

std::mutex mutex;
const Function* table = nullptr;
int tableCount = 0;
std::map<unsigned int, CallRecord> records;
bool isStrict = false;

const Function* Find(unsigned int address) {
    const Function* found =
        std::find_if(table, table + tableCount, [address](const Function& f) { return f.address == address; });
    return found == table + tableCount ? nullptr : found;
}

void Print(unsigned int address, const CallRecord& record) {
    const Function* function = Find(address);
    std::fprintf(stderr, "%8llu  0x%06X  %-9s %s (", record.count, address, function ? function->piece : "",
                 function ? function->name : "not in the table");
    for (int i = 0; i < std::min(record.argumentCount, kMaxRecordedArguments); i++) {
        std::fprintf(stderr, "%s0x%llX", i ? ", " : "", record.arguments[i]);
    }
    std::fprintf(stderr, "%s)\n", record.argumentCount > kMaxRecordedArguments ? ", ..." : "");
}

} // namespace

void SetFunctions(const Function* functions, int count) {
    std::lock_guard lock(mutex);
    table = functions;
    tableCount = count;
}

const Function* FindFunction(unsigned int address) {
    std::lock_guard lock(mutex);
    return Find(address);
}

unsigned long long CallStandIn(unsigned int address, const unsigned long long* arguments, int argumentCount) {
    std::lock_guard lock(mutex);
    CallRecord& record = records[address];
    record.count++;
    record.thread = SDL_GetCurrentThreadID();
    record.argumentCount = argumentCount;
    std::copy_n(arguments, std::min(argumentCount, kMaxRecordedArguments), record.arguments);
    if (isStrict) {
        std::fprintf(stderr, "Nothing provides this function yet:\n");
        Print(address, record);
        std::abort();
    }
    return 0;
}

bool GetCallRecord(unsigned int address, CallRecord* record) {
    std::lock_guard lock(mutex);
    auto found = records.find(address);
    if (found == records.end()) {
        return false;
    }
    *record = found->second;
    return true;
}

void SetStrict(bool strict) {
    std::lock_guard lock(mutex);
    isStrict = strict;
}

void PrintCallRecords() {
    std::lock_guard lock(mutex);
    std::vector<std::pair<unsigned int, CallRecord>> sorted(records.begin(), records.end());
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.second.count > b.second.count; });
    std::fprintf(stderr, "Calls to functions nothing provides yet, with the arguments of the last one:\n");
    for (const auto& [address, record] : sorted) {
        Print(address, record);
    }
}

} // namespace Imamura
