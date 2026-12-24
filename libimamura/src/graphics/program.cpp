#include "graphics/program.h"

#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace Imamura::Graphics {
namespace {

// The operations of the instructions that only change the flow, by their numbers
enum Flow {
    kBreak = 0x20,
    kNothing = 0x21,
    kEnd = 0x22,
    kBreakIf = 0x23,
    kCall = 0x24,
    kCallIf = 0x25,
    kCallIfSwitch = 0x26,
    kIfSwitch = 0x27,
    kIf = 0x28,
    kLoop = 0x29,
    kJumpIf = 0x2C,
    kJumpIfSwitch = 0x2D
};

constexpr unsigned kInverted = 0x18; // from here on the second operand is the one that can be a constant
constexpr unsigned kCompare = 0x2E;  // two numbers
constexpr unsigned kMultiplyAddInverted = 0x30;
constexpr unsigned kMultiplyAdd = 0x38; // to 0x3F, eight numbers, as the ones before

struct Calculation {
    Operation operation;
    int sourceCount;
};

std::optional<Calculation> GetCalculation(unsigned number) {
    switch (number) {
        case 0x00: return {{Operation::kAdd, 2}};
        case 0x01: return {{Operation::kDot3, 2}};
        case 0x02: return {{Operation::kDot4, 2}};
        case 0x03: case 0x18: return {{Operation::kDotHomogeneous, 2}};
        case 0x05: return {{Operation::kExponential, 1}};
        case 0x06: return {{Operation::kLogarithm, 1}};
        case 0x08: return {{Operation::kMultiply, 2}};
        case 0x09: case 0x1A: return {{Operation::kSetGreaterEqual, 2}};
        case 0x0A: case 0x1B: return {{Operation::kSetLess, 2}};
        case 0x0B: return {{Operation::kFloor, 1}};
        case 0x0C: return {{Operation::kMaximum, 2}};
        case 0x0D: return {{Operation::kMinimum, 2}};
        case 0x0E: return {{Operation::kReciprocal, 1}};
        case 0x0F: return {{Operation::kReciprocalRoot, 1}};
        case 0x12: return {{Operation::kMoveToAddress, 1}};
        case 0x13: return {{Operation::kMove, 1}};
        default: return std::nullopt;
    }
}

unsigned GetBits(unsigned value, int first, int count) {
    return value >> first & ((1u << count) - 1);
}

class Decoder {
public:
    Decoder(const State& state, Program* program, std::string* error)
        : m_state(state), m_program(*program), m_error(*error) {}

    bool Run(unsigned start) {
        std::vector<Node> nodes;
        if (!Decode({start, kCodeSize, false, true}, &nodes)) {
            return false;
        }
        m_program.functions.push_back(std::move(nodes));
        return true;
    }

private:
    // Instructions from the first one up to the last one, which is not a part of it
    struct Block {
        unsigned begin;
        unsigned end;
        bool isInLoop;
        bool hasToEnd; // the program, before the block does
    };

    bool Fail(unsigned position, const char* reason) {
        char text[120];
        std::snprintf(text, sizeof(text), "the vertex program %s, at instruction %u", reason, position);
        m_error = text;
        return false;
    }

    bool Decode(const Block& block, std::vector<Node>* result) {
        std::set<unsigned> targets; // of the jumps so far that go on further down
        std::vector<Node>* nodes = result;
        for (unsigned position = block.begin; position < block.end;) {
            targets.erase(targets.begin(), targets.upper_bound(position));
            if (nodes == result && !targets.empty()) {
                Node part{NodeKind::kFrom};
                part.number = static_cast<int>(position);
                result->push_back(std::move(part));
                nodes = &result->back().then;
            }
            Node node{NodeKind::kInstruction};
            unsigned next = position + 1;
            if (!DecodeNode(block, position, &node, &next)) {
                return false;
            }
            const bool isEnd = node.kind == NodeKind::kEnd;
            const bool isJump = node.kind == NodeKind::kIf && node.then.size() == 1 &&
                                node.then[0].kind == NodeKind::kJump;
            if (isJump) {
                targets.insert(static_cast<unsigned>(node.then[0].number));
            }
            if (m_state.code[position] >> 26 != kNothing) {
                nodes->push_back(std::move(node));
            }
            if (isEnd) {
                if (targets.empty()) {
                    return true; // nothing leads to what follows
                }
                next = *targets.begin();
            }
            const auto target = targets.begin();
            if (target != targets.end() && *target < next) {
                return Fail(position, "has a jump into something");
            }
            if (isJump || (target != targets.end() && *target == next)) {
                nodes = result; // another part begins
            }
            position = next;
        }
        return !block.hasToEnd || Fail(block.begin, "does not end");
    }

