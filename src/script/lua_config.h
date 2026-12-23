// Read by the compiler before Lua's own source (see CMakeLists.txt). It takes out the two places where Lua itself would
// give another result on another computer (PRD R1). The Lua source stays as it was downloaded.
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
#endif
