// What Windows shows of a program: icon, name, version and maker stand in its resources. This writes them without any tool of
// Microsoft's, because QGE runs on PCs that have none. The old resources stay where they are and nobody looks at them any more; the
// new ones get a section of their own behind all others, so nothing in the program moves.
#include "cook.h"
#include <algorithm>
#include <cmath>
#include <cstring>

enum { DIRECTORY_RESOURCES = 2, DIRECTORY_SIGNATURE = 4, WINDOW_PROGRAM = 2 };
enum { TYPE_ICON = 3, TYPE_ICON_GROUP = 14, TYPE_VERSION = 16, ENGLISH = 1033, UNICODE_TEXT = 1200 };
enum { MAX_RESOURCES = 256 };                                  // QGE has one

static uint32_t get(const Bytes &b, size_t at, uint32_t bytes) {                  // 0 behind the end
    uint32_t value = 0;
    for (uint32_t i = 0; i < bytes && at + i < b.size(); i++) value |= static_cast<uint32_t>(b[at + i]) << (8 * i);
    return value;
}
static void set(Bytes &b, size_t at, uint32_t value, uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; i++) b[at + i] = static_cast<uint8_t>(value >> (8 * i));
}
static void put(Bytes &b, uint32_t value, uint32_t bytes) {
    b.resize(b.size() + bytes);
    set(b, b.size() - bytes, value, bytes);
}
static void fill(Bytes &b, size_t to) { b.resize((b.size() + to - 1) / to * to); }
static uint32_t up(uint32_t value, uint32_t to) { return (value + to - 1) / to * to; }

