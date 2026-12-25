// The memory the program shares with the 3DS's graphics and sound chips. It is ordinary memory, wherever the system put
// it, and every byte has two addresses of 32 bits: the one a 3DS program uses, and the one the chips use. What a chip
// reads holds such addresses, because a pointer does not fit there.
#ifndef IMAMURA_MEMORY_H
#define IMAMURA_MEMORY_H

namespace Imamura {

// There are two areas. These are the chips' addresses.
const unsigned kVideoMemory = 0x18000000;
const unsigned kVideoMemorySize = 0x600000;
const unsigned kMainMemory = 0x20000000;
const unsigned kMainMemorySize = 0x8000000;

// The program's addresses of the same two. The number of one of the chips' addresses can be another place here.
const unsigned kProgramMainMemory = 0x14000000;
const unsigned kProgramVideoMemory = 0x1F000000;

// The memory at one of the chips' addresses. Null when not all of the bytes are in one area. It starts as zeros.
void* GetGraphicsMemory(unsigned address, unsigned size);

// The same for an address of the program.
void* GetProgramMemory(unsigned address, unsigned size);

// The program's address of a place in this memory. The end of an area has one, too. 0 for a null pointer and for all
// other memory. Going from one place to another changes the address by as much as the pointer, even between the areas.
unsigned GetProgramAddress(const void* pointer);

// The chips' address for one of the program's. 0 when it is in neither area.
unsigned GetChipAddress(unsigned programAddress);

} // namespace Imamura

#endif
