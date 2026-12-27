// Read by the compiler before Lua's own source (see CMakeLists.txt). It takes out the two places where Lua itself would
// give another result on another computer (PRD R1), and tells QGE of two things that Lua keeps to itself: work that no hook
// sees, and where the memory was full. The Lua source stays as it was downloaded.
#ifndef QGE_SCRIPT_LUA_CONFIG_H
#define QGE_SCRIPT_LUA_CONFIG_H

#define l_randomizePivot(L) 0   // table.sort would read the clock

// x ^ y would use pow() of the system, and those differ in the last digit. Whole exponents and square roots are exact work
// for every processor. Anything else is an error with file and line, like the functions that are missing from `math`.
// While Lua folds constants there is no line yet, so the result is NaN there, which it never folds: the error comes when the line runs.
#define QGE_POW_TEXT "x ^ y needs a whole number or 0.5 as y, so that every computer gets the same result"
#define luai_numpow(L, a, b) (qge_can_pow(b) || !isLua((L)->ci) ? qge_pow(a, b) : (luaG_runerror(L, QGE_POW_TEXT), 0.0))

static inline int qge_can_pow(double y) { return y == 0.5 || y == -0.5 || (y > -1e9 && y < 1e9 && y == (double)(int)y); }
static inline double qge_pow(double x, double y) {
    if (!qge_can_pow(y)) return __builtin_nan("");
    double size = y < 0 ? -y : y, result = 1;
    if (size == 0.5) result = __builtin_sqrt(x);
    for (unsigned n = (unsigned)size; n; n >>= 1, x *= x)
        if (n & 1) result *= x;
    return y < 0 ? 1 / result : result;
}

// ---- for qge_script.c ----
struct lua_State;
int  qge_lua_works(struct lua_State *L, unsigned long long steps);     // always 0. An error when the script ran too long
void qge_lua_throws(struct lua_State *L, int status);                  // just before the jump, so the stack is still there

// The hook counts instructions, and one instruction may call string.find, which can search for hours. So its innermost step counts, too,
// and the same for a plain search and for a comparison in table.sort. Each macro looks at the first word of its first argument: that is a
// type where the function is defined, and a name where it is called.
#define singlematch(a, b, c, d) QGE_MATCH_##a, b, c, d)
#define QGE_MATCH_MatchState singlematch(MatchState
#define QGE_MATCH_ms singlematch((qge_lua_works(ms->L, 1), ms)
#define lmemfind(a, b, c, d) QGE_FIND_##a, b, c, d)
#define QGE_FIND_const lmemfind(const
#define QGE_FIND_s lmemfind(qge_lua_works(L, (ls - init) / 64) + s
#define sort_comp(a, b, c) QGE_SORT_##a, b, c)
#define QGE_SORT_lua_State sort_comp(lua_State
#define QGE_SORT_L sort_comp((qge_lua_works(L, 1), L)

// Full memory calls no message handler, so nobody would know the line. These two are what ldo.c has for C, with one call more.
#define LUAI_THROW(L, c) (qge_lua_throws(L, (c)->status), longjmp((c)->b, 1))
#define LUAI_TRY(L, c, f, ud) if (setjmp((c)->b) == 0) ((f)(L, ud))
#endif
