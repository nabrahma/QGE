#include "text/letters.h"
#include <string.h>

const uint32_t LETTERS_SHARED[] = {0xB7, 0x2014, 0x2015, 0x2018, 0x2019, 0x201C, 0x201D, 0x2025, 0x2026, 0};

uint32_t text_decode(const char **at, const char *end) {
    const uint8_t *p = (const uint8_t *)*at;
    uint32_t c = p[0], n = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : 9;
    if (n < 9 && (size_t)(end - *at) > n) {
        static const uint32_t LOWEST[4] = {0, 0x80, 0x800, 0x10000};
        uint32_t value = n ? c & (0x3Fu >> n) : c, good = 1;
        for (uint32_t i = 1; i <= n; i++) {
            good &= (p[i] & 0xC0) == 0x80;
            value = value << 6 | (p[i] & 0x3F);
        }
        if (good && value >= LOWEST[n] && value <= 0x10FFFF && (value < 0xD800 || value > 0xDFFF)) {
            *at += n + 1;
            return value;
        }
    }
    *at += 1;
    return 0xFFFD;
}

LetterForm letter_form(const char *language) {
    char low[16] = "";
    for (size_t i = 0; i < sizeof low - 1 && language[i]; i++) low[i] = (char)(language[i] >= 'A' && language[i] <= 'Z' ? language[i] + 32 : language[i] == '_' ? '-' : language[i]);
    if (strcmp(low, "ja") == 0 || strncmp(low, "ja-", 3) == 0) return LETTERS_JAPANESE;
    if (strcmp(low, "zh") != 0 && strncmp(low, "zh-", 3) != 0) return LETTERS_AS_WRITTEN;
    return strstr(low, "-tw") || strstr(low, "-hk") || strstr(low, "-mo") || strstr(low, "-hant") ? LETTERS_TRADITIONAL : LETTERS_SIMPLIFIED;
}

bool is_wide_letter(uint32_t c) {
    return (c >= 0x2E80 && c < 0xA000) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFE30 && c < 0xFE50) || (c >= 0xFF00 && c < 0xFFF0) || (c >= 0x20000 && c < 0x30000);
}

bool letters_take(uint8_t set[LETTER_SET], const char *text, size_t bytes) {
    bool any = false;
    for (const char *at = text, *const end = text + bytes; at < end;) {
        if ((uint8_t)*at < 0x80) { at++; continue; }
        const uint32_t c = text_decode(&at, end);
        if (c >= LETTER_SET * 8 || c == 0xFFFD || c == 0xFEFF) continue;
        set[c / 8] |= (uint8_t)(1u << c % 8);
        any |= is_wide_letter(c);
    }
    return any;
}

static bool is_one_of(uint32_t c, const char *all) {
    for (const char *at = all, *const end = all + strlen(all); at < end;) if (text_decode(&at, end) == c) return true;
    return false;
}

// The rules of Japanese typesetting (JIS X 4051), which are those of Chinese as well: what closes, ends or lengthens belongs to the
// character before it, what opens to the one behind it.
bool line_may_break(uint32_t before, uint32_t after) {
    static const char STARTS_NO_LINE[] = "!%),.:;?]}°·’”‥…、。々〉》」』】〕〗〙〛〜〞〟〻ぁぃぅぇぉっゃゅょゎゕゖ゛゜ゝゞ゠ァィゥェォッャュョヮヵヶ・ーヽヾㇰㇱㇲㇳㇴㇵㇶㇷㇸㇹㇺㇻㇼㇽㇾㇿ"
                                         "！％），．：；？］｝～｠｡｣､･ｧｨｩｪｫｬｭｮｯｰﾞﾟ￠";
    static const char ENDS_NO_LINE[] = "$([{£¥‘“〈《「『【〔〖〘〚〝＄（［｛｟｢￡￥";
    if (after == ' ' || after == 0x3000) return false;                           // a space hangs over the end of the line, and there it breaks
    return !is_one_of(after, STARTS_NO_LINE) && !is_one_of(before, ENDS_NO_LINE);
}
