// Puts the program together: the files it needs are squeezed into a pack (src/platform/pack.h), and the pack goes behind it.
// These commands belong to the build of QGE. The program is running while the build wants to replace it, which Windows does
// not allow; but a running program can get another name, and the new one takes its place.
#define _Static_assert static_assert
extern "C" {
#include "platform/pack.h"
}
#include "cook.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <future>
#include <map>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

static int fail(const std::string &file, const char *why) {
    std::printf("ERROR %s: %s\n", file.c_str(), why);
    return 1;
}

// <name>=<file>, or <name>=<folder>*<ending> for everything below the folder with this ending. Files called test_... stay out.
static bool collect(const std::string &wish, std::map<std::string, Packed> &items) {
    const size_t equals = wish.find('='), star = wish.rfind('*');
    if (equals == std::string::npos) return false;
    const std::string name = wish.substr(0, equals);
    if (star == std::string::npos) return read_file(wish.substr(equals + 1), items[name].content);
    const std::string ending = wish.substr(star + 1);
    const fs::path folder = fs::u8path(wish.substr(equals + 1, star - equals - 1));
    std::error_code error;
    for (const fs::directory_entry &file : fs::recursive_directory_iterator(folder, error)) {
        const std::string path = file.path().lexically_relative(folder).generic_u8string(), alone = file.path().filename().u8string();
        const bool ends = path.size() >= ending.size() && path.compare(path.size() - ending.size(), ending.size(), ending) == 0;
        if (!file.is_regular_file() || !ends || alone[0] == '.' || alone.rfind("test_", 0) == 0) continue;
        if (!read_file(file.path().u8string(), items[name + "/" + path].content)) return false;
    }
    return !error;
}

bool make_pack(std::map<std::string, Packed> &items, Bytes &out, std::string &error) {
    std::vector<std::future<void>> work;
    for (auto &[name, item] : items) {
        if (item.content.size() > INT_MAX) { error = name + ": is too large"; return false; }
        work.push_back(std::async(std::launch::async, [one = &item] {
            one->squeezed.resize(one->content.size());
            one->squeezed.resize(pack_squeeze(one->content.data(), one->content.size(), one->squeezed.data()));
        }));
    }
    for (std::future<void> &one : work) one.get();
    std::vector<PackFile> files;
    for (const auto &[name, item] : items) {
        const Bytes &stored = item.squeezed.empty() ? item.content : item.squeezed;
        files.push_back({name.c_str(), stored.data(), static_cast<uint32_t>(stored.size()), static_cast<uint32_t>(item.content.size())});
    }
    out.resize(pack_room(files.data(), static_cast<uint32_t>(files.size())));
    if (!pack_build(files.data(), static_cast<uint32_t>(files.size()), out.data())) { error = "too many files, or a name is too long"; return false; }
    Pack check;
    Bytes again;
    if (const char *why = pack_open(&check, out.data(), out.size())) { error = why; return false; }
    for (uint32_t i = 0; i < check.count; i++) {
        const Bytes &content = items[pack_name(&check, i)].content;
        again.assign(content.size(), 0);
        if (!pack_read(&check, i, again.data()) || again != content) { error = std::string(pack_name(&check, i)) + ": does not come out of the pack as it went in"; return false; }
    }
    return true;
}

int pack_command(int argc, char **argv) {
    Bytes list, out;
    if (argc != 3) return fail("pack", "needs a name for the pack and a list of files");
    if (!read_file(argv[2], list)) return fail(argv[2], "cannot be read");
    std::map<std::string, Packed> items;
    std::istringstream lines(std::string(list.begin(), list.end()));
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && !collect(line, items)) return fail(line, "cannot be read");
    }
    std::string error;
    if (!make_pack(items, out, error)) return fail(argv[1], error.c_str());
    if (!write_file(argv[1], out.data(), out.size())) return fail(argv[1], "cannot be written");
    size_t bytes = 0;
    for (const auto &[name, item] : items) bytes += item.content.size();
    std::printf("packed %zu files, %zu bytes, into %zu\n", items.size(), bytes, out.size());
    return 0;
}

const char *write_program(const std::string &target, const Bytes &all, const std::string &like) {
    const std::string fresh = target + ".qge-new";
    if (!write_file(fresh, all.data(), all.size())) return "cannot be written";
    std::error_code error, ignored_too;
    fs::permissions(fs::u8path(fresh), fs::status(fs::u8path(like)).permissions(), error);

    fs::path parked;                     // a free name for a program that is running
    for (int i = 0; i < 10; i++) {
        const fs::path old_name = fs::u8path(target + ".qge-old" + std::to_string(i));
        fs::remove(old_name, error);     // it was running at an earlier build, and is not any more
        if (!fs::exists(old_name, error)) parked = old_name;
    }
    fs::rename(fs::u8path(fresh), fs::u8path(target), error);
    if (error && !parked.empty()) {
        std::error_code ignored;
        fs::rename(fs::u8path(target), parked, ignored);
        fs::rename(fs::u8path(fresh), fs::u8path(target), error);
        if (error) fs::rename(parked, fs::u8path(target), ignored);
    }
    if (error) fs::remove(fs::u8path(fresh), ignored_too);
    return error ? "cannot be replaced" : nullptr;
}

int join_command(int argc, char **argv) {
    if (argc != 4) return fail("join", "needs a program, a pack and a name for the new program");
    const std::string program = argv[1], target = argv[3];
    Bytes all, pack;
    if (!read_file(program, all)) return fail(program, "cannot be read");
    if (!read_file(argv[2], pack)) return fail(argv[2], "cannot be read");
    Pack old;
    if (const char *why = pack_open(&old, all.data(), all.size())) return fail(program, why);
    if (old.count) all.resize(static_cast<size_t>(old.files - all.data()));   // the same program with another pack
    if (pack_open(&old, pack.data(), pack.size()) || !old.count) return fail(argv[2], "is no pack that this program can read. Delete it and build again");
    all.insert(all.end(), pack.begin(), pack.end());
    const char *why = write_program(target, all, program);
    return why ? fail(target, why) : 0;
}

int unpack_command(int argc, char **argv) {
    if (argc != 3) return fail("unpack", "needs a program or a pack, and a folder");
    Bytes all, content;
    if (!read_file(argv[1], all)) return fail(argv[1], "cannot be read");
    Pack pack;
    if (const char *why = pack_open(&pack, all.data(), all.size())) return fail(argv[1], why);
    for (uint32_t i = 0; i < pack.count; i++) {
        const std::string name = pack_name(&pack, i), target = std::string(argv[2]) + "/" + name;
        content.assign(pack_entry(&pack, i).bytes, 0);
        if (!pack_read(&pack, i, content.data())) return fail(name, "is damaged");
        std::error_code error;
        fs::create_directories(fs::u8path(target).parent_path(), error);
        if (!write_file(target, content.data(), content.size())) return fail(target, "cannot be written");
    }
    std::printf("unpacked %u files\n", pack.count);
    return 0;
}
