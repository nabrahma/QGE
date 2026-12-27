// The scripting module's public contract. No Lua type appears here.
#ifndef QGE_SCRIPT_H
#define QGE_SCRIPT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct Script Script;
typedef struct { int32_t cursor_x, cursor_y; bool pressed; } ScriptInput;

Script  *script_create(void *memory, size_t bytes, uint64_t seed);   // all Lua memory comes from this block
void     script_destroy(Script *s);
// Compiles and swaps in new game code. State is kept. On any error the old code stays and false is returned.
bool     script_load(Script *s, const char *text, size_t len, const char *name);
bool     script_start(Script *s);                                    // fresh state, then on_start
bool     script_tick(Script *s, const ScriptInput *in);              // on error the whole tick is undone
bool     script_draw(Script *s);                                     // on_draw may not change state
size_t   script_save(Script *s, void *dst, size_t cap);              // 0 on error
bool     script_restore(Script *s, const void *src, size_t len);     // false on malformed input
uint64_t script_hash(Script *s);
const char *script_error(const Script *s);                           // file, line and message
#endif
