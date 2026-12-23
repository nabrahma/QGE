// cook <source folder> <output folder> [<game folder>]: turns fonts/*.ttf, images/*.png and sounds/*.wav into blobs and
// copies the game's *.lua files as they are, so the output folder and the program are all a player needs.
// The output depends on the source files alone: names are sorted, and no time or path is stored.
#define _Static_assert static_assert   // the engine's headers are C
extern "C" {
#include "assets/assets.h"
}
#include "cook.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <system_error>

namespace fs = std::filesystem;

struct Kind {
    const char *folder, *ending;
    BlobType type;
    uint32_t version;   // raise it when the cooker's output changes, so that everything of this kind is cooked again
    bool (*cook)(const Bytes &source, Cooked &out, std::string &error);
};
static const Kind KINDS[] = {
    {"fonts", ".ttf", BLOB_FONT, 2, cook_font},
    {"images", ".png", BLOB_IMAGE, 1, cook_image},
    {"sounds", ".wav", BLOB_SOUND, 1, cook_sound},
};
static const char LIST[] = "cooked.txt";   // one line per blob: key, hash of the blob, name

struct Entry { uint64_t key, hash; };
static uint64_t hash_of(const Bytes &data) { return hash_bytes(HASH_START, data.data(), data.size()); }

static bool read_file(const fs::path &path, Bytes &out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return !file.bad();
}

// The game may be running and watching, so a file is complete from the moment it has its name.
static bool write_file(const fs::path &path, const void *data, size_t bytes) {
    fs::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(static_cast<const char *>(data), static_cast<std::streamsize>(bytes));
        if (!file.flush()) return false;
    }
    std::error_code error;
    fs::rename(temporary, path, error);
    return !error;
}

static uint64_t key_of(const Kind &kind, const Bytes &source) {
    const uint32_t head[] = {BLOB_VERSION, kind.version, static_cast<uint32_t>(kind.type)};
    return hash_bytes(hash_bytes(HASH_START, head, sizeof head), source.data(), source.size());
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
    if (!blob_valid(blob.data(), blob.size(), kind.type)) { error = "gave a blob that the engine would refuse"; return false; }
    return true;
}

static std::map<std::string, Entry> read_list(const fs::path &path) {
    std::map<std::string, Entry> list;
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        unsigned long long key, hash;
        char name[256];
        if (std::sscanf(line.c_str(), "%16llx %16llx %255[^\n]", &key, &hash, name) == 3) list[name] = {key, hash};
    }
    return list;
}

// Returns how many files the game has, or -1. Only files that differ are written, and files the game no longer has are removed.
static int copy_scripts(const fs::path &game, const fs::path &folder) {
    std::error_code error;
    if (!fs::is_directory(game, error)) return -1;
    fs::create_directories(folder, error);
    std::vector<fs::path> names;
    for (const fs::directory_entry &file : fs::directory_iterator(game, error))
        if (file.is_regular_file() && file.path().extension() == ".lua") names.push_back(file.path().filename());
    std::vector<fs::path> stale;
    for (const fs::directory_entry &file : fs::directory_iterator(folder, error))
        if (std::find(names.begin(), names.end(), file.path().filename()) == names.end()) stale.push_back(file.path());
    for (const fs::path &path : stale) fs::remove(path, error);
    for (const fs::path &name : names) {
        Bytes wanted, there;
        if (!read_file(game / name, wanted)) return -1;
        if (read_file(folder / name, there) && there == wanted) continue;
        if (!write_file(folder / name, wanted.data(), wanted.size())) return -1;
    }
    return static_cast<int>(names.size());
}

static int fail(const std::string &what) {
    std::printf("cook: %s\n", what.c_str());
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 3 && argc != 4) {
        std::printf("usage: cook <source folder> <output folder> [<game folder>]\n");
        return 2;
    }
    const fs::path source = argv[1], output = argv[2];
    std::error_code error;
    if (!fs::is_directory(source, error)) return fail("there is no folder " + source.string());
    const std::map<std::string, Entry> before = read_list(output / LIST);
    std::map<std::string, Entry> now;   // sorted by name
    int cooked = 0, reused = 0, removed = 0, failed = 0;

    for (const Kind &kind : KINDS) {
        std::vector<std::string> names;
        for (const fs::directory_entry &file : fs::directory_iterator(source / kind.folder, error)) {
            const std::string ending = file.path().extension().string();
            if (!file.is_regular_file() || ending == ".txt" || ending == ".md") continue;   // licences and notes
            if (ending == kind.ending) names.push_back(file.path().stem().string());
            else std::printf("  ignored %s/%s: only %s files belong here\n", kind.folder, file.path().filename().string().c_str(), kind.ending);
        }
        std::sort(names.begin(), names.end());
        const fs::path folder = output / kind.folder;
        if (!names.empty() && !fs::is_directory(folder) && !fs::create_directories(folder, error)) return fail("cannot create " + folder.string());

        for (const std::string &name : names) {
            const std::string full = std::string(kind.folder) + "/" + name;
            const fs::path target = folder / (name + ".blob");
            Bytes bytes, blob;
            std::string why;
            if (!read_file(source / kind.folder / (name + kind.ending), bytes)) why = "cannot be read";
            const uint64_t key = key_of(kind, bytes);
            const auto old = before.find(full);
            if (why.empty() && old != before.end() && old->second.key == key && read_file(target, blob) && hash_of(blob) == old->second.hash) {
                now[full] = old->second;
                reused++;
                continue;
            }
            Cooked parts;
            if (why.empty() && kind.cook(bytes, parts, why) && make_blob(kind, parts, blob, why) && !write_file(target, blob.data(), blob.size())) why = "the blob cannot be written";
            if (!why.empty()) {   // an older blob stays, the game can go on with it
                std::printf("  FAILED %s%s: %s\n", full.c_str(), kind.ending, why.c_str());
                failed++;
                continue;
            }
            std::printf("  cooked %s, %zu bytes\n", full.c_str(), blob.size());
            now[full] = {key, hash_of(blob)};
            cooked++;
        }

        std::vector<fs::path> stale;
        for (const fs::directory_entry &file : fs::directory_iterator(folder, error)) {
            const std::string ending = file.path().extension().string();
            if (ending == ".tmp" || (ending == ".blob" && !std::binary_search(names.begin(), names.end(), file.path().stem().string()))) stale.push_back(file.path());
        }
        for (const fs::path &path : stale) removed += fs::remove(path, error);
    }

    std::string list;
    for (const auto &[name, entry] : now) {
        char line[320];
        std::snprintf(line, sizeof line, "%016llx %016llx %s\n", static_cast<unsigned long long>(entry.key), static_cast<unsigned long long>(entry.hash), name.c_str());
        list += line;
    }
    fs::create_directories(output, error);
    Bytes same;
    if ((!read_file(output / LIST, same) || std::string(same.begin(), same.end()) != list) && !write_file(output / LIST, list.data(), list.size())) return fail("cannot write the list of blobs");
    if (argc == 4) {
        const int scripts = copy_scripts(argv[3], output / "game");
        if (scripts < 0) return fail(std::string("cannot copy the scripts in ") + argv[3]);
        std::printf("  %d scripts\n", scripts);
    }
    std::printf("cooked %d, reused %d, removed %d%s\n", cooked, reused, removed, failed ? (", FAILED " + std::to_string(failed)).c_str() : "");
    return failed ? 1 : 0;
}
