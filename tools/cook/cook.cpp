// cook <from> <to>: turns the files in <from>/images, models, sounds and fonts into blobs in <to>.
// The output depends on the source files alone: names are sorted, and no time or path is stored.
// It prints one line for each thing it did. A file that cannot be used gives "ERROR <file>: <reason>" and never stops the others.
#define _Static_assert static_assert   // the engine's headers are C
extern "C" {
#include "assets/assets.h"
}
#include "cook.h"
#include "font.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>

namespace fs = std::filesystem;

struct Kind {
    const char *folder;
    std::vector<std::string> endings;
    BlobType type;
    uint32_t version;   // raise it when the cooker's output changes, so that everything of this kind is cooked again
    bool (*cook)(const Source &source, Cooked &out, std::string &error);
    const char *hint;   // for a file that does not belong here
};
static const Kind KINDS[] = {
    {"fonts", {".ttf"}, BLOB_FONT, 4, cook_font, "only .ttf files are used here"},
    {"images", {".png", ".jpg", ".jpeg"}, BLOB_IMAGE, 3, cook_image, "only .png and .jpg files are used here"},
    {"models", {".glb"}, BLOB_MODEL, 4, cook_model, "only .glb files are used here. Blender: File > Export > glTF 2.0"},
    {"sounds", {".wav", ".ogg"}, BLOB_SOUND, 2, cook_sound, "only .wav and .ogg files are used here"},
};
static const char LIST[] = "cooked.txt";   // one line per blob: key, hash of the blob, name

// Whoever started this reads along, so nothing waits in a buffer.
__attribute__((format(printf, 1, 2))) static void say(const char *format, ...) {
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::printf("\n");
    std::fflush(stdout);
}

// ---- files ----
static std::string text_of(const fs::path &path) { return path.generic_u8string(); }

bool read_file(const std::string &path, Bytes &out) {
    std::ifstream file(fs::u8path(path), std::ios::binary | std::ios::ate);
    const std::streamoff bytes = file ? static_cast<std::streamoff>(file.tellg()) : -1;
    if (bytes < 0) return false;
    out.resize(static_cast<size_t>(bytes));
    file.seekg(0);
    return bytes == 0 || file.read(reinterpret_cast<char *>(out.data()), bytes).good();
}

bool write_file(const std::string &path, const void *data, size_t bytes) {
    const fs::path target = fs::u8path(path), temporary = fs::u8path(path + ".tmp");
    bool whole = false;
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(static_cast<const char *>(data), static_cast<std::streamsize>(bytes));
        whole = static_cast<bool>(file.flush());
    }
    std::error_code error;
    if (!whole) {                                // the disk is full, and half a file would keep it so
        fs::remove(temporary, error);
        return false;
    }
    for (int tries = 0; tries < 20; tries++) {   // a virus scanner may hold a new file for a moment
        fs::rename(temporary, target, error);
        if (!error) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    fs::remove(temporary, error);
    return false;
}

// ---- the list of what was cooked ----
struct Entry { uint64_t key, hash; };
static uint64_t hash_of(const Bytes &data) { return hash_bytes(HASH_START, data.data(), data.size()); }

static uint64_t key_of(const Kind &kind, const Source &source) {
    const uint32_t head[] = {BLOB_VERSION, kind.version, static_cast<uint32_t>(kind.type), source.columns, source.rows};
    return hash_bytes(hash_bytes(HASH_START, head, sizeof head), source.bytes.data(), source.bytes.size());
}

static std::map<std::string, Entry> read_list(const std::string &path) {
    std::map<std::string, Entry> list;
    std::ifstream file(fs::u8path(path));
    std::string line;
    while (std::getline(file, line)) {
        unsigned long long key, hash;
        int name = 0;
        if (std::sscanf(line.c_str(), "%16llx %16llx %n", &key, &hash, &name) == 2 && name) list[line.substr(static_cast<size_t>(name))] = {key, hash};
    }
    return list;
}

