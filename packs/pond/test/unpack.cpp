// Unpacks the squeezed PNDZ v7 recordings as the unit does, and holds them bit-for-bit against pond.bin.
//   unpack <squeezed.bin> <pond.bin>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../pond_unpack.h"
using namespace pond;

static u32* whole(const char* path, u32* bytes) {
    FILE* f = fopen(path, "rb");
    if (!f) exit(2);
    fseek(f, 0, SEEK_END);
    *bytes = (u32)ftell(f);
    rewind(f);
    u32* to = (u32*)malloc(*bytes);
    if (fread(to, 1, *bytes, f) != *bytes) exit(2);
    fclose(f);
    return to;
}

int main(int, char** argv) {
    u32 small, large;
    u32 *squeezed = whole(argv[1], &small), *right = whole(argv[2], &large);
    if (!squeezed_good(squeezed, small) || squeezed[SQ_ALL] != large) return puts("not a squeezed pond.bin"), 1;
    u32 room = squeezed_room(squeezed), bytes = squeezed[SQ_ALL], packed = squeezed[SQ_BYTES], goes = 1;
    u32* memory = (u32*)malloc(room);
    memcpy((char*)memory + room - packed, (const char*)squeezed + SQUEEZED_HEAD, packed);
    Unpacker u;
    begin_unpacking(&u, memory, squeezed);
    Unpacked how;
    while ((how = unpack_some(&u, 180)) == MORE) ++goes;
    bool good = how == ALL && (char*)u.out == (char*)memory + bytes && !memcmp(memory, right, bytes);
    printf("%u bytes from %u in %u goes: %s\n", bytes, packed, goes, good ? "the same to the last bit" : "NOT the same");
    free(memory);
    free(squeezed);
    free(right);
    return !good;
}
