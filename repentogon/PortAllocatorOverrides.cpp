// 1.9.7.20 port: zhlREPENTOGON's operator new/delete use the game's allocator, so that strings, vectors and other
// objects can be freed by the game and game memory can be freed by REPENTOGON (see libzhl/PortAllocator.h).
#include "PortAllocatorOverrides.inl"