static bool make_blob(const Kind &kind, const Cooked &parts, Bytes &blob, std::string &error) {
    size_t gpu_offset = (sizeof(BlobHeader) + parts.cpu.size() + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN;
    size_t total = gpu_offset + parts.gpu.size();
    if (total > INT32_MAX) { error = "is too large"; return false; }
    blob.assign(total, 0);
    std::copy(parts.cpu.begin(), parts.cpu.end(), blob.begin() + sizeof(BlobHeader));
    std::copy(parts.gpu.begin(), parts.gpu.end(), blob.begin() + static_cast<std::ptrdiff_t>(gpu_offset));
    BlobHeader head = {};
    head.magic = BLOB_MAGIC;
    head.type = static_cast<uint32_t>(kind.type);
    head.version = BLOB_VERSION;
    head.total_size = static_cast<uint32_t>(total);
    head.cpu_size = static_cast<uint32_t>(parts.cpu.size());
    head.gpu_offset = static_cast<uint32_t>(gpu_offset);
    head.gpu_size = static_cast<uint32_t>(parts.gpu.size());
    head.content_hash = hash_bytes(HASH_START, blob.data() + sizeof head, total - sizeof head);
    std::memcpy(blob.data(), &head, sizeof head);
    if (!blob_valid(blob.data(), blob.size(), kind.type)) { error = "gave a blob that the engine would refuse. This is a mistake in QGE"; return false; }
    return true;
}

bool image_blob(uint32_t side, const Bytes &rgba, Bytes &blob) {
    const ImageBlob image = {side, side, 1, 1, 0};
    Cooked parts;
    std::string error;
    parts.cpu.resize(sizeof image);
    std::memcpy(parts.cpu.data(), &image, sizeof image);
    parts.gpu = rgba;
    return make_blob(KINDS[1], parts, blob, error);
}

// ---- one folder ----
struct Found { std::string file, name, ending; uint32_t columns = 1, rows = 1; };   // file: as it is called on the disk

// hero@8x4 is a sheet of 8 by 4 pictures and is called hero.
static void take_sheet(Found &found) {
    const size_t at = found.name.rfind('@');
    unsigned columns = 0, rows = 0;
    int used = 0;
    if (at == std::string::npos || at == 0 || std::sscanf(found.name.c_str() + at, "@%3ux%3u%n", &columns, &rows, &used) != 2) return;
    if (at + static_cast<size_t>(used) != found.name.size() || !columns || !rows) return;
    found.columns = columns;
    found.rows = rows;
    found.name.resize(at);
}

// Windows and macOS take Hero and hero for the same file, so they are the same name here too, and on every system. The rules are
// ours, for Latin, Greek and Cyrillic letters, because each system has its own.
static std::string without_case(const std::string &name) {
    std::string out;
    for (size_t i = 0; i < name.size(); i++) {
        const uint8_t a = static_cast<uint8_t>(name[i]), b = i + 1 < name.size() ? static_cast<uint8_t>(name[i + 1]) : 0;
        if (a < 0xC3 || a > 0xD4 || (b & 0xC0) != 0x80) { out += a >= 'A' && a <= 'Z' ? static_cast<char>(a + 32) : name[i]; continue; }
        uint32_t c = (a & 0x1Fu) << 6 | (b & 0x3Fu);     // a letter of two bytes
        const bool odd = c % 2;
        if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) c += 32;
        else if (c >= 0x400 && c <= 0x40F) c += 80;
        else if (c == 0x178) c = 0xFF;
        else if (c == 0x386) c = 0x3AC;
        else if (c >= 0x388 && c <= 0x38A) c += 37;
        else if (c == 0x38C) c = 0x3CC;
        else if (c == 0x38E || c == 0x38F) c += 63;
        else if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) c += odd;
        else if ((c >= 0x100 && c <= 0x177 && c != 0x130 && c != 0x138) || (c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F)) c += !odd;
        out += static_cast<char>(0xC0 | c >> 6);
        out += static_cast<char>(0x80 | (c & 0x3F));
        i++;
    }
    return out;
}

static bool worth_a_word(const std::string &file, const std::string &ending) {   // licences, notes and what systems leave behind are not
    return file[0] != '.' && ending != ".txt" && ending != ".md" && file != "Thumbs.db" && file != "desktop.ini" && ending != ".tmp";
}

static std::vector<Found> look_into(const Kind &kind, const fs::path &folder, int &failed) {
    std::vector<Found> all;
    std::error_code error;
    std::vector<fs::path> paths;
    for (const fs::directory_entry &file : fs::directory_iterator(folder, error)) paths.push_back(file.path());
    std::sort(paths.begin(), paths.end(), [](const fs::path &a, const fs::path &b) { return text_of(a.filename()) < text_of(b.filename()); });
    for (const fs::path &path : paths) {
        Found found;
        found.file = text_of(path.filename());
        found.name = text_of(path.stem());
        found.ending = text_of(path.extension());
        for (char &c : found.ending) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        if (!worth_a_word(found.file, found.ending)) continue;
        if (fs::is_directory(path, error)) {
            say("WARNING %s/%s/: files in folders of their own are not used", kind.folder, found.file.c_str());
            continue;
        }
        if (std::find(kind.endings.begin(), kind.endings.end(), found.ending) == kind.endings.end()) {
            say("WARNING %s/%s: is not used, %s", kind.folder, found.file.c_str(), kind.hint);
            continue;
        }
        if (kind.type == BLOB_IMAGE) take_sheet(found);
        const size_t mark = found.name.rfind('@');
        const bool cut = found.name != text_of(path.stem()), tried = mark != std::string::npos && mark > 0 && mark + 1 < found.name.size() && found.name[mark + 1] >= '0' && found.name[mark + 1] <= '9';
        if (kind.type == BLOB_IMAGE && !cut && tried)      // hero@2x, or a large X
            say("WARNING %s/%s: is called \"%s\" in the game, for \"%s\" is no grid. A sheet of 4 pictures beside each other in 2 rows is %s@4x2%s", kind.folder, found.file.c_str(), found.name.c_str(),
                found.name.c_str() + mark, found.name.substr(0, mark).c_str(), found.ending.c_str());
        const auto same = std::find_if(all.begin(), all.end(), [&](const Found &other) { return without_case(other.name) == without_case(found.name); });
        if (same != all.end()) {
            say("ERROR %s/%s: has the same name as %s, only that one is used", kind.folder, found.file.c_str(), same->file.c_str());
            failed++;
            continue;
        }
        all.push_back(found);
    }
    std::sort(all.begin(), all.end(), [](const Found &a, const Found &b) { return a.name < b.name; });
    return all;
}

