// Finds data that a script keeps outside `state`, where saving, loading and reloading lose it.
#include "script/qge_script.h"
#include <stdio.h>
#include <string.h>

// The name of the first part of the state that differs, or NULL.
static const char *first_difference(const SimRules *a, const SimRules *b) {
    SimSection in_a[SIM_MAX_SECTIONS], in_b[SIM_MAX_SECTIONS];
    uint32_t count = a->sections(a->state, in_a);
    if (b->sections(b->state, in_b) != count) return "the number of sections";
    for (uint32_t i = 0; i < count; i++)
        if (in_a[i].hash != in_b[i].hash || strcmp(in_a[i].name, in_b[i].name) != 0) return in_a[i].name;
    return NULL;
}

bool script_hidden_state(const HiddenStateTest *t, uint64_t seed, const InputFrame *inputs, uint32_t ticks, uint32_t every, char *why, size_t why_bytes) {
    static const char ADVICE[] = "the script keeps data outside state, for example a counter in a file-level local";
    const SimRules *a = t->straight, *b = t->reloaded;
    uint32_t reloads = 0;
    a->init(a->state, seed);
    b->init(b->state, seed);
    for (uint32_t tick = 1; tick <= ticks; tick++) {
        if (!a->step(a->state, &inputs[tick - 1])) { snprintf(why, why_bytes, "tick %u fails, with or without reloading", tick); return false; }
        if (!b->step(b->state, &inputs[tick - 1])) {
            snprintf(why, why_bytes, "tick %u fails after %u reloads and works without them: %s", tick, reloads, ADVICE);
            return false;
        }
        const char *part = first_difference(a, b);
        if (part) {
            snprintf(why, why_bytes, "%s differs at tick %u after %u reloads: %s", part, tick, reloads, ADVICE);
            return false;
        }
        if (tick % every != 0) continue;
        size_t bytes = b->save(b->state, t->buffer, t->buffer_bytes);
        if (bytes == 0) { snprintf(why, why_bytes, "tick %u cannot be saved", tick); return false; }
        if (!t->reload(b->state)) { snprintf(why, why_bytes, "the files do not load again at tick %u", tick); return false; }
        if (!b->load(b->state, t->buffer, bytes)) { snprintf(why, why_bytes, "the save of tick %u does not load", tick); return false; }
        reloads++;
        part = first_difference(a, b);
        if (part) { snprintf(why, why_bytes, "%s differs right after saving and loading tick %u", part, tick); return false; }
    }
    if (why_bytes) why[0] = 0;
    return true;
}
