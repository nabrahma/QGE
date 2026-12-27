// A finished game as one program: this program again, with the files of the game behind it instead of those of the editor.
// `qge export` (src/agent/export.c) looks for mistakes first and then calls this in a process of its own, as it does for `cook`.
#define _Static_assert static_assert
extern "C" {
#include "assets/assets.h"
#include "platform/pack.h"
}
#include "cook.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace fs = std::filesystem;
using Files = std::map<std::string, Packed>;               // sorted by byte value, as the pack wants it

static const char GAME[] = "game/";                        // where the program looks for a game of its own: PACK_GAME in src/platform/pack.h
static const char ICON[] = "assets/images/qge.blob";       // the program takes its picture from here, whoever it is
enum { ICON_SIDE = 256, LARGEST = 5 };

static int fail(const std::string &file, const std::string &why) {
    std::printf("ERROR %s: %s\n", file.c_str(), why.c_str());
    return 1;
}
__attribute__((format(printf, 1, 2))) static std::string text(const char *format, ...) {
    char out[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(out, sizeof out, format, args);
    va_end(args);
    return out;
}
static std::string megabytes(size_t bytes) { return bytes < 100000 ? text("%zu kB", (bytes + 999) / 1000) : text("%.1f MB", static_cast<double>(bytes) / 1e6); }

// All files <project>/<folder><...><ending>, not those in folders below it. What starts with a dot belongs to whoever edits.
static bool take(const std::string &project, const char *folder, const char *ending, Files &files, std::string &error) {
    std::error_code none;
    const fs::path from = fs::u8path(project + "/" + folder);
    for (const fs::directory_entry &file : fs::directory_iterator(from, none)) {
        const std::string name = file.path().filename().u8string();
        const size_t n = std::strlen(ending);
        if (name[0] == '.' || name.size() <= n || name.compare(name.size() - n, n, ending) != 0 || !fs::is_regular_file(file.path(), none)) continue;
        const std::string full = GAME + std::string(folder) + name;
        if (full.size() >= PACK_NAME) { error = std::string(folder) + name + ": the name is too long"; return false; }
        if (!read_file(project + "/" + folder + name, files[full].content)) { error = std::string(folder) + name + ": cannot be read"; return false; }
    }
    return true;
}

// What the engine needs to play. The templates, the help, and the icons and half-bold letters of the editor stay behind.
static bool is_needed(const std::string &name) {
    return name.rfind("shaders/", 0) == 0 || name.rfind("assets/sounds/", 0) == 0 || name == "assets/fonts/noto-sans.blob" || name == "assets/fonts/jetbrains-mono.blob" ||
           name == ICON || name == "licences.txt";
}

static bool read_icon(const std::string &project, const std::string &name, Bytes &rgba, uint32_t &side, std::string &error) {
    Bytes file;
    uint32_t width = 0, height = 0;
    std::string why;
    if (!read_file(project + "/" + name, file)) { error = "project.qge: icon = " + name + ": there is no such file"; return false; }
    if (!read_picture(file.data(), file.size(), width, height, rgba, why)) { error = name + ": " + why; return false; }
    if (width != height || width < ICON_SIDE) {
        error = name + text(": is %u by %u pixels. The icon of a game is square and at least %d wide", width, height, ICON_SIDE);
        return false;
    }
    side = width;
    return true;
}

static int export_game(const std::string &program, const std::string &project, const std::string &target, Dress &dress, const std::string &icon, const std::string &list) {
    std::error_code none;
    std::string error;
    Bytes all, old, pack;
    Pack own, there;
    if (!read_file(program, all)) return fail("QGE", "its own program cannot be read");
    if (const char *why = pack_open(&own, all.data(), all.size())) return fail("QGE", std::string(why) + ". Get a new copy of it");
    if (!own.count) return fail("QGE", "this program has no files inside, so it cannot give them to a game");
    if (fs::exists(fs::u8path(target), none)) {            // nobody loses anything because two things have one name
        const bool file = fs::is_regular_file(fs::u8path(target), none) && read_file(target, old);
        if (!file || pack_open(&there, old.data(), old.size()) || pack_find(&there, "game/main.lua") < 0)
            return fail(dress.file, "is there already, and it is not a game that qge has exported. Choose another name with --to");
        old = Bytes();
    }

    Files files;
    for (const auto &[folder, ending] : {std::pair<const char *, const char *>{"", ".lua"}, {"things/", ".lua"}, {"scenes/", ".scene"}, {"documents/", ".doc"}, {"languages/", ".txt"},
                                         {".qge/cooked/images/", ".blob"}, {".qge/cooked/models/", ".blob"}, {".qge/cooked/sounds/", ".blob"},
                                         {".qge/cooked/", ".blob"}})      // letters.blob
        if (!take(project, folder, ending, files, error)) { std::printf("ERROR %s\n", error.c_str()); return 1; }
    if (fs::exists(fs::u8path(project + "/clips.txt"), none) && !read_file(project + "/clips.txt", files["game/clips.txt"].content)) return fail("clips.txt", "cannot be read");
    Bytes said;
    std::string about = "title = " + dress.title + "\nmaker = " + dress.maker + "\nversion = " + dress.version + "\n";
    if (read_file(project + "/project.qge", said)) {       // the game reads `images` there, and one day more. Remarks stay at home
        const char *at = reinterpret_cast<const char *>(said.data()), *const end = at + said.size();
        for (TextLine l = {}; text_line(&at, end, &l);) {
            if (!l.key || l.section) continue;
            const std::string key(l.key, l.key_bytes);
            if (key != "name" && key != "title" && key != "maker" && key != "version" && key != "icon") about += key + " = " + std::string(l.value, l.value_bytes) + "\n";
        }
    }
    files["game/project.qge"].content.assign(about.begin(), about.end());
    const size_t of_game = files.size();
    for (uint32_t i = 0; i < own.count; i++) {
        const std::string name = pack_name(&own, i);
        if (!is_needed(name)) continue;
        Bytes &content = files[name].content;
        content.resize(pack_entry(&own, i).bytes);
        if (!pack_read(&own, i, content.data())) return fail("QGE", name + " is damaged in it. Get a new copy of it");
    }
    if (icon.empty()) {
        const Bytes &blob = files[ICON].content;
        ImageBlob image;
        if (!blob_valid(blob.data(), blob.size(), BLOB_IMAGE)) return fail("QGE", "its own picture is missing");
        std::memcpy(&image, blob.data() + sizeof(BlobHeader), sizeof image);
        BlobHeader head;
        std::memcpy(&head, blob.data(), sizeof head);
        dress.side = image.width;
        dress.icon.assign(blob.begin() + head.gpu_offset, blob.begin() + head.gpu_offset + static_cast<std::ptrdiff_t>(image.width) * image.height * 4);
    } else {
        Bytes small;
        if (!read_icon(project, icon, dress.icon, dress.side, error)) { std::printf("ERROR %s\n", error.c_str()); return 1; }
        shrink(dress.icon, dress.side, ICON_SIDE, small);
        if (!image_blob(ICON_SIDE, small, files[ICON].content)) return fail(icon, "cannot be used");
    }
    if (!make_pack(files, pack, error)) { std::printf("ERROR %s\n", error.c_str()); return 1; }

    all.resize(static_cast<size_t>(own.files - all.data()));   // the program alone. First its resources, for they stand before the pack
    if (!dress_program(all, dress, error)) { std::printf("ERROR %s\n", error.c_str()); return 1; }
    all.insert(all.end(), pack.begin(), pack.end());

    size_t bytes = 0, squeezed = 0;
    std::vector<std::pair<size_t, std::string>> sizes;
    std::string lines = "# What is in the game. Bytes, bytes in the file, name\n";
    for (const auto &[name, item] : files) {
        const size_t stored = item.squeezed.empty() ? item.content.size() : item.squeezed.size();
        lines += text("%10zu %10zu ", item.content.size(), stored) + name + "\n";
        if (name.rfind(GAME, 0) != 0) continue;
        bytes += item.content.size(), squeezed += stored;
        std::string shown = name.substr(sizeof GAME - 1);
        if (shown.rfind(".qge/cooked/", 0) == 0) shown = shown.substr(12, shown.size() - 12 - 5);          // images/hall
        sizes.emplace_back(stored, shown);
    }
    std::sort(sizes.begin(), sizes.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    if (!write_file(list, lines.data(), lines.size())) return fail(".qge/export.txt", "cannot be written");
    if (const char *why = write_program(target, all, program)) return fail(dress.file, why);

    std::printf("the game: %zu files, %s, squeezed to %s. The engine takes %s\n", of_game, megabytes(bytes).c_str(), megabytes(squeezed).c_str(), megabytes(all.size() - squeezed).c_str());
    std::string largest;
    for (size_t i = 0; i < sizes.size() && i < LARGEST; i++) largest += (i ? ", " : "") + sizes[i].second + " " + megabytes(sizes[i].first);
    std::printf("the largest: %s\n", largest.c_str());
    return 0;
}

extern "C" int export_main(int argc, char **argv) {
    if (argc != 9) return fail("export", "is called by `qge export` and not by people");
    try {
        const std::string target = fs::u8path(argv[3]).generic_u8string();
        Dress dress;
        dress.title = argv[4], dress.maker = argv[5], dress.version = argv[6];
        dress.file = fs::u8path(target).filename().u8string();
        return export_game(argv[1], fs::u8path(argv[2]).generic_u8string(), target, dress, argv[7], argv[8]);
    } catch (const std::exception &what) {                 // the disk is full, a name that is no text
        return fail("export", what.what());
    }
}