struct Done { std::string why; std::vector<std::string> warnings; Entry entry = {0, 0}; size_t bytes = 0; bool reused = false; };

static void cook_one(const Kind &kind, const Found &found, const std::string &from, const std::string &to, const std::map<std::string, Entry> &before, Done &done) {
    const std::string target = to + "/" + found.name + ".blob";
    try {
        Source source;
        source.ending = found.ending;
        source.columns = found.columns;
        source.rows = found.rows;
        Bytes blob;
        if (!read_file(from + "/" + found.file, source.bytes)) { done.why = "cannot be read"; return; }
        done.entry.key = key_of(kind, source);
        const auto old = before.find(std::string(kind.folder) + "/" + found.name);
        if (old != before.end() && old->second.key == done.entry.key && read_file(target, blob) && hash_of(blob) == old->second.hash) {
            done.entry = old->second;
            done.reused = true;
            return;
        }
        Cooked parts;
        if (kind.cook(source, parts, done.why) && make_blob(kind, parts, blob, done.why) && !write_file(target, blob.data(), blob.size())) done.why = "the blob cannot be written";
        if (done.why.empty()) done.entry.hash = hash_of(blob), done.bytes = blob.size(), done.warnings = parts.warnings;
    } catch (const std::exception &) {   // a damaged file may ask for more memory than there is
        done.why = "is damaged, or too large";
    }
}

// Every file is by itself, so as many are cooked at once as the computer has cores. What is said about them comes in the order of
// their names all the same, as soon as it is known, and the blobs are the same with one core. Eight at most, for each holds a picture.
static void side_by_side(size_t count, const std::function<void(size_t)> &work, const std::function<void(size_t)> &tell) {
    std::atomic<size_t> next{0};
    std::mutex lock;
    std::condition_variable news;
    std::vector<char> ready(count, 0);
    const auto run = [&] {
        for (size_t i; (i = next.fetch_add(1)) < count;) {
            work(i);
            { const std::lock_guard<std::mutex> hold(lock); ready[i] = 1; }
            news.notify_one();
        }
    };
    std::vector<std::thread> workers;
    const size_t most = std::min<size_t>({count, std::max(std::thread::hardware_concurrency(), 1u), 8});
    try {
        while (workers.size() < most) workers.emplace_back(run);
    } catch (const std::system_error &) {   // fewer, then. With none at all it is done here
    }
    if (workers.empty()) run();
    for (size_t i = 0; i < count; i++) {
        { std::unique_lock<std::mutex> hold(lock); news.wait(hold, [&] { return ready[i] != 0; }); }
        tell(i);
    }
    for (std::thread &one : workers) one.join();
}

// The letters of the game that these assets belong to. Its name in the list and among the files is `letters`.
static void cook_game_letters(const std::string &project, const std::string &to, const std::map<std::string, Entry> &before, std::map<std::string, Entry> &now, int numbers[4]) {
    const std::string target = to + "/letters.blob";
    std::error_code error;
    GameLetters letters;
    std::string why;
    if (!find_letters(project, letters)) {
        if (fs::remove(fs::u8path(target), error)) numbers[2]++, say("removed letters, the game has no Chinese or Japanese any more");
        return;
    }
    const auto old = before.find("letters");
    Bytes blob;
    if (old != before.end() && old->second.key == letters.key && read_file(target, blob) && hash_of(blob) == old->second.hash) {
        now["letters"] = old->second;
        numbers[1]++;
        return;
    }
    Cooked parts;
    if (make_letters(letters, parts, why) && make_blob(KINDS[0], parts, blob, why) && !write_file(target, blob.data(), blob.size())) why = "the blob cannot be written";
    if (!why.empty()) {
        say("ERROR letters: %s", why.c_str());
        numbers[3]++;
        return;
    }
    now["letters"] = {letters.key, hash_of(blob)};
    for (const std::string &warning : parts.warnings) say("WARNING letters: %s", warning.c_str());
    say("cooked letters, %zu bytes", blob.size());
    numbers[0]++;
}