    // Reads what is at a position, with the blocks that belong to it, and finds out where it goes on.
    bool DecodeNode(const Block& block, unsigned position, Node* node, unsigned* next) {
        const unsigned word = m_state.code[position];
        const unsigned number = word >> 26;
        const unsigned destination = GetBits(word, 10, 12);
        const unsigned count = GetBits(word, 0, 8);
        switch (number) {
            case kNothing:
                return true;
            case kEnd:
                node->kind = NodeKind::kEnd;
                return true;
            case kBreak:
            case kBreakIf:
                if (!block.isInLoop) {
                    return Fail(position, "leaves a loop outside of one");
                }
                node->kind = NodeKind::kBreak;
                if (number == kBreakIf) {
                    *node = Wrap(ReadFlags(word), std::move(*node));
                }
                return true;
            case kCall:
            case kCallIf:
            case kCallIfSwitch:
                node->kind = NodeKind::kCall;
                if (!FindFunction(position, destination, destination + count, &node->number)) {
                    return false;
                }
                if (number != kCall) {
                    *node = Wrap(number == kCallIf ? ReadFlags(word) : ReadSwitch(word), std::move(*node));
                }
                return true;
            case kIf:
            case kIfSwitch:
                node->kind = NodeKind::kIf;
                node->condition = number == kIf ? ReadFlags(word) : ReadSwitch(word);
                *next = destination + count;
                if (destination <= position || *next > block.end) {
                    return Fail(position, "has a branch that crosses another");
                }
                return Decode({position + 1, destination, block.isInLoop, false}, &node->then) &&
                       Decode({destination, *next, block.isInLoop, false}, &node->otherwise);
            case kLoop:
                node->kind = NodeKind::kLoop;
                node->number = static_cast<int>(GetBits(word, 22, 2));
                *next = destination + 1; // the last instruction is a part of the loop
                if (destination <= position || *next > block.end) {
                    return Fail(position, "has a loop that crosses a branch");
                }
                return Decode({position + 1, *next, true, false}, &node->then);
            case kJumpIf:
            case kJumpIfSwitch: {
                if (destination <= position || destination > block.end) {
                    return Fail(position, "jumps back or out of something");
                }
                node->kind = NodeKind::kJump;
                node->number = static_cast<int>(destination);
                Condition condition = number == kJumpIf ? ReadFlags(word) : ReadSwitch(word);
                condition.isInverted = number == kJumpIfSwitch && count % 2 != 0;
                *node = Wrap(condition, std::move(*node));
                return true;
            }
            default:
                return ReadInstruction(word, &node->instruction) ||
                       Fail(position, "has an instruction that is not supported");
        }
    }

    // A function for a range of instructions that is called. Ranges that are called more than once get one.
    bool FindFunction(unsigned position, unsigned begin, unsigned end, int* number) {
        const auto [entry, isNew] = m_functions.try_emplace({begin, end}, kIsBeingDecoded);
        if (isNew) {
            std::vector<Node> nodes;
            if (end > kCodeSize) {
                return Fail(position, "calls what is outside of it");
            }
            if (!Decode({begin, end, false, false}, &nodes)) {
                return false;
            }
            entry->second = static_cast<int>(m_program.functions.size());
            m_program.functions.push_back(std::move(nodes));
        } else if (entry->second == kIsBeingDecoded) {
            return Fail(position, "calls itself");
        }
        *number = entry->second;
        return true;
    }

    static Node Wrap(const Condition& condition, Node node) {
        Node branch{NodeKind::kIf};
        branch.condition = condition;
        branch.then.push_back(std::move(node));
        return branch;
    }

    static Condition ReadSwitch(unsigned word) {
        return {true, static_cast<int>(GetBits(word, 22, 4)), FlagTest::kEither, {}, false};
    }

    static Condition ReadFlags(unsigned word) {
        return {false,
                0,
                static_cast<FlagTest>(GetBits(word, 22, 2)),
                {GetBits(word, 25, 1) != 0, GetBits(word, 24, 1) != 0},
                false};
    }