// ---- pictures ----
static float light_of(uint8_t c) {                             // of sRGB: only light can be added up
    const float v = static_cast<float>(c) / 255;
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
static uint8_t byte_of(float v) {
    v = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
    return static_cast<uint8_t>(std::min(std::max(v, 0.0f), 1.0f) * 255 + 0.5f);
}
void shrink(const Bytes &from, uint32_t side, uint32_t to, Bytes &out) {
    if (side == to) { out = from; return; }
    float lights[256];
    for (uint32_t i = 0; i < 256; i++) lights[i] = light_of(static_cast<uint8_t>(i));
    const float step = static_cast<float>(side) / static_cast<float>(to);
    out.resize(size_t{to} * to * 4);
    for (uint32_t y = 0; y < to; y++)
        for (uint32_t x = 0; x < to; x++) {
            const float x0 = static_cast<float>(x) * step, y0 = static_cast<float>(y) * step, x1 = x0 + step, y1 = y0 + step;
            float sum[4] = {}, area = 0;
            for (uint32_t v = static_cast<uint32_t>(y0); v < side && static_cast<float>(v) < y1; v++)
                for (uint32_t u = static_cast<uint32_t>(x0); u < side && static_cast<float>(u) < x1; u++) {
                    const float w = (std::min(x1, static_cast<float>(u + 1)) - std::max(x0, static_cast<float>(u)))
                                  * (std::min(y1, static_cast<float>(v + 1)) - std::max(y0, static_cast<float>(v)));
                    const uint8_t *p = &from[(size_t{v} * side + u) * 4];
                    const float a = static_cast<float>(p[3]) / 255 * w;
                    for (uint32_t c = 0; c < 3; c++) sum[c] += lights[p[c]] * a;
                    sum[3] += a;
                    area += w;
                }
            uint8_t *q = &out[(size_t{y} * to + x) * 4];
            for (uint32_t c = 0; c < 3; c++) q[c] = sum[3] > 0 ? byte_of(sum[c] / sum[3]) : 0;
            q[3] = static_cast<uint8_t>(std::min(sum[3] / area, 1.0f) * 255 + 0.5f);
        }
}

static Bytes bitmap(const Bytes &rgba, uint32_t side) {        // as an icon wants it: from the bottom up, twice as high, and behind it one bit for each pixel that is not there
    Bytes b;
    put(b, 40, 4);
    put(b, side, 4);
    put(b, side * 2, 4);
    put(b, 1, 2);
    put(b, 32, 2);
    for (int i = 0; i < 6; i++) put(b, 0, 4);
    for (uint32_t y = side; y-- > 0;)
        for (uint32_t x = 0; x < side; x++) {
            const uint8_t *p = &rgba[(size_t{y} * side + x) * 4];
            b.insert(b.end(), {p[2], p[1], p[0], p[3]});
        }
    for (uint32_t y = side; y-- > 0;) {
        const size_t row = b.size();
        b.resize(row + up(side, 32) / 8);
        for (uint32_t x = 0; x < side; x++)
            if (rgba[(size_t{y} * side + x) * 4 + 3] < 128) b[row + x / 8] |= static_cast<uint8_t>(0x80 >> (x & 7));
    }
    return b;
}

// ---- name, maker and version ----
static void put_text(Bytes &b, const std::string &text) {      // UTF-8 to UTF-16, with a zero. A byte that is no text becomes a question mark
    for (size_t i = 0; i < text.size();) {
        const uint8_t a = static_cast<uint8_t>(text[i]);
        const uint32_t more = a < 0x80 ? 0 : a >= 0xF0 && a < 0xF5 ? 3 : a >= 0xE0 ? 2 : 1;
        uint32_t c = more == 0 ? a : more == 1 ? a & 0x1Fu : more == 2 ? a & 0xFu : a & 7u;
        bool good = more == 0 || (a >= 0xC2 && a < 0xF5 && i + more < text.size());
        for (uint32_t k = 1; good && k <= more; k++) {
            const uint8_t next = static_cast<uint8_t>(text[i + k]);
            good = (next & 0xC0) == 0x80;
            c = c << 6 | (next & 0x3Fu);
        }
        good = good && c <= 0x10FFFF && !(c >= 0xD800 && c < 0xE000);
        i += good ? more + 1 : 1;
        if (!good) c = '?';
        if (c >= 0x10000) {
            put(b, 0xD800 + ((c - 0x10000) >> 10), 2);
            c = 0xDC00 + ((c - 0x10000) & 0x3FF);
        }
        put(b, c, 2);
    }
    put(b, 0, 2);
}
// A node of the version's tree: its length, the length of its value, whether that is text, its name, the value. What stands in it follows.
static size_t open_node(Bytes &b, const char *name, uint32_t value_length, bool text) {
    fill(b, 4);
    const size_t at = b.size();
    put(b, 0, 2);
    put(b, value_length, 2);
    put(b, text, 2);
    put_text(b, name);
    fill(b, 4);
    return at;
}
static void close_node(Bytes &b, size_t at) { set(b, at, static_cast<uint32_t>(b.size() - at), 2); }
static void put_string(Bytes &b, const char *name, const std::string &text) {
    Bytes wide;
    put_text(wide, text);
    const size_t at = open_node(b, name, static_cast<uint32_t>(wide.size() / 2), true);
    b.insert(b.end(), wide.begin(), wide.end());
    close_node(b, at);
}
static void numbers_of(const std::string &version, uint32_t out[4]) {             // "1.2 beta" is 1.2.0.0
    size_t i = 0;
    for (int k = 0; k < 4; k++) {
        out[k] = 0;
        for (; i < version.size() && version[i] >= '0' && version[i] <= '9'; i++) out[k] = std::min(out[k] * 10 + static_cast<uint32_t>(version[i] - '0'), 65535u);
        if (i < version.size() && version[i] == '.') i++;
        else i = version.size();
    }
}
static Bytes version_of(const Dress &d) {
    uint32_t n[4];
    numbers_of(d.version, n);
    Bytes b;
    const size_t root = open_node(b, "VS_VERSION_INFO", 52, false);
    for (uint32_t value : {0xFEEF04BDu, 0x10000u, n[0] << 16 | n[1], n[2] << 16 | n[3], n[0] << 16 | n[1], n[2] << 16 | n[3], 0x3Fu, 0u, 0x40004u, 1u, 0u, 0u, 0u}) put(b, value, 4);
    const size_t strings = open_node(b, "StringFileInfo", 0, true), table = open_node(b, "040904b0", 0, true);
    if (!d.maker.empty()) put_string(b, "CompanyName", d.maker);
    put_string(b, "FileDescription", d.title);                 // what the task manager and the question about the firewall show
    put_string(b, "FileVersion", d.version);
    put_string(b, "InternalName", d.title);
    put_string(b, "OriginalFilename", d.file);
    put_string(b, "ProductName", d.title);
    put_string(b, "ProductVersion", d.version);
    close_node(b, table);
    close_node(b, strings);
    const size_t vars = open_node(b, "VarFileInfo", 0, true), translation = open_node(b, "Translation", 4, false);
    put(b, ENGLISH, 2);
    put(b, UNICODE_TEXT, 2);
    close_node(b, translation);
    close_node(b, vars);
    close_node(b, root);
    return b;
}

// ---- the tree of resources: types, in each of them names, in each of those languages ----
struct Resource { uint32_t type, name, language, code_page; Bytes data; };

// Reads the ones that are there. Everything in the file is checked, for this is the only place where it is believed.
static bool read_resources(const Bytes &file, size_t start, size_t bytes, uint32_t address, std::vector<Resource> &out) {
    struct { size_t at; uint32_t ids[3]; int level; } todo[MAX_RESOURCES];
    size_t count = 1;
    todo[0] = {start, {}, 0};
    for (size_t t = 0; t < count; t++) {
        const auto now = todo[t];
        if (now.at + 16 > start + bytes) return false;
        const uint32_t names = get(file, now.at + 12, 2), ids = get(file, now.at + 14, 2);
        if (names || now.at + 16 + size_t{ids} * 8 > start + bytes) return false;           // one with a name in letters is none of ours
        for (uint32_t i = 0; i < ids; i++) {
            const uint32_t id = get(file, now.at + 16 + i * 8, 4), to = get(file, now.at + 20 + i * 8, 4);
            const size_t at = start + (to & 0x7FFFFFFF);
            if (at + 16 > start + bytes) return false;
            if ((to >> 31) != (now.level < 2)) return false;
            if (now.level < 2) {
                if (count == MAX_RESOURCES) return false;
                todo[count] = {at, {now.ids[0], now.ids[1], 0}, now.level + 1};
                todo[count++].ids[now.level] = id;
                continue;
            }
            const size_t place = get(file, at, 4), length = get(file, at + 4, 4);
            if (place < address || place - address > bytes || length > bytes - (place - address) || out.size() == MAX_RESOURCES) return false;
            const auto from = file.begin() + static_cast<std::ptrdiff_t>(start + (place - address));
            out.push_back({now.ids[0], now.ids[1], id, get(file, at + 8, 4), Bytes(from, from + static_cast<std::ptrdiff_t>(length))});
        }
    }
    return true;
}

static Bytes write_resources(std::vector<Resource> &all, uint32_t address) {      // address: where Windows puts the section
    std::sort(all.begin(), all.end(), [](const Resource &a, const Resource &b) {
        return a.type != b.type ? a.type < b.type : a.name != b.name ? a.name < b.name : a.language < b.language; });
    const auto differs = [&](size_t i, int level) {            // does the i-th one begin a new entry of this level?
        return i == 0 || all[i].type != all[i - 1].type || (level > 0 && all[i].name != all[i - 1].name) || level > 1;
    };
    // First all folders, level by level, then the entries for the data, then the data.
    size_t folders[3] = {1, 0, 0}, entries[3] = {};
    for (size_t i = 0; i < all.size(); i++)
        for (int level = 0; level < 3; level++) entries[level] += differs(i, level);
    folders[1] = entries[0], folders[2] = entries[1];
    size_t starts[4] = {0};
    for (int level = 0; level < 3; level++) starts[level + 1] = starts[level] + folders[level] * 16 + entries[level] * 8;
    Bytes b(starts[3] + all.size() * 16);
    size_t next[3] = {starts[0], starts[1], starts[2]};        // where the next folder of this level begins
    for (int level = 0; level < 3; level++) {
        size_t folder = 0, count = 0, below = level < 2 ? starts[level + 1] : starts[3];
        for (size_t i = 0; i < all.size(); i++) {
            if (level == 0 ? i == 0 : differs(i, level - 1)) { folder = next[level]; next[level] += 16; count = 0; }
            if (!differs(i, level)) continue;
            const size_t at = folder + 16 + count * 8;
            size_t inside = 0;                                 // so many entries has the folder that this one leads to
            for (size_t k = i; level < 2 && k < all.size() && (k == i || !differs(k, level)); k++) inside += differs(k, level + 1);
            set(b, at, level == 0 ? all[i].type : level == 1 ? all[i].name : all[i].language, 4);
            set(b, at + 4, static_cast<uint32_t>(below) | (level < 2 ? 0x80000000u : 0), 4);
            below += level < 2 ? 16 + inside * 8 : 16;
            set(b, folder + 14, static_cast<uint32_t>(++count), 2);
            next[level] += 8;
        }
    }
    for (size_t i = 0; i < all.size(); i++) {
        fill(b, 8);
        const size_t at = starts[3] + i * 16;
        set(b, at, address + static_cast<uint32_t>(b.size()), 4);
        set(b, at + 4, static_cast<uint32_t>(all[i].data.size()), 4);
        set(b, at + 8, all[i].code_page, 4);
        b.insert(b.end(), all[i].data.begin(), all[i].data.end());
    }
    return b;
}

static void add_icon(std::vector<Resource> &all, const Dress &d) {
    static const uint32_t SIDES[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};       // of the title bar, the taskbar and the desktop at 100 to 250 %
    Bytes group, small;
    uint32_t count = 0;
    for (uint32_t side : SIDES) count += side <= d.side;
    for (uint32_t value : {0u, 1u, count}) put(group, value, 2);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t side = SIDES[i];
        shrink(d.icon, d.side, side, small);
        all.push_back({TYPE_ICON, i + 1, ENGLISH, 0, bitmap(small, side)});
        for (uint32_t value : {side & 255, side & 255, 0u, 0u}) put(group, value, 1);                      // 256 is written as 0
        put(group, 1, 2);
        put(group, 32, 2);
        put(group, static_cast<uint32_t>(all.back().data.size()), 4);
        put(group, i + 1, 2);
    }
    all.push_back({TYPE_ICON_GROUP, 1, ENGLISH, 0, group});
}

