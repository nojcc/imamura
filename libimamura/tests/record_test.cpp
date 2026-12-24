#include "imamura/record.h"

#include <csignal>

#include "test.h"

using namespace Imamura;

static const Function functions[] = {{0x100, "First", "os", "SomeProvider"}, {0x200, "Second", "video", nullptr}};

static void Table() {
    CHECK(FindFunction(0x100) == nullptr);
    SetFunctions(functions, 2);
    CHECK(FindFunction(0x100) == &functions[0]);
    CHECK(FindFunction(0x200) == &functions[1]);
    CHECK(FindFunction(0x300) == nullptr);
}

static void Calls() {
    SetFunctions(functions, 2);
    CallRecord record;
    CHECK(!GetCallRecord(0x200, &record));
    const unsigned long long arguments[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    CHECK(CallStandIn(0x200, arguments, 10) == 0);
    CHECK(GetCallRecord(0x200, &record));
    CHECK(record.count == 1 && record.argumentCount == 10 && record.arguments[7] == 8 && record.thread != 0);
    CallStandIn(0x200, arguments + 4, 1);
    CHECK(GetCallRecord(0x200, &record));
    CHECK(record.count == 2 && record.argumentCount == 1 && record.arguments[0] == 5);
}

static void Summary() {
    SetFunctions(functions, 2);
    const unsigned long long argument = 7;
    CallStandIn(0x300, nullptr, 0);
    CallStandIn(0x200, &argument, 1);
    CallStandIn(0x200, &argument, 1);
    PrintCallRecords();
}

static void Strict() {
    SetFunctions(functions, 2);
    std::signal(SIGABRT, [](int) { std::_Exit(0); });
    SetStrict(true);
    const unsigned long long argument = 7;
    CallStandIn(0x200, &argument, 1);
    CHECK(!"the call aborts");
}

int main(int argc, char** argv) {
    const TestCase cases[] = {{"table", Table}, {"calls", Calls}, {"summary", Summary}, {"strict", Strict}};
    return RunCase(cases, argc, argv);
}
