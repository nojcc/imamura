// Writes command lists for the 3DS's graphics chip: lists of values for its registers.
#ifndef IMAMURA_COMMANDS_H
#define IMAMURA_COMMANDS_H

namespace Imamura {

// The chip reads two areas of memory, by addresses of its own. Everything a list names is in one of them.
const unsigned kVideoMemory = 0x18000000;
const unsigned kVideoMemorySize = 0x600000;
const unsigned kMainMemory = 0x20000000;
const unsigned kMainMemorySize = 0x8000000;

// The memory at one of the chip's addresses. Null when not all of the bytes are in one area. It starts as zeros.
void* GetGraphicsMemory(unsigned address, unsigned size);

// The registers the library knows, by their numbers in the chip.
enum Register {
    kListEnd = 0x010,

    kCulling = 0x040, // 0 keeps all triangles, 1 the clockwise ones, 2 the others
    kViewportHalfWidth = 0x041, // of 24 bits, then its inverse, then both for the height
    kClipping = 0x047, // then the four numbers of the clipping plane
    kDepthScale = 0x04D,
    kDepthOffset = 0x04E,
    kOutputCount = 0x04F, // then what each output of the vertex program is for
    kScissor = 0x065, // the kind, then the first corner, then the last one
    kViewportCorner = 0x068,
    kDepthKind = 0x06D, // 1 for depth, 0 for depth times w

    kTexturesOn = 0x080,
    kTexture0 = 0x081, // border, size, filter and wrap, levels, address
    kTexture0Format = 0x08E,
    kPixelLighting = 0x08F,
    kTexture1 = 0x091,
    kTexture1Format = 0x096,
    kTexture2 = 0x099,
    kTexture2Format = 0x09E,

    kStage0 = 0x0C0, // sources, operands, operations, constant, scales
    kStage1 = 0x0C8,
    kStage2 = 0x0D0,
    kStage3 = 0x0D8,
    kStageBuffer = 0x0E0, // and the fog: 5 in its lowest three bits turns it on
    kFogColor = 0x0E1, // red in the lowest byte
    kFogTableIndex = 0x0E6,
    kFogTable = 0x0E8, // eight registers that all do the same
    kStage4 = 0x0F0,
    kStage5 = 0x0F8,
    kStageBufferColor = 0x0FD,

    kColorOperation = 0x100,
    kBlending = 0x101,
    kLogicOperation = 0x102,
    kBlendColor = 0x103,
    kAlphaTest = 0x104,
    kStencilTest = 0x105,
    kStencilOperations = 0x106,
    kDepthTest = 0x107, // and which colours are written
    kPictureFlush = 0x111,
    kColorRead = 0x112, // then writing colours, reading depth, writing depth
    kColorWrite = 0x113,
    kDepthRead = 0x114,
    kDepthWrite = 0x115,
    kDepthFormat = 0x116,
    kColorFormat = 0x117,
    kDepthAddress = 0x11C,
    kColorAddress = 0x11D,
    kPictureSize = 0x11E,

    // For each of eight lights, 16 registers apart: two highlights, diffuse and ambient colour, position in two,
    // direction of a spotlight in two, a gap, the kind, and how far the light reaches in two
    kLight0 = 0x140,
    kAmbientLight = 0x1C0,
    kLightCount = 0x1C2, // less one
    kLighting = 0x1C3, // which tables it uses and what for, and bump maps
    kLightingOff = 0x1C4, // what of that is off
    kLightTableIndex = 0x1C5, // and which table, from bit 8 on
    kPixelLightingOff = 0x1C6, // the opposite of kPixelLighting. The chip wants both
    kLightTable = 0x1C8, // eight registers that all do the same
    kLightTableSigns = 0x1D0,
    kLightTableInputs = 0x1D1,
    kLightTableScales = 0x1D2,
    kLightOrder = 0x1D9, // four bits for each light that is on

    kVertexBase = 0x200, // then the kinds of the attributes, in two
    kVertexArray0 = 0x203, // offset, attributes, attributes and size; three registers for each of 12 arrays
    kIndices = 0x227,
    kVertexCount = 0x228,
    kGeometryStage = 0x229,
    kFirstVertex = 0x22A,
    kDrawVertices = 0x22E,
    kDrawIndexed = 0x22F,
    kFixedAttribute = 0x232, // the number, then the value in three
    kListSize0 = 0x238,
    kListSize1 = 0x239,
    kListAddress0 = 0x23A,
    kListAddress1 = 0x23B,
    kJump0 = 0x23C,
    kJump1 = 0x23D,
    kAttributeCount = 0x242,
    kDrawingMode = 0x245, // 0 to draw, 1 to set registers
    kSeparateTriangles = 0x253, // in its second byte, as in that of kGeometryStage: 1 for draws of separate triangles
    kTriangles = 0x25E,
    kRestartTriangles = 0x25F,

    kSwitches = 0x2B0,
    kIntegers = 0x2B1,
    kInputCount = 0x2B9,
    kProgramStart = 0x2BA,
    kInputMap = 0x2BB,
    kOutputMask = 0x2BD,
    kConstantIndex = 0x2C0, // then the values in eight
    kCodeIndex = 0x2CB,
    kCode = 0x2CC,
    kDescriptorIndex = 0x2D5,
    kDescriptors = 0x2D6
};

// Turns a number into one of the chip's, which have 16, 20 or 24 bits.
unsigned GetFloat16(float value);
unsigned GetFloat20(float value);
unsigned GetFloat24(float value);

// The lighting has 24 tables of 256 numbers from 0 to 1. The fog has one of 128.
const int kLightTableCount = 24;
const int kLightTableSize = 256;
const int kFogTableSize = 128;

class CommandWriter {
public:
    // The list goes to the graphics memory from the address on, which is a multiple of 16.
    CommandWriter(unsigned address, unsigned size);

    // Writes one register. The mask says which of the 4 bytes: its lowest bit is the lowest byte.
    void Write(unsigned id, unsigned value, unsigned mask = 0xF);
    // Writes values to one register after another, or all to the same one.
    void WriteFollowing(unsigned id, const unsigned* values, int count);
    void WriteRepeated(unsigned id, const unsigned* values, int count);

    // Writes four numbers for each of the vertex program's constants from the first one on.
    void WriteConstants(int first, const float* values, int count);
    void WriteFixedAttribute(int attribute, const float (&values)[4]);

    // Fill a table. The chip goes in a straight line from each number to the next, so there is one more than the table
    // has: the one the last would go to.
    void WriteLightTable(int table, const float (&values)[kLightTableSize + 1]);
    void WriteFogTable(const float (&values)[kFogTableSize + 1]);

    // Loads one program of a file in the 3DS's form (DVLB): its code, constants and outputs. False, with the reason on
    // the error output, when the file is damaged or the program is not a vertex program.
    bool LoadVertexProgram(const void* file, unsigned long long size, int program);

    // Ends the list and returns its size in bytes, or 0 when there was not enough room for it.
    unsigned Finish();

private:
    void WriteValues(unsigned id, const unsigned* values, int count, unsigned mask, bool isFollowing);

    unsigned* m_words;
    unsigned m_capacity;
    unsigned m_count = 0;
    bool m_isFull = false;
};

} // namespace Imamura

#endif