bool cook_plain = false;

static int cook_folders(const std::string &from, const std::string &to) {
    std::error_code error;
    std::string above = from;
    while (above.size() > 1 && above.back() == '/') above.pop_back();
    const std::string parent = text_of(fs::u8path(above).parent_path()), project = parent.empty() ? "." : parent;
    const bool game = !cook_plain && fs::is_regular_file(fs::u8path(project + "/main.lua"), error);     // QGE's own assets belong to none
    if (!fs::is_directory(fs::u8path(from), error) && !game) { say("ERROR %s: there is no such folder", from.c_str()); return 1; }
    fs::create_directories(fs::u8path(to), error);
    const std::map<std::string, Entry> before = read_list(to + "/" + LIST);
    std::map<std::string, Entry> now;   // sorted by name
    int sums[4] = {0}, &cooked = sums[0], &reused = sums[1], &removed = sums[2], &failed = sums[3];

    for (const Kind &kind : KINDS) {
        if (cook_plain && std::strcmp(kind.folder, "models") != 0) continue;
        const std::string source_folder = from + "/" + kind.folder, folder = to + "/" + kind.folder;
        const std::vector<Found> all = look_into(kind, fs::u8path(source_folder), failed);
        if (!all.empty() && !fs::is_directory(fs::u8path(folder), error) && !fs::create_directories(fs::u8path(folder), error)) {
            say("ERROR %s: the folder cannot be made", folder.c_str());
            return 1;
        }

        std::vector<Done> done(all.size());
        side_by_side(all.size(), [&](size_t i) { cook_one(kind, all[i], source_folder, folder, before, done[i]); }, [&](size_t i) {
            const Done &one = done[i];
            const char *file = all[i].file.c_str();
            const std::string full = std::string(kind.folder) + "/" + all[i].name;
            if (!one.why.empty()) {   // an older blob stays, the game can go on with it
                say("ERROR %s/%s: %s", kind.folder, file, one.why.c_str());
                failed++;
                return;
            }
            now[full] = one.entry;
            if (one.reused) { reused++; return; }
            for (const std::string &warning : one.warnings) say("WARNING %s/%s: %s", kind.folder, file, warning.c_str());
            say("cooked %s, %zu bytes", full.c_str(), one.bytes);
            cooked++;
        });

        std::vector<fs::path> stale;
        for (const fs::directory_entry &file : fs::directory_iterator(fs::u8path(folder), error)) {
            const std::string ending = text_of(file.path().extension()), name = text_of(file.path().stem());
            const bool wanted = std::any_of(all.begin(), all.end(), [&](const Found &found) { return found.name == name; });
            if (ending == ".tmp" || (ending == ".blob" && !wanted)) stale.push_back(file.path());
        }
        for (const fs::path &path : stale) removed += fs::remove(path, error);
    }

    if (game) cook_game_letters(project, to, before, now, sums);

    std::string list;
    for (const auto &[name, entry] : now) {
        char numbers[40];
        std::snprintf(numbers, sizeof numbers, "%016llx %016llx ", static_cast<unsigned long long>(entry.key), static_cast<unsigned long long>(entry.hash));
        list += numbers + name + "\n";
    }
    Bytes same;
    if ((!read_file(to + "/" + LIST, same) || std::string(same.begin(), same.end()) != list) && !write_file(to + "/" + LIST, list.data(), list.size())) {
        say("ERROR %s/%s: cannot be written", to.c_str(), LIST);
        return 1;
    }
    say("cooked %d, reused %d, removed %d%s", cooked, reused, removed, failed ? (", FAILED " + std::to_string(failed)).c_str() : "");
    return failed ? 1 : 0;
}

extern "C" int cook_main(int argc, char **argv) {
    cook_plain = argc == 4 && std::strcmp(argv[3], "plain") == 0;
    if (argc != 3 && !cook_plain) {
        say("usage: cook <from> <to> [plain]\n       turns the files in <from>/images, models, sounds and fonts into what the engine reads, in <to>.\n"
            "       beside a main.lua it also makes the Chinese and Japanese letters of that game. plain: only the models, with pictures that anybody can read");
        return 2;
    }
    try {
        return cook_folders(text_of(fs::u8path(argv[1])), text_of(fs::u8path(argv[2])));
    } catch (const std::exception &what) {   // the disk is full, a name that is no text
        say("ERROR %s: %s", argv[1], what.what());
        return 1;
    }
}