    // The descriptor has a sign and four parts for each of the three operands.
    Source ReadSource(unsigned number, unsigned descriptor, int operand, unsigned address) {
        const int first = 4 + 9 * operand;
        Source source{};
        source.bank = number < 0x10 ? Bank::kInput : number < 0x20 ? Bank::kTemporary : Bank::kConstant;
        source.index = static_cast<int>(number < 0x20 ? number & 0xF : number - 0x20);
        source.isNegative = GetBits(descriptor, first, 1);
        for (int i = 0; i < 4; i++) {
            source.parts[i] = static_cast<int>(GetBits(descriptor, first + 7 - 2 * i, 2));
        }
        source.address = source.bank == Bank::kConstant ? static_cast<int>(address) : 0;
        if (source.bank == Bank::kInput) {
            m_program.inputs |= 1u << source.index;
        }
        return source;
    }

    static void ReadTarget(unsigned number, unsigned descriptor, Instruction* instruction) {
        instruction->target = number < 0x10 ? Bank::kOutput : Bank::kTemporary;
        instruction->index = static_cast<int>(number & 0xF);
        for (int i = 0; i < 4; i++) {
            instruction->parts |= GetBits(descriptor, 3 - i, 1) << i;
        }
    }

    bool ReadInstruction(unsigned word, Instruction* instruction) {
        const unsigned number = word >> 26;
        if (number >= kMultiplyAddInverted) {
            const unsigned descriptor = m_state.descriptors[GetBits(word, 0, 5)];
            const bool isInverted = number < kMultiplyAdd;
            const unsigned address = GetBits(word, 22, 2);
            instruction->operation = Operation::kMultiplyAdd;
            instruction->sourceCount = 3;
            instruction->sources[0] = ReadSource(GetBits(word, 17, 5), descriptor, 0, 0);
            if (isInverted) {
                instruction->sources[1] = ReadSource(GetBits(word, 12, 5), descriptor, 1, 0);
                instruction->sources[2] = ReadSource(GetBits(word, 5, 7), descriptor, 2, address);
            } else {
                instruction->sources[1] = ReadSource(GetBits(word, 10, 7), descriptor, 1, address);
                instruction->sources[2] = ReadSource(GetBits(word, 5, 5), descriptor, 2, 0);
            }
            ReadTarget(GetBits(word, 24, 5), descriptor, instruction);
            return true;
        }

        const unsigned descriptor = m_state.descriptors[GetBits(word, 0, 7)];
        const unsigned address = GetBits(word, 19, 2);
        const bool isCompare = number == kCompare || number == kCompare + 1;
        const bool isInverted = number >= kInverted && !isCompare;
        if (isCompare) {
            instruction->operation = Operation::kCompare;
            instruction->sourceCount = 2;
            for (int i = 0; i < 2; i++) {
                constexpr Compare kCompares[] = {Compare::kEqual,     Compare::kNotEqual, Compare::kLess,
                                                 Compare::kLessEqual, Compare::kGreater,  Compare::kGreaterEqual};
                const unsigned compare = GetBits(word, i == 0 ? 24 : 21, 3);
                if (compare >= std::size(kCompares)) {
                    return false;
                }
                instruction->compares[i] = kCompares[compare];
            }
        } else {
            const std::optional<Calculation> calculation = GetCalculation(number);
            if (!calculation) {
                return false;
            }
            instruction->operation = calculation->operation;
            instruction->sourceCount = calculation->sourceCount;
            ReadTarget(GetBits(word, 21, 5), descriptor, instruction);
        }
        const unsigned first = isInverted ? GetBits(word, 14, 5) : GetBits(word, 12, 7);
        const unsigned second = isInverted ? GetBits(word, 7, 7) : GetBits(word, 7, 5);
        instruction->sources[0] = ReadSource(first, descriptor, 0, isInverted ? 0 : address);
        if (instruction->sourceCount == 2) {
            instruction->sources[1] = ReadSource(second, descriptor, 1, isInverted ? address : 0);
        }
        return true;
    }

    static constexpr int kIsBeingDecoded = -1;

    const State& m_state;
    Program& m_program;
    std::string& m_error;
    std::map<std::pair<unsigned, unsigned>, int> m_functions;
};

} // namespace

bool DecodeProgram(const State& state, unsigned start, Program* program, std::string* error) {
    *program = {};
    return Decoder(state, program, error).Run(start);
}

} // namespace Imamura::Graphics
