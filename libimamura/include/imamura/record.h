// The console functions a program calls, and a record of the calls to those nothing provides yet.
#ifndef IMAMURA_RECORD_H
#define IMAMURA_RECORD_H

namespace Imamura {

struct Function {
    unsigned int address; // in the console's executable
    const char* name;     // or what is known about it
    const char* piece;    // the part of the library it belongs to
    const char* provider; // the library function that does its work, or null when it only has a stand-in
};

const int kMaxRecordedArguments = 8;

struct CallRecord {
    unsigned long long count;
    unsigned long long thread; // the host's number for the thread of the last call
    int argumentCount;         // of the last call
    unsigned long long arguments[kMaxRecordedArguments];
};

// Gives the library the functions the program calls. The table is not copied.
void SetFunctions(const Function* functions, int count);

// The function at an address, or null when the table does not have it.
const Function* FindFunction(unsigned int address);

// Stands in for the function at an address: records the call and returns 0.
unsigned long long CallStandIn(unsigned int address, const unsigned long long* arguments, int argumentCount);

// The calls recorded for an address. False when there were none.
bool GetCallRecord(unsigned int address, CallRecord* record);

// In strict mode the first call to a stand-in prints itself and aborts the program.
void SetStrict(bool strict);

// Prints every stand-in that was called to the error output, the most called first.
void PrintCallRecords();

} // namespace Imamura

#endif
