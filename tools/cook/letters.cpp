// The Chinese and Japanese letters of a game: those that its files contain, and no others. A game with none of them has no such blob.
#define _Static_assert static_assert
#include "font.h"
#include <algorithm>
#include <cstring>
#include <filesystem>

namespace fs = std::filesystem;
static const uint32_t VERSION = 1;                         // raise it when assets/letters/cjk.ttc or what is made of it changes

extern "C" { const void *(*cook_letters_file)(size_t *bytes); }           // set by the program, which has the file inside

// The same files as src/session/letters.c looks into, and as an export takes along.
static const struct { const char *folder, *ending; } PLACES[] = {{"", ".lua"}, {"things/", ".lua"}, {"scenes/", ".scene"}, {"documents/", ".doc"}, {"languages/", ".txt"}};

static bool has_kana(const uint8_t *set) {
    for (uint32_t c = 0x3041; c < 0x30FF; c++) if (c != 0x30FB && letters_has(set, c)) return true;       // the dot in the middle is of both
    return false;
}

bool find_letters(const std::string &project, GameLetters &out) {
    std::error_code none;
    uint8_t written[LETTER_SET] = {0};                     // without the translations
    std::vector<std::string> languages;
    out = GameLetters();
    out.set.assign(LETTER_SET, 0);
    bool any = false;
    const auto take = [&](const std::string &path, bool translation) {
        Bytes text;
        if (!read_file(path, text)) return;
        any |= letters_take(out.set.data(), reinterpret_cast<const char *>(text.data()), text.size());
        if (!translation) letters_take(written, reinterpret_cast<const char *>(text.data()), text.size());
    };
    for (const auto &place : PLACES)
        for (const fs::directory_entry &file : fs::directory_iterator(fs::u8path(project + "/" + place.folder), none)) {
            const fs::path name = file.path().filename();
            const bool translation = std::strcmp(place.folder, "languages/") == 0;
            if (name.u8string()[0] == '.' || name.extension().u8string() != place.ending || !fs::is_regular_file(file.path(), none)) continue;
            take(project + "/" + place.folder + name.u8string(), translation);
            if (translation) out.forms |= 1u << letter_form(name.stem().u8string().c_str());
        }
    take(project + "/project.qge", false);
    if (!any) return false;
    for (const uint32_t *c = LETTERS_SHARED; *c; c++) out.set[*c / 8] |= static_cast<uint8_t>(1u << *c % 8);
    out.forms &= ~1u;
    // What the game itself is written in: kana are Japanese. Without a word of it, it is what the only translation says.
    if (has_kana(written)) out.as_written = LETTERS_JAPANESE;
    else if (out.forms == 1u << LETTERS_JAPANESE) out.as_written = LETTERS_JAPANESE;
    else if (out.forms == 1u << LETTERS_TRADITIONAL) out.as_written = LETTERS_TRADITIONAL;
    uint64_t key = hash_bytes(HASH_START, &VERSION, sizeof VERSION);
    key = hash_bytes(key, &out.forms, sizeof out.forms);
    key = hash_bytes(key, &out.as_written, sizeof out.as_written);
    out.key = hash_bytes(key, out.set.data(), out.set.size());
    return true;
}

bool make_letters(const GameLetters &letters, Cooked &out, std::string &error) {
    size_t bytes = 0;
    const void *file = cook_letters_file ? cook_letters_file(&bytes) : nullptr;
    if (!file) { error = "QGE's own file of Chinese and Japanese letters is missing. Get a new copy of QGE"; return false; }
    std::vector<uint32_t> unknown;
    if (!cook_letters(static_cast<const uint8_t *>(file), bytes, letters.set.data(), letters.as_written, letters.forms, out, unknown, error)) return false;
    unknown.erase(std::remove_if(unknown.begin(), unknown.end(), [](uint32_t c) { return !is_wide_letter(c); }), unknown.end());    // the fonts may have the others
    for (size_t i = 0; i < unknown.size() && i < 8; i++) {
        char text[128];
        const uint32_t c = unknown[i];
        const char shown[5] = {char(c < 0x10000 ? 0xE0 | c >> 12 : 0xF0 | c >> 18), char(0x80 | (c >> (c < 0x10000 ? 6 : 12) & 63)), char(0x80 | (c >> (c < 0x10000 ? 0 : 6) & 63)), char(c < 0x10000 ? 0 : 0x80 | (c & 63)), 0};
        std::snprintf(text, sizeof text, "QGE has no letter %s (U+%04X), it shows as an empty box", shown, unsigned(c));
        out.warnings.push_back(text);
    }
    if (unknown.size() > 8) out.warnings.push_back("and " + std::to_string(unknown.size() - 8) + " more that QGE does not have");
    return true;
}
