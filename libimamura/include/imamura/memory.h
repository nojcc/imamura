// The memory the program shares with the graphics chip. It is ordinary memory, wherever the system put it, and every
// byte has an address of 32 bits too. What the chip reads holds such addresses, because a pointer does not fit there.
#ifndef IMAMURA_MEMORY_H
#define IMAMURA_MEMORY_H

namespace Imamura {

// The two areas, by the addresses the 3DS's chip has for them.
const unsigned kVideoMemory = 0x18000000;
const unsigned kVideoMemorySize = 0x600000;
const unsigned kMainMemory = 0x20000000;
const unsigned kMainMemorySize = 0x8000000;

// The memory at an address. Null when not all of the bytes are in one area. It starts as zeros.
void* GetGraphicsMemory(unsigned address, unsigned size);

// The address of a place in this memory. The end of an area has one, too. 0 for a null pointer and for all other memory.
// Going from one place to another changes the address by as much as the pointer, even between the areas.
unsigned GetGraphicsAddress(const void* pointer);

} // namespace Imamura

#endif
