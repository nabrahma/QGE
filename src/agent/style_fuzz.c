// Any bytes may be a style.txt. Reading it ends, says at most a page, and leaves a palette that can be drawn with.
#include "agent/inner.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static char printed[64 * 1024];
    static Style style;
    if (size > 64 * 1024) return 0;
    char *copy = malloc(size ? size : 1);                  // of its own size, so that a read past the end is seen
    if (!copy) return 0;
    memcpy(copy, data, size);
    print_start(false);
    agent_capture(printed, sizeof printed);
    const bool fine = style_parse(copy, size, &style);
    agent_capture(NULL, 0);
    const ArtPalette *p = &style.palette;
    if (strlen(printed) >= sizeof printed - 1 || p->count > ART_COLORS || p->ramp_count > ART_RAMPS || style.rule_count > STYLE_RULES) abort();
    for (uint32_t i = 0; i < p->ramp_count; i++) if (!p->ramps[i].count || p->ramps[i].first + p->ramps[i].count > ART_COLORS) abort();
    for (uint32_t i = 1; i < p->count && fine; i++) if (p->ramp[i] >= p->ramp_count) abort();
    free(copy);
    return 0;
}
