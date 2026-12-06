#ifndef PS3RECOMP_PAD_BUTTON_MAP_H
#define PS3RECOMP_PAD_BUTTON_MAP_H
#include <stdint.h>
#include <string.h>

/* Physical slot -> guest bit, in CELL_PAD_CTRL order. Duplicate, missing or
 * unknown slots invalidate the entire profile so all commands stay reachable. */
static inline int pad_parse_map(const char* text, uint8_t dest[16])
{
    const char* digits = "0123456789abcdef";
    unsigned used = 0;
    if (text && strlen(text) == 16) {
        for (int i = 0; i < 16; ++i) {
            const char* digit = strchr(digits, text[i]);
            if (!digit || (used & (1u << (digit - digits)))) break;
            dest[i] = (uint8_t)(digit - digits);
            used |= 1u << dest[i];
        }
    }
    if (used == 0xffff) return strcmp(text, digits) != 0;
    for (int i = 0; i < 16; ++i) dest[i] = (uint8_t)i;
    return 0;
}
#endif
