// The graphics chip's vertex programs, decoded. This is the same for every graphics card: writing a program in a card's
// language is up to others, such as metal.h.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "graphics/list.h"
#include "graphics/settings.h"

namespace Imamura::Graphics {

enum class Operation {
    kAdd,
    kDot3,
    kDot4,
    kDotHomogeneous, // of four parts, with 1 for the last one of the first operand
    kExponential,    // 2 to the power of. This and the ones marked * use the first part and give all parts the result.
    kLogarithm,      // * to the base 2
    kMultiply,
    kSetGreaterEqual, // 1 or 0
    kSetLess,
    kFloor,
    kMaximum,
    kMinimum,
    kReciprocal,     // *
    kReciprocalRoot, // *
    kMoveToAddress,
    kMove,
    kCompare, // sets the two flags
    kMultiplyAdd
};

enum class Bank { kInput, kTemporary, kConstant, kOutput };

struct Source {
    Bank bank;
    int index;
    std::array<int, 4> parts; // which part goes where, 0 for x to 3 for w
    bool isNegative;
    int address; // what is added to a constant's index: 0 nothing, 1 the address register's x, 2 its y, 3 the counter
};

struct Instruction {
    Operation operation;
    Bank target; // an output or a temporary register
    int index;
    unsigned parts; // the lowest bit is for x
    int sourceCount;
    std::array<Source, 3> sources;
    std::array<Compare, 2> compares; // for the two flags
};

// The numbers are the chip's.
enum class FlagTest { kEither, kBoth, kFirst, kSecond };

struct Condition {
    bool isSwitch;
    int number; // of the switch
    FlagTest test;
    std::array<bool, 2> flags; // the values the flags are compared with
    bool isInverted;
};

enum class NodeKind {
    kInstruction,
    kIf,
    kLoop, // number: which of the four sets of integers
    kCall, // number: which function
    kBreak, // out of the loop
    kJump, // number: the position it goes on at, which is further down in the same list of nodes
    kFrom, // number: a position. It is run unless a jump in front of it, in the same list, goes on behind it.
    kEnd   // of the whole program
};

struct Node {
    NodeKind kind;
    int number = 0;
    Instruction instruction{};
    Condition condition{};
    std::vector<Node> then{}; // or what a loop repeats, or what is at the position
    std::vector<Node> otherwise{};
};

struct Program {
    std::vector<std::vector<Node>> functions; // each after the ones it calls, and where the program starts last
    unsigned inputs = 0;                      // a bit for each one that is read
};

// False, with the reason, for a program that a vertex unit could not run, that jumps back, into something or out of it,
// or that uses an instruction the library does not have.
bool DecodeProgram(const State& state, unsigned start, Program* program, std::string* error);

} // namespace Imamura::Graphics