bool dress_program(Bytes &program, const Dress &dress, std::string &error) {
    if (program.size() < 64 || program[0] != 'M' || program[1] != 'Z') return true;
    const auto wrong = [&](const char *why) { error = std::string("the program of QGE cannot be changed: ") + why; return false; };
    const size_t pe = get(program, 0x3C, 4), optional = pe + 24;
    const uint32_t sections = get(program, pe + 6, 2), optional_bytes = get(program, pe + 20, 2);
    if (pe > program.size() || optional + 240 > program.size() || get(program, pe, 4) != 0x4550 || get(program, optional, 2) != 0x20B || optional_bytes < 240 || get(program, optional + 108, 4) < 16)
        return wrong("it is no program for 64 bits");
    const size_t table = optional + optional_bytes, fresh = table + size_t{sections} * 40, directory = optional + 112;
    const uint32_t memory_step = get(program, optional + 32, 4), file_step = get(program, optional + 36, 4), headers = get(program, optional + 60, 4);
    if (sections == 0 || fresh + 40 > headers || headers > program.size() || memory_step < 512 || file_step < 512 || memory_step > 1 << 20 || file_step > 1 << 16)
        return wrong("there is no room for another section");
    for (size_t i = fresh; i < fresh + 40; i++)
        if (program[i]) return wrong("something stands behind its list of sections");

    std::vector<Resource> all;
    const uint32_t old = get(program, directory + DIRECTORY_RESOURCES * 8, 4);
    uint32_t address = 0;
    for (uint32_t i = 0; i < sections; i++) {
        const size_t s = table + size_t{i} * 40;
        const uint32_t size = get(program, s + 8, 4), at = get(program, s + 12, 4), raw_size = get(program, s + 16, 4), raw = get(program, s + 20, 4);
        if (raw > program.size() || raw_size > program.size() - raw || at > 1u << 30 || size > 1u << 30) return wrong("its list of sections is damaged");
        address = std::max(address, at + std::max(size, raw_size));
        if (!old || at != old) continue;
        if (!read_resources(program, raw, raw_size, at, all)) return wrong("its resources cannot be read");
        std::memcpy(&program[s], ".rsrc0\0\0", 8);             // Windows goes by the address and people by the name
    }
    if (old && all.empty()) return wrong("its resources are not where it says");
    all.erase(std::remove_if(all.begin(), all.end(), [](const Resource &r) { return r.type == TYPE_ICON || r.type == TYPE_ICON_GROUP || r.type == TYPE_VERSION; }), all.end());
    add_icon(all, dress);
    all.push_back({TYPE_VERSION, 1, ENGLISH, 0, version_of(dress)});

    address = up(address, memory_step);
    fill(program, file_step);
    Bytes made = write_resources(all, address);
    const uint32_t bytes = static_cast<uint32_t>(made.size()), raw = static_cast<uint32_t>(program.size());
    fill(made, file_step);
    program.insert(program.end(), made.begin(), made.end());
    std::memcpy(&program[fresh], ".rsrc\0\0\0", 8);
    set(program, fresh + 8, bytes, 4);
    set(program, fresh + 12, address, 4);
    set(program, fresh + 16, static_cast<uint32_t>(made.size()), 4);
    set(program, fresh + 20, raw, 4);
    set(program, fresh + 36, 0x40000040, 4);                   // data that is only read
    set(program, pe + 6, sections + 1, 2);
    set(program, optional + 8, get(program, optional + 8, 4) + static_cast<uint32_t>(made.size()), 4);
    set(program, optional + 56, up(address + bytes, memory_step), 4);
    set(program, optional + 64, 0, 4);                         // a checksum that only drivers need
    set(program, optional + 68, WINDOW_PROGRAM, 2);            // else a black console opens with the game
    set(program, directory + DIRECTORY_RESOURCES * 8, address, 4);
    set(program, directory + DIRECTORY_RESOURCES * 8 + 4, bytes, 4);
    set(program, directory + DIRECTORY_SIGNATURE * 8, 0, 4);   // a signature of QGE says nothing about another program
    set(program, directory + DIRECTORY_SIGNATURE * 8 + 4, 0, 4);
    return true;
}
