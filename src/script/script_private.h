// Shared by qge_script.c and script_docs.c. Other modules include qge_script.h.
#ifndef QGE_SCRIPT_PRIVATE_H
#define QGE_SCRIPT_PRIVATE_H
#include "script/qge_script.h"
#include "lua.h"

typedef struct { bool is_text; lua_Integer number; const char *text; size_t bytes; } Key;

// Collects the keys of the table at `index`, whole numbers first, then texts in byte order. They stay valid until
// keys_drop(first), as long as the table keeps them. NULL, with a message pushed, when a key is something else.
const Key *sorted_keys(lua_State *L, int index, uint32_t *count);
void       keys_drop(lua_State *L, const Key *first);
void       push_key(lua_State *L, const Key *key);

bool       utf8_valid(const char *text, size_t bytes);

// Checks the table at `index` and fills *docs. A mistake is a Lua error that names the document and the item.
void       docs_read(lua_State *L, int index, const char *file, DocSet *docs);
void       docs_copy(DocSet *to, const DocSet *from);              // texts point into the new copy
#endif
