// .glb to src/assets/model_blob.h: everything that stands in the scene of the file becomes one model with one skeleton.
//
// - A mesh without a skeleton is written where it stands. One that hangs on a bone, or on anything that moves, follows it:
//   whatever moves is a joint, also a door or a wheel that was animated without a skeleton.
// - What stands still between two joints is added to the lower one, so it costs no joint.
// - A joint has a place, a turn and one scale, which is 1 at rest. How large, stretched or mirrored its node is at rest is
//   its shape. The shape lies in the inverse bind matrices and moves with the joint. See "what a joint can hold".
// - Animations are sampled 30 times a second. All sums are + - * / and square roots, so every system gives the same bytes.
//
// cgltf reads the file. It checks sizes with sums that can run over, so check_ranges looks at them first.
#define _Static_assert static_assert
extern "C" {
#include "assets/model_blob.h"
#include "base/base.h"
}
#include "cook.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
#pragma GCC diagnostic pop

namespace {

struct Refused { std::string why; };
[[noreturn]] void refuse(const std::string &why) { throw Refused{why}; }
std::string number(size_t n) { return std::to_string(n); }

// A name as it stands in the text of the file: \u00e4 becomes a letter. What is no letter becomes a space or a question mark.
std::string plain(const char *s) {
    std::string out;
    auto hex4 = [](const char *at) {                       // -1: these are not four hexadecimal digits
        int32_t v = 0;
        for (int i = 0; i < 4; i++) {
            const char c = at[i], low = static_cast<char>(c | 32);
            if (!((c >= '0' && c <= '9') || (low >= 'a' && low <= 'f'))) return -1;
            v = v * 16 + (c <= '9' ? c - '0' : low - 'a' + 10);
        }
        return v;
    };
    while (*s) {
        uint32_t letter = static_cast<uint8_t>(*s++);
        if (letter == '\\' && *s) {
            const char kind = *s++;
            const int32_t first = kind == 'u' ? hex4(s) : -1;
            letter = kind == 'u' ? '?' : kind == '"' || kind == '\\' || kind == '/' ? static_cast<uint32_t>(kind) : ' ';   // \n and its like
            if (first >= 0) {
                s += 4;
                const int32_t second = first >= 0xD800 && first < 0xDC00 && s[0] == '\\' && s[1] == 'u' ? hex4(s + 2) : -1;
                const bool pair = second >= 0xDC00 && second < 0xE000;   // letters that need more than four digits
                if (pair) s += 6;
                letter = pair ? 0x10000 + (static_cast<uint32_t>(first - 0xD800) << 10) + static_cast<uint32_t>(second - 0xDC00)
                       : first >= 0xD800 && first < 0xE000 ? '?' : static_cast<uint32_t>(first);
            }
        } else if (letter >= 0x80) {                       // letters of two to four bytes, if they are whole
            const int more = letter >= 0xF0 && letter < 0xF5 ? 3 : letter >= 0xE0 && letter < 0xF0 ? 2 : letter >= 0xC2 && letter < 0xE0 ? 1 : 0;
            uint32_t value = more ? letter & (0x3Fu >> more) : 0;
            int n = 0;
            while (n < more && (s[n] & 0xC0) == 0x80) value = value << 6 | (s[n++] & 0x3Fu);
            const uint32_t least[] = {0, 0x80, 0x800, 0x10000};
            const bool whole = more && n == more && value >= least[more] && value < 0x110000 && !(value >= 0xD800 && value < 0xE000);
            letter = whole ? value : '?';
            if (whole) s += more;
        }
        if (letter < 32 || letter == 127) letter = ' ';
        if (letter < 0x80) out += static_cast<char>(letter);
        else {
            const int more = letter < 0x800 ? 1 : letter < 0x10000 ? 2 : 3;
            out += static_cast<char>((0xF0u << (3 - more) & 0xF0) | letter >> (6 * more));
            for (int i = more; i-- > 0;) out += static_cast<char>(0x80 | (letter >> (6 * i) & 0x3F));
        }
    }
    return out;
}
std::string called(const char *name, const char *what, size_t index) { return name && *name ? plain(name) : std::string(what) + " " + number(index + 1); }

// ---- places in space ----
struct V3 { double x, y, z; };
struct Quat { double x, y, z, w; };
struct Place { V3 at{0, 0, 0}; Quat turn{0, 0, 0, 1}; V3 scale{1, 1, 1}; };   // scaled first, then turned, then moved
struct Matrix { double m[3][4]; };                                          // the last row would be 0 0 0 1
const Matrix SAME = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};

V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 unit(V3 a, V3 otherwise) {
    const double n = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return n > 1e-30 ? a * (1 / n) : otherwise;
}
Quat operator*(Quat q, double k) { return {q.x * k, q.y * k, q.z * k, q.w * k}; }
Quat operator+(Quat a, Quat b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
double dot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
Quat unit(Quat q) {
    const double n = std::sqrt(dot(q, q));
    return n > 1e-30 ? q * (1 / n) : Quat{0, 0, 0, 1};
}

Matrix matrix_of(const Place &p) {
    const Quat q = p.turn;
    const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z, xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z, wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    return {{{(1 - 2 * (yy + zz)) * p.scale.x, 2 * (xy - wz) * p.scale.y, 2 * (xz + wy) * p.scale.z, p.at.x},
             {2 * (xy + wz) * p.scale.x, (1 - 2 * (xx + zz)) * p.scale.y, 2 * (yz - wx) * p.scale.z, p.at.y},
             {2 * (xz - wy) * p.scale.x, 2 * (yz + wx) * p.scale.y, (1 - 2 * (xx + yy)) * p.scale.z, p.at.z}}};
}
Matrix operator*(const Matrix &a, const Matrix &b) {
    Matrix out;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] + a.m[r][2] * b.m[2][c] + (c == 3 ? a.m[r][3] : 0);
    return out;
}
V3 operator*(const Matrix &a, V3 p) {
    return {a.m[0][0] * p.x + a.m[0][1] * p.y + a.m[0][2] * p.z + a.m[0][3], a.m[1][0] * p.x + a.m[1][1] * p.y + a.m[1][2] * p.z + a.m[1][3],
            a.m[2][0] * p.x + a.m[2][1] * p.y + a.m[2][2] * p.z + a.m[2][3]};
}
V3 column(const Matrix &a, int c) { return {a.m[0][c], a.m[1][c], a.m[2][c]}; }
// The three columns turn a normal the way the matrix turns a surface; their length and sign do not matter. *side < 0: mirrored.
Matrix for_normals(const Matrix &a, double *side) {
    const V3 x = column(a, 0), y = column(a, 1), z = column(a, 2), u = cross(y, z), v = cross(z, x), w = cross(x, y);
    *side = x.x * u.x + x.y * u.y + x.z * u.z;
    const double s = *side < 0 ? -1 : 1;
    return {{{u.x * s, v.x * s, w.x * s, 0}, {u.y * s, v.y * s, w.y * s, 0}, {u.z * s, v.z * s, w.z * s, 0}}};
}
bool invert(const Matrix &a, Matrix &out) {            // false: a makes everything flat
    double side, largest = 0;
    const Matrix n = for_normals(a, &side);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) largest = std::max(largest, std::fabs(a.m[r][c]));
    if (!(std::fabs(side) > 1e-15 * largest * largest * largest)) return false;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) out.m[r][c] = n.m[c][r] / std::fabs(side);
    const V3 back = {a.m[0][3], a.m[1][3], a.m[2][3]};
    for (int r = 0; r < 3; r++) out.m[r][3] = -(out.m[r][0] * back.x + out.m[r][1] * back.y + out.m[r][2] * back.z);
    return true;
}
Quat quat_of(V3 x, V3 y, V3 z) {                       // the columns of a turn
    // The largest of the four parts first, or it would be divided by something close to 0.
    const double trace = x.x + y.y + z.z;
    if (trace > 0) return unit(Quat{y.z - z.y, z.x - x.z, x.y - y.x, 1 + trace});
    if (x.x > y.y && x.x > z.z) return unit(Quat{1 + x.x - y.y - z.z, y.x + x.y, z.x + x.z, y.z - z.y});
    if (y.y > z.z) return unit(Quat{y.x + x.y, 1 + y.y - x.x - z.z, z.y + y.z, z.x - x.z});
    return unit(Quat{z.x + x.z, z.y + y.z, 1 + z.z - x.x - y.y, x.y - y.x});
}
Place place_of(const Matrix &a) {                      // for a matrix that was made from one
    Place p;
    V3 x = column(a, 0), y = column(a, 1), z = column(a, 2);
    double side;
    for_normals(a, &side);
    p.at = column(a, 3);
    p.scale = {std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z), std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z), std::sqrt(z.x * z.x + z.y * z.y + z.z * z.z)};
    if (side < 0) p.scale.x = -p.scale.x;
    x = p.scale.x ? x * (1 / p.scale.x) : V3{1, 0, 0}, y = unit(y, {0, 1, 0}), z = unit(z, {0, 0, 1});
    p.turn = quat_of(x, y, z);
    return p;
}
Matrix turned(Quat q) { return matrix_of({{0, 0, 0}, q, {1, 1, 1}}); }
Matrix scaled(V3 s) { return {{{s.x, 0, 0, 0}, {0, s.y, 0, 0}, {0, 0, s.z, 0}}}; }
Quat turn_in(const Matrix &a) {                        // a turn that keeps where x points and the plane of x and y. Any other would do, too
    const V3 x = unit(column(a, 0), {1, 0, 0}), n = cross(x, column(a, 1)), aside = std::fabs(x.x) < 0.6 ? V3{1, 0, 0} : V3{0, 1, 0};
    const V3 z = unit(n, unit(cross(x, aside), {0, 0, 1}));
    return quat_of(x, cross(z, x), z);
}
Quat nearest_turn(Matrix a, double *off) {             // *off: by how much the largest number is wrong
    const Matrix wish = a;
    for (int i = 0; i < 30; i++) {                     // the middle between a and its inverse, turned over, comes closer each time
        double side, moved = 0;
        const Matrix n = for_normals(a, &side);
        if (!(std::fabs(side) > 1e-30)) break;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) {
                const double next = (a.m[r][c] + n.m[r][c] / std::fabs(side)) / 2;
                moved = std::max(moved, std::fabs(next - a.m[r][c]));
                a.m[r][c] = next;
            }
        if (moved < 1e-14) break;
    }
    const Quat q = quat_of(column(a, 0), column(a, 1), column(a, 2));
    const Matrix got = turned(q);
    *off = 0;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) *off = std::max(*off, std::fabs(got.m[r][c] - wish.m[r][c]));
    return q;
}
double largest_of(V3 s) { return std::max({std::fabs(s.x), std::fabs(s.y), std::fabs(s.z)}); }
double smallest_of(V3 s) { return std::min({std::fabs(s.x), std::fabs(s.y), std::fabs(s.z)}); }
V3 firm(V3 s) {                                        // what is flat gets a millionth of its size, so that one can divide by it
    const double least = largest_of(s) * 1e-6;
    for (double *v : {&s.x, &s.y, &s.z}) if (std::fabs(*v) < least) *v = least;
    return s;
}

// ---- reading the file ----
struct Free { void operator()(cgltf_data *data) const { cgltf_free(data); } };
using File = std::unique_ptr<cgltf_data, Free>;

void check_ranges(const cgltf_data &data) {
    const size_t MOST = size_t(1) << 31;               // far more than fits in a model, and sums of a few cannot run over
    const char *const bad = "is damaged: something lies outside of the file";
    for (size_t i = 0; i < data.buffer_views_count; i++) {
        const cgltf_buffer_view &v = data.buffer_views[i];
        if (!v.buffer || !v.buffer->data || v.buffer->size > MOST || v.offset > v.buffer->size || v.size > v.buffer->size - v.offset || v.stride > 65536) refuse(bad);
    }
    for (size_t i = 0; i < data.accessors_count; i++) {
        const cgltf_accessor &a = data.accessors[i];
        if (a.count == 0 || a.count > (1 << 26) || a.offset > MOST || a.stride > 65536) refuse(bad);
        if (!a.buffer_view && a.count > (1 << 20)) refuse(bad);   // all zeros, which cost nothing to write
        if (a.is_sparse && (a.sparse.count > a.count || a.sparse.indices_byte_offset > MOST || a.sparse.values_byte_offset > MOST)) refuse(bad);
        if (a.is_sparse && a.stride != cgltf_calc_size(a.type, a.component_type)) refuse("has sparse data in a form that QGE does not read");
    }
}

File read_glb(const Bytes &bytes) {
    cgltf_options options = {};
    options.type = cgltf_file_type_glb;
    cgltf_data *raw = nullptr;
    const cgltf_result result = cgltf_parse(&options, bytes.data(), bytes.size(), &raw);
    File file(raw);
    if (bytes.size() >= 4 && std::memcmp(bytes.data(), "glTF", 4) != 0) refuse("is not a .glb file");
    if (result == cgltf_result_data_too_short) refuse("is cut off");
    if (result == cgltf_result_legacy_gltf) refuse("is a glTF 1 file, export it as glTF 2.0");
    if (result == cgltf_result_out_of_memory) refuse("is damaged, or too large");
    if (result != cgltf_result_success) refuse("is damaged");
    static const char *const KNOWN[] = {"KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_texture_transform", "KHR_mesh_quantization", "KHR_materials_"};
    for (size_t i = 0; i < file->extensions_required_count; i++) {
        const std::string name = file->extensions_required[i];
        const bool known = std::any_of(std::begin(KNOWN), std::end(KNOWN), [&](const char *k) { return name.rfind(k, 0) == 0; });
        if (name == "KHR_draco_mesh_compression" || name == "EXT_meshopt_compression") refuse("is compressed. Switch Compression off when you export it");
        if (!known) refuse("needs " + name + ", which QGE does not read");
    }
    for (size_t i = 0; i < file->buffers_count; i++)
        if (file->buffers[i].uri && std::strncmp(file->buffers[i].uri, "data:", 5) != 0) refuse("keeps its data in another file. Export it as glTF Binary (.glb)");
    if (cgltf_load_buffers(&options, file.get(), nullptr) != cgltf_result_success) refuse("is cut off");
    check_ranges(*file);
    if (cgltf_validate(file.get()) != cgltf_result_success) refuse("is damaged");
    return file;
}

std::vector<float> floats(const cgltf_accessor *a, size_t per_item) {
    std::vector<float> out(a->count * per_item);
    if (cgltf_num_components(a->type) != per_item || cgltf_accessor_unpack_floats(a, out.data(), out.size()) != out.size()) refuse("is damaged: numbers of the wrong kind");
    for (float v : out)
        if (!(std::fabs(v) < 1e9f)) refuse("is damaged: something is not a number, or far away");
    return out;
}

// ---- the parts of a model ----
struct Joint { size_t node; int32_t parent; Matrix inverse_bind; int32_t first; };   // first: the joint this one follows, or -1 for one that moves by itself
enum : size_t { NOBODY = SIZE_MAX };

struct Node {
    Place rest;
    Matrix whole;                  // the same as one matrix
    size_t parent = NOBODY;
    bool shown = false;            // stands in the scene of the file
    bool moves = false;            // is a joint
    bool needed = false;           // something that is drawn, or a bone, stands on it
    int32_t joint = -1;
    // Of a joint, see "what a joint can hold":
    Matrix above, shape, left, right, stands;
    V3 usual;
};

struct Maker {
    const cgltf_data &file;
    std::vector<std::string> &warnings;
    std::vector<Node> nodes;
    std::vector<size_t> order;     // parents before their children
    std::vector<Joint> joints;
    std::vector<ModelVertex> vertices;
    std::vector<ModelPart> parts;
    std::vector<std::vector<uint32_t>> part_indices;
    std::vector<const cgltf_material *> materials;   // of the parts
    std::vector<const cgltf_image *> images;
    std::vector<ModelClip> clips;
    std::vector<std::vector<ModelPose>> poses;
    std::vector<Bytes> pixels;
    std::vector<ModelImage> image_sizes;
    std::map<std::string, std::string> taken;        // kind and name after cutting, and the name before

    void warn(const std::string &text) {
        if (std::find(warnings.begin(), warnings.end(), text) == warnings.end()) warnings.push_back(text);
    }
    size_t index_of(const cgltf_node *n) const { return static_cast<size_t>(n - file.nodes); }

    void put_name(char (&to)[MODEL_NAME], const std::string &name, const std::string &kind) {
        size_t n = std::min<size_t>(name.size(), MODEL_NAME - 1);
        while (n < name.size() && n > 0 && (name[n] & 0xC0) == 0x80) n--;   // never half a letter
        std::memset(to, 0, MODEL_NAME);
        std::memcpy(to, name.data(), n);
        const std::string left = name.substr(0, n);
        if (n < name.size()) warn("the name \"" + name + "\" is cut to \"" + left + "\", " + number(MODEL_NAME - 1) + " bytes are the most");
        const auto other = taken.insert({kind + "/" + left, name});
        if (!other.second) warn("two " + kind + " are called \"" + left + (other.first->second == name ? "\"" : "\" after cutting") + ", only the first can be found by its name");
    }

    // ---- nodes and joints ----
    void read_nodes() {
        nodes.resize(file.nodes_count);
        for (size_t i = 0; i < nodes.size(); i++) {
            const cgltf_node &n = file.nodes[i];
            Node &node = nodes[i];
            if (n.parent) node.parent = index_of(n.parent);
            float all[16];
            if (n.has_matrix) {
                std::copy(n.matrix, n.matrix + 16, all);
                Matrix m;
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 4; c++) m.m[r][c] = all[c * 4 + r];
                node.rest = place_of(m);
                node.whole = m;
            } else {
                if (n.has_translation) node.rest.at = {n.translation[0], n.translation[1], n.translation[2]};
                if (n.has_rotation) node.rest.turn = unit(Quat{n.rotation[0], n.rotation[1], n.rotation[2], n.rotation[3]});
                if (n.has_scale) node.rest.scale = {n.scale[0], n.scale[1], n.scale[2]};
                node.whole = matrix_of(node.rest);
            }
            const V3 a = node.rest.at, s = node.rest.scale;
            for (double v : {a.x, a.y, a.z, s.x, s.y, s.z, node.rest.turn.w})
                if (!(std::fabs(v) < 1e9)) refuse("is damaged: an object has no place");
        }
        const cgltf_scene *scene = file.scene ? file.scene : file.scenes_count ? file.scenes : nullptr;
        std::vector<size_t> open;
        auto walk = [&](size_t root, bool shown) {
            open.assign(1, root);
            while (!open.empty()) {
                const size_t i = open.back();
                open.pop_back();
                nodes[i].shown = shown;
                order.push_back(i);
                for (size_t c = file.nodes[i].children_count; c-- > 0;) open.push_back(index_of(file.nodes[i].children[c]));
            }
        };
        std::vector<bool> root_done(nodes.size());
        if (scene)
            for (size_t i = 0; i < scene->nodes_count; i++) {
                const size_t root = index_of(scene->nodes[i]);
                if (!root_done[root]) root_done[root] = true, walk(root, true);
            }
        for (size_t i = 0; i < nodes.size(); i++)
            if (!file.nodes[i].parent && !root_done[i]) walk(i, !scene);
    }

    void find_joints() {
        for (size_t i : order) {                       // the bones, and whatever carries something
            const cgltf_node &n = file.nodes[i];
            if (!nodes[i].shown || !n.mesh) continue;
            nodes[i].needed = !n.skin;
            for (size_t j = 0; n.skin && j < n.skin->joints_count; j++) {
                Node &bone = nodes[index_of(n.skin->joints[j])];
                bone.moves = bone.needed = true;
            }
        }
        for (size_t k = order.size(); k-- > 0;) {
            const Node &n = nodes[order[k]];
            if (n.needed && n.parent != NOBODY) nodes[n.parent].needed = true;
        }
        for (size_t a = 0; a < file.animations_count; a++)
            for (size_t c = 0; c < file.animations[a].channels_count; c++) {
                const cgltf_animation_channel &channel = file.animations[a].channels[c];
                if (channel.target_path == cgltf_animation_path_type_weights) warn("shape keys are not used");
                else if (channel.target_node && nodes[index_of(channel.target_node)].needed) nodes[index_of(channel.target_node)].moves = true;
            }
        for (size_t i : order) {
            if (!nodes[i].moves) continue;
            nodes[i].joint = static_cast<int32_t>(joints.size());
            joints.push_back({i, joint_above(i), {}, -1});
            joints.back().inverse_bind.m[0][0] = NAN;  // not used by any corner yet
            find_shape(i);
        }
    }
    int32_t joint_above(size_t node) const {           // not the node itself
        for (size_t i = nodes[node].parent; i != NOBODY; i = nodes[i].parent)
            if (nodes[i].moves) return nodes[i].joint;
        return -1;
    }

    // ---- what a joint can hold ----
    // A joint has a place, a turn and one scale, but a node can also be stretched or mirrored. So the node is the joint times
    // its shape: node = joint * shape, and the shape never changes. It is what the node is at rest without place and turn, so
    // every joint has the scale 1 at rest, or 0 when it is hidden there. A corner goes through the shape first: it is part of
    // the inverse bind matrix. For the pose of a joint, with what stands still above it and the shape of the joint above:
    //   joint = shape above * still * own of the node * 1 / shape
    // At rest that is exact for every node. While it moves it stays exact, also below a mirror, as long as nothing turns below
    // something that is stretched in one direction, and as long as no animation stretches or mirrors. For those there is a warning.
    void find_shape(size_t node) {
        Node &n = nodes[node];
        n.above = SAME;
        size_t i = n.parent;
        for (; i != NOBODY && !nodes[i].moves; i = nodes[i].parent) n.above = nodes[i].whole * n.above;
        if (i != NOBODY) n.above = nodes[i].shape * n.above;
        Matrix still = n.above;                        // without the place, and with its largest number near 1
        double largest = 0;
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) largest = std::max(largest, std::fabs(still.m[r][c]));
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) still.m[r][c] = c == 3 ? 0 : largest > 0 ? still.m[r][c] / largest : r == c;

        n.usual = firm(n.rest.scale);
        Matrix own = n.whole;
        for (int r = 0; r < 3; r++) own.m[r][3] = 0;
        if (smallest_of(n.rest.scale) <= largest_of(n.rest.scale) * 1e-6) {   // it is flat or hidden at rest, so the animations know its shape
            V3 best = {0, 0, 0};
            for (size_t a = 0; a < file.animations_count; a++)
                for (size_t c = 0; c < file.animations[a].channels_count; c++) {
                    const cgltf_animation_channel &channel = file.animations[a].channels[c];
                    if (channel.target_node != &file.nodes[node] || channel.target_path != cgltf_animation_path_type_scale) continue;
                    const std::vector<float> all = floats(channel.sampler->output, 3);
                    for (size_t k = 0; k + 2 < all.size(); k += 3) {
                        const V3 key = {all[k], all[k + 1], all[k + 2]};
                        if (smallest_of(key) > smallest_of(best)) best = key;
                    }
                }
            if (smallest_of(best) > 0) n.usual = firm(best);
            else if (!(largest_of(n.usual) > 0)) n.usual = {1, 1, 1};
            own = turned(n.rest.turn) * scaled(n.usual);
        }
        const Quat turn = turn_in(still * turned(n.rest.turn)), back = {-turn.x, -turn.y, -turn.z, turn.w}, own_back = {-n.rest.turn.x, -n.rest.turn.y, -n.rest.turn.z, n.rest.turn.w};
        n.shape = turned(back) * n.above * own;
        for (int r = 0; r < 3; r++) n.shape.m[r][3] = 0;
        n.left = still;
        if (!invert(still, n.right)) n.left = n.right = SAME;   // everything here is flat, so nobody sees how it is turned
        n.right = turned(own_back) * n.right * turned(turn);
        n.stands = matrix_of(pose(n, n.rest, nullptr));
        if (i != NOBODY) n.stands = nodes[i].stands * n.stands;
    }
    struct Lost { double turn = 0, scale = 0; bool mirror = false; };   // what the pose could not hold, as parts of the size
    static Place pose(const Node &n, const Place &own, Lost *lost) {
        const V3 now = firm(own.scale), s = {now.x / n.usual.x, now.y / n.usual.y, now.z / n.usual.z};
        const double size = (std::fabs(s.x) + std::fabs(s.y) + std::fabs(s.z)) / 3;
        double off = 0;
        const Quat turn = nearest_turn(n.left * turned(own.turn) * n.right, &off);
        if (lost) {
            lost->turn = std::max(lost->turn, off);
            lost->scale = std::max(lost->scale, (std::max({std::fabs(s.x), std::fabs(s.y), std::fabs(s.z)}) - smallest_of(s)) / std::max(size, 1.0));
            lost->mirror |= s.x < 0 || s.y < 0 || s.z < 0;
        }
        return {n.above * own.at, turn, {size, size, size}};
    }

    // The joint that moves with `node` and has this inverse bind matrix. The same bone can have several.
    uint32_t joint_with(int32_t moving, size_t node, const Matrix &inverse_bind) {
        auto same = [&](const Matrix &a) {
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 4; c++)
                    if (!(std::fabs(a.m[r][c] - inverse_bind.m[r][c]) <= 1e-5)) return false;
            return true;
        };
        for (size_t j = 0; j < joints.size(); j++)
            if ((static_cast<int32_t>(j) == moving || joints[j].first == moving) && joints[j].node == node && same(joints[j].inverse_bind)) return static_cast<uint32_t>(j);
        if (moving >= 0 && std::isnan(joints[static_cast<size_t>(moving)].inverse_bind.m[0][0])) {
            joints[static_cast<size_t>(moving)].inverse_bind = inverse_bind;
            return static_cast<uint32_t>(moving);
        }
        joints.push_back({node, moving, inverse_bind, moving});
        return static_cast<uint32_t>(joints.size() - 1);
    }

    // ---- meshes ----
    static int uv_set(const cgltf_texture_view *v) { return v->has_transform && v->transform.has_texcoord ? v->transform.texcoord : v->texcoord; }
    int32_t image_number(const cgltf_texture_view &view, const std::string &what) {
        const cgltf_image *image = view.texture->image;
        if (!image) refuse(what + " is neither PNG nor JPEG");
        const auto at = std::find(images.begin(), images.end(), image);
        const int32_t n = static_cast<int32_t>(at - images.begin());
        if (at == images.end()) images.push_back(image);
        return n;
    }
    size_t part_of(const cgltf_material *material) {
        for (size_t i = 0; i < materials.size(); i++)
            if (materials[i] == material) return i;
        ModelPart part = {};
        part.image = part.light = -1;
        part.color[0] = part.color[1] = part.color[2] = part.color[3] = 1;
        put_name(part.name, material ? called(material->name, "material", static_cast<size_t>(material - file.materials)) : "none", "materials");
        if (material) {
            const cgltf_texture_view *picture = nullptr;
            if (material->has_pbr_metallic_roughness) {
                std::copy(material->pbr_metallic_roughness.base_color_factor, material->pbr_metallic_roughness.base_color_factor + 4, part.color);
                picture = &material->pbr_metallic_roughness.base_color_texture;
            } else if (material->has_pbr_specular_glossiness) {
                std::copy(material->pbr_specular_glossiness.diffuse_factor, material->pbr_specular_glossiness.diffuse_factor + 4, part.color);
                picture = &material->pbr_specular_glossiness.diffuse_texture;
            }
            const double strength = material->has_emissive_strength ? material->emissive_strength.emissive_strength : 1;
            for (int i = 0; i < 3; i++) part.glow[i] = static_cast<float>(material->emissive_factor[i] * strength);
            const cgltf_texture_view &shines = material->emissive_texture;
            if (shines.texture && (part.glow[0] > 0 || part.glow[1] > 0 || part.glow[2] > 0)) {
                if (!picture || !picture->texture || uv_set(&shines) != uv_set(picture)) {
                    part.light = image_number(shines, std::string(part.name) + ": its baked light");
                } else {
                    part.glow[0] = part.glow[1] = part.glow[2] = 0;   // or all of it would glow
                    warn(std::string(part.name) + ": a picture of what glows is not used. Give the glowing faces a material of their own. Light baked in Blender goes there with a UV map of its own");
                }
            }
            for (float v : part.color) if (!(v >= 0 && v < 1e6f)) refuse("is damaged: a colour is not a colour");
            for (float v : part.glow) if (!(v >= 0 && v < 1e6f)) refuse("is damaged: a colour is not a colour");
            if (material->alpha_mode == cgltf_alpha_mode_mask) part.flags |= MODEL_CUTOUT;
            if (material->alpha_mode == cgltf_alpha_mode_blend) {
                part.flags |= MODEL_CUTOUT;
                warn(std::string(part.name) + ": is see-through, but every point of a model is either there or not");
            }
            if (material->double_sided) part.flags |= MODEL_TWO_SIDED;
            if (material->unlit) part.flags |= MODEL_UNLIT;
            if (picture && picture->texture) part.image = image_number(*picture, std::string(part.name) + ": its picture");
        }
        materials.push_back(material);
        parts.push_back(part);
        part_indices.emplace_back();
        return materials.size() - 1;
    }

    static uint8_t byte_of(double v) { return static_cast<uint8_t>(v <= 0 ? 0 : v >= 1 ? 255 : v * 255 + 0.5); }

    // The four strongest joints of a corner, in 255 parts together.
    static void put_weights(ModelVertex &v, std::vector<std::pair<double, uint32_t>> &pulls) {
        std::stable_sort(pulls.begin(), pulls.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        if (pulls.size() > 4) pulls.resize(4);
        double sum = 0;
        for (const auto &p : pulls) sum += p.first;
        int left = 255;
        double rest[4] = {0, 0, 0, 0};
        for (size_t i = 0; i < pulls.size(); i++) {
            const double exact = pulls[i].first / sum * 255, whole = std::floor(exact);
            v.joints[i] = static_cast<uint8_t>(pulls[i].second);
            v.weights[i] = static_cast<uint8_t>(whole);
            rest[i] = exact - whole;
            left -= static_cast<int>(whole);
        }
        while (left-- > 0) {                           // what rounding took goes to whoever lost the most
            const size_t i = static_cast<size_t>(std::max_element(rest, rest + pulls.size()) - rest);
            v.weights[i]++;
            rest[i] = -1;
        }
        for (size_t i = 0; i < pulls.size(); i++) if (!v.weights[i]) v.joints[i] = 0;
    }

    void add_mesh(size_t node) {
        const cgltf_node &n = file.nodes[node];
        const std::string name = called(n.name, "object", node);
        Matrix stand = nodes[node].whole;
        std::vector<uint32_t> skin_joints;             // of the file to ours
        uint32_t rigid = 0;
        if (n.skin) {
            std::vector<float> all;
            if (n.skin->inverse_bind_matrices) all = floats(n.skin->inverse_bind_matrices, 16);
            if (!all.empty() && all.size() < n.skin->joints_count * 16) refuse("is damaged: bones are missing");
            for (size_t j = 0; j < n.skin->joints_count; j++) {
                Matrix bind = SAME;
                for (int r = 0; r < 3 && !all.empty(); r++)
                    for (int c = 0; c < 4; c++) bind.m[r][c] = static_cast<double>(all[j * 16 + static_cast<size_t>(c * 4 + r)]);
                const size_t bone = index_of(n.skin->joints[j]);
                skin_joints.push_back(joint_with(nodes[bone].joint, bone, nodes[bone].shape * bind));
            }
            stand = SAME;                              // the bones say where it is
        } else {
            const int32_t carrier = nodes[node].moves ? nodes[node].joint : joint_above(node);
            const size_t moving = carrier < 0 ? NOBODY : joints[static_cast<size_t>(carrier)].node;
            if (moving == node) stand = SAME;
            for (size_t i = nodes[node].parent; moving != node && i != moving; i = nodes[i].parent) stand = nodes[i].whole * stand;
            Matrix back = SAME;
            if (carrier >= 0) {
                stand = nodes[moving].shape * stand;
                if (invert(nodes[moving].stands, back)) stand = nodes[moving].stands * stand;   // corners stand where they are at rest,
                else back = SAME;                      // or in their joint, when it is hidden at rest
            }
            if (!joints.empty()) rigid = joint_with(carrier, moving, back);
        }
        std::vector<bool> mirrors(joints.size());      // joints with a mirror in their inverse bind matrix
        for (size_t j = 0; j < joints.size(); j++) {
            double turned_over;
            for_normals(joints[j].inverse_bind, &turned_over);
            mirrors[j] = turned_over < 0;
        }
        double side;
        const Matrix normal_matrix = for_normals(stand, &side);

        for (size_t p = 0; p < n.mesh->primitives_count; p++) {
            const cgltf_primitive &primitive = n.mesh->primitives[p];
            if (primitive.type != cgltf_primitive_type_triangles) { warn(name + ": loose points and edges are not used"); continue; }
            if (primitive.targets_count) warn("shape keys are not used");
            if (primitive.has_draco_mesh_compression) refuse("is compressed. Switch Compression off when you export it");
            const cgltf_accessor *at = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
            if (!at) continue;
            const size_t count = at->count, index_count = primitive.indices ? primitive.indices->count : count;
            if (vertices.size() + std::max(count, primitive.indices ? 0 : index_count) > MODEL_MAX_VERTICES) refuse("has more than " + number(MODEL_MAX_VERTICES) + " corners");
            const size_t part = part_of(primitive.material);
            const cgltf_material *material = primitive.material;
            const cgltf_texture_view *picture = !material || parts[part].image < 0 ? nullptr
                : material->has_pbr_metallic_roughness ? &material->pbr_metallic_roughness.base_color_texture : &material->pbr_specular_glossiness.diffuse_texture;

            const std::vector<float> positions = floats(at, 3);
            const cgltf_accessor *normals_at = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
            const cgltf_accessor *colors_at = cgltf_find_accessor(&primitive, cgltf_attribute_type_color, 0);
            const int set = picture ? uv_set(picture) : 0;
            const cgltf_accessor *uvs_at = cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, set);
            const cgltf_accessor *lights_at = parts[part].light < 0 ? nullptr : cgltf_find_accessor(&primitive, cgltf_attribute_type_texcoord, uv_set(&material->emissive_texture));
            std::vector<float> normals, uvs, colors, lights;
            if (lights_at) lights = floats(lights_at, 2);
            else if (parts[part].light >= 0) warn(name + ": has baked light, but not the UV map for it");
            if (normals_at) normals = floats(normals_at, 3);
            if (uvs_at) uvs = floats(uvs_at, 2);
            const size_t channels = colors_at ? cgltf_num_components(colors_at->type) : 0;
            if (colors_at && channels >= 3 && channels <= 4) colors = floats(colors_at, channels);
            double turn_x = 1, turn_y = 0;
            if (picture && picture->has_transform) turn_x = static_cast<double>(eng_cosf(picture->transform.rotation)), turn_y = static_cast<double>(eng_sinf(picture->transform.rotation));

            std::vector<std::vector<float>> pulls;     // of each set of four
            std::vector<const cgltf_accessor *> pulled;
            for (int s = 0; n.skin && s < 4; s++) {
                const cgltf_accessor *w = cgltf_find_accessor(&primitive, cgltf_attribute_type_weights, s), *j = cgltf_find_accessor(&primitive, cgltf_attribute_type_joints, s);
                if (!w || !j) break;
                pulls.push_back(floats(w, 4));
                pulled.push_back(j);
            }

            const uint32_t first = static_cast<uint32_t>(vertices.size());
            for (size_t i = 0; i < count; i++) {
                ModelVertex v = {};
                const V3 place = stand * V3{positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
                v.position[0] = static_cast<float>(place.x), v.position[1] = static_cast<float>(place.y), v.position[2] = static_cast<float>(place.z);
                if (!normals.empty()) put_normal(v, normal_matrix * V3{normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]});
                if (!uvs.empty()) {
                    double u = uvs[i * 2], w = uvs[i * 2 + 1];
                    if (picture && picture->has_transform) {
                        const cgltf_texture_transform &t = picture->transform;
                        const double su = u * t.scale[0], sw = w * t.scale[1];
                        u = turn_x * su + turn_y * sw + t.offset[0];
                        w = -turn_y * su + turn_x * sw + t.offset[1];
                    }
                    v.uv[0] = static_cast<float>(u), v.uv[1] = static_cast<float>(w);
                }
                for (size_t k = 0; k < 2 && !lights.empty(); k++) {
                    const float at_light = lights[i * 2 + k];
                    if (!(at_light >= -0.001f && at_light <= 1.001f)) warn(name + ": the UV map of its baked light reaches beyond the picture");
                    v.light_uv[k] = static_cast<uint16_t>(at_light > 0 ? std::min(at_light, 1.0f) * 65535 + 0.5f : 0);
                }
                v.color = 0xFFFFFFFF;
                if (!colors.empty()) {
                    const float *c = &colors[i * channels];
                    v.color = byte_of(c[0]) | static_cast<uint32_t>(byte_of(c[1])) << 8 | static_cast<uint32_t>(byte_of(c[2])) << 16 | static_cast<uint32_t>(channels == 4 ? byte_of(c[3]) : 255) << 24;
                }
                if (n.skin) {
                    std::vector<std::pair<double, uint32_t>> all;
                    for (size_t s = 0; s < pulls.size(); s++) {
                        cgltf_uint bones[4] = {0, 0, 0, 0};
                        if (!cgltf_accessor_read_uint(pulled[s], i, bones, 4)) refuse("is damaged: bones of the wrong kind");
                        for (size_t k = 0; k < 4; k++) {
                            const double pull = pulls[s][i * 4 + k];
                            if (!(pull > 0)) continue;
                            if (bones[k] >= skin_joints.size()) refuse("is damaged: a corner follows a bone that is not there");
                            const uint32_t joint = skin_joints[bones[k]];
                            const auto same = std::find_if(all.begin(), all.end(), [&](const auto &one) { return one.second == joint; });
                            if (same == all.end()) all.push_back({pull, joint});
                            else same->first += pull;
                        }
                    }
                    if (all.empty() && !skin_joints.empty()) all.push_back({1, skin_joints[0]});
                    if (all.empty()) refuse("is damaged: a skeleton without bones");
                    check_joint_numbers(all);
                    put_weights(v, all);
                } else if (!joints.empty()) {
                    std::vector<std::pair<double, uint32_t>> all = {{1, rigid}};
                    check_joint_numbers(all);
                    put_weights(v, all);
                }
                vertices.push_back(v);
            }

            std::vector<uint32_t> corners(index_count / 3 * 3);
            for (size_t i = 0; i < corners.size(); i++) {
                const size_t index = primitive.indices ? cgltf_accessor_read_index(primitive.indices, i) : i;
                if (index >= count) refuse("is damaged: a triangle has a corner that is not there");
                corners[i] = first + static_cast<uint32_t>(index);
            }
            // A mirror turns the front to the back. When it lies in the bones, the corners here are not mirrored yet, nor are their normals.
            if (n.skin && normals.empty()) make_flat(first, corners);
            for (size_t i = 0; i < corners.size(); i += 3)
                if (n.skin ? mirrors[vertices[corners[i]].joints[0]] : side < 0) std::swap(corners[i + 1], corners[i + 2]);
            if (!n.skin && normals.empty()) make_flat(first, corners);
            std::vector<uint32_t> &all = part_indices[part];
            all.insert(all.end(), corners.begin(), corners.end());
        }
    }

    static void check_joint_numbers(const std::vector<std::pair<double, uint32_t>> &all) {
        for (const auto &one : all)
            if (one.second > 255) refuse("has more than " + number(MODEL_MAX_JOINTS) + " bones that move something. Blender: export with Deformation Bones Only");
    }
    static void put_normal(ModelVertex &v, V3 n) {
        n = unit(n, {0, 1, 0});
        const double all[3] = {n.x, n.y, n.z};
        for (int i = 0; i < 3; i++) v.normal[i] = static_cast<int8_t>(std::floor(all[i] * 127 + 0.5));
    }
    // Without normals every triangle is flat, so its corners belong to it alone.
    void make_flat(uint32_t first, std::vector<uint32_t> &corners) {
        const std::vector<ModelVertex> shared(vertices.begin() + first, vertices.end());
        vertices.resize(first);
        if (first + corners.size() > MODEL_MAX_VERTICES) refuse("has more than " + number(MODEL_MAX_VERTICES) + " corners");
        for (size_t i = 0; i < corners.size(); i += 3) {
            ModelVertex v[3];
            V3 p[3];
            for (int k = 0; k < 3; k++) {
                v[k] = shared[corners[i + static_cast<size_t>(k)] - first];
                p[k] = {v[k].position[0], v[k].position[1], v[k].position[2]};
            }
            const V3 n = cross(p[1] + p[0] * -1, p[2] + p[0] * -1);
            for (int k = 0; k < 3; k++) {
                put_normal(v[k], n);
                corners[i + static_cast<size_t>(k)] = static_cast<uint32_t>(vertices.size());
                vertices.push_back(v[k]);
            }
        }
    }

    // Too many bones: those at the ends that pull no corner can go. Usually they are the handles of a rig.
    void drop_idle_joints() {
        if (joints.size() <= MODEL_MAX_JOINTS) return;
        std::vector<bool> used(joints.size());
        for (const ModelVertex &v : vertices)
            for (int k = 0; k < 4; k++) if (v.weights[k]) used[v.joints[k]] = true;
        for (size_t again = 1; again;) {               // parents may stand behind their children here
            again = 0;
            for (size_t j = 0; j < joints.size(); j++)
                if (used[j] && joints[j].parent >= 0 && !used[static_cast<size_t>(joints[j].parent)]) used[static_cast<size_t>(joints[j].parent)] = true, again = 1;
        }
        std::vector<int32_t> to(joints.size(), -1);
        std::vector<Joint> kept;
        for (size_t j = 0; j < joints.size(); j++) {
            if (!used[j]) { if (joints[j].first < 0 && joints[j].node != NOBODY) nodes[joints[j].node].joint = -1; continue; }
            to[j] = static_cast<int32_t>(kept.size());
            kept.push_back(joints[j]);
        }
        const size_t before = joints.size();
        if (kept.size() > MODEL_MAX_JOINTS) refuse("has " + number(kept.size()) + " bones, " + number(MODEL_MAX_JOINTS) + " are the most. Blender: export with Deformation Bones Only");
        for (Joint &j : kept) {
            if (j.parent >= 0) j.parent = to[static_cast<size_t>(j.parent)];
            if (j.first >= 0) j.first = to[static_cast<size_t>(j.first)];
        }
        for (ModelVertex &v : vertices)
            for (int k = 0; k < 4; k++) v.joints[k] = v.weights[k] ? static_cast<uint8_t>(to[v.joints[k]]) : 0;
        joints = kept;
        warn("has " + number(before) + " bones, so the " + number(before - kept.size()) + " that move nothing are left out");
    }

    // ---- animations ----
    struct Track { std::vector<float> times, values; cgltf_interpolation_type kind; };
    struct Tracks { const Track *at = nullptr, *turn = nullptr, *scale = nullptr; };

    // The way from a to b at a steady speed. Halving is exact and needs no sine; after ten halvings the rest is a straight line.
    static Quat between(Quat a, Quat b, double t) {
        if (dot(a, b) < 0) b = b * -1;
        for (int i = 0; i < 10; i++) {
            const Quat middle = unit(a + b);
            if (t < 0.5) b = middle, t = t * 2;
            else a = middle, t = t * 2 - 1;
        }
        return unit(a * (1 - t) + b * t);
    }
    static void sample(const Track &track, double time, size_t size, double *out) {
        const std::vector<float> &t = track.times;
        size_t after = static_cast<size_t>(std::upper_bound(t.begin(), t.end(), time, [](double a, float b) { return a < static_cast<double>(b); }) - t.begin());
        const bool cubic = track.kind == cgltf_interpolation_type_cubic_spline;
        const size_t step = cubic ? size * 3 : size, value = cubic ? size : 0;
        auto at = [&](size_t key, size_t part, size_t i) { return static_cast<double>(track.values[key * step + part + i]); };
        const size_t before = after ? after - 1 : 0;
        if (after == 0 || after == t.size() || track.kind == cgltf_interpolation_type_step) {
            for (size_t i = 0; i < size; i++) out[i] = at(before, value, i);
            return;
        }
        const double length = static_cast<double>(t[after]) - static_cast<double>(t[before]), k = length > 0 ? (time - static_cast<double>(t[before])) / length : 0;
        if (cubic) {
            const double k2 = k * k, k3 = k2 * k;
            for (size_t i = 0; i < size; i++)
                out[i] = (2 * k3 - 3 * k2 + 1) * at(before, value, i) + length * (k3 - 2 * k2 + k) * at(before, 2 * size, i) + (3 * k2 - 2 * k3) * at(after, value, i) + length * (k3 - k2) * at(after, 0, i);
        } else if (size == 4) {
            const Quat q = between(unit(Quat{at(before, 0, 0), at(before, 0, 1), at(before, 0, 2), at(before, 0, 3)}), unit(Quat{at(after, 0, 0), at(after, 0, 1), at(after, 0, 2), at(after, 0, 3)}), k);
            out[0] = q.x, out[1] = q.y, out[2] = q.z, out[3] = q.w;
        } else {
            for (size_t i = 0; i < size; i++) out[i] = at(before, 0, i) * (1 - k) + at(after, 0, i) * k;
        }
    }

    void add_clip(const cgltf_animation &animation, size_t number_of_clip) {
        const std::string name = called(animation.name, "clip", number_of_clip);
        std::map<const cgltf_animation_sampler *, Track> read;
        std::vector<Tracks> moves(nodes.size());
        double start = 1e30, end = -1e30;
        for (size_t c = 0; c < animation.channels_count; c++) {
            const cgltf_animation_channel &channel = animation.channels[c];
            if (!channel.target_node || nodes[index_of(channel.target_node)].joint < 0) continue;
            const bool turn = channel.target_path == cgltf_animation_path_type_rotation, move = channel.target_path == cgltf_animation_path_type_translation;
            if (!turn && !move && channel.target_path != cgltf_animation_path_type_scale) continue;
            Track &track = read[channel.sampler];
            if (track.times.empty()) {
                track.times = floats(channel.sampler->input, 1);
                track.kind = channel.sampler->interpolation;
                for (size_t i = 1; i < track.times.size(); i++)
                    if (!(track.times[i] >= track.times[i - 1])) refuse("is damaged: time runs backwards in " + name);
            }
            const std::vector<float> values = floats(channel.sampler->output, turn ? 4 : 3);
            if (track.values.empty()) track.values = values;
            else if (track.values.size() != values.size()) refuse("is damaged: numbers of the wrong kind");
            start = std::min(start, static_cast<double>(track.times.front()));
            end = std::max(end, static_cast<double>(track.times.back()));
            Tracks &all = moves[index_of(channel.target_node)];
            (turn ? all.turn : move ? all.at : all.scale) = &track;
        }
        if (end < start) { warn(name + ": moves nothing that is used, so it is left out"); return; }
        // Whole frames, so that the last one is the end: the clip is up to half a frame longer or shorter than in the file.
        double frames = std::floor((end - start) * MODEL_CLIP_HZ + 0.5) + 1;
        if (frames < 2 && end > start) frames = 2;
        if (frames > MODEL_MAX_FRAMES) refuse(name + ": is longer than " + number(MODEL_MAX_FRAMES / MODEL_CLIP_HZ) + " seconds");
        ModelClip clip = {};
        put_name(clip.name, name, "clips");
        clip.frames = static_cast<uint32_t>(frames);
        std::vector<ModelPose> all(clip.frames * joints.size());
        std::vector<Quat> last(joints.size(), Quat{0, 0, 0, 0});
        std::string turned_below, stretched, mirrored; // the first joint of each kind, with how much is wrong
        double most_turned = 0.001, most_stretched = 0.001;   // a millimetre in a metre is nothing to talk about
        for (uint32_t f = 0; f < clip.frames; f++) {
            const double time = clip.frames > 1 ? start + (end - start) * f / (clip.frames - 1) : start;
            for (size_t j = 0; j < joints.size(); j++) {
                Place p;
                if (joints[j].first < 0 && joints[j].node != NOBODY) {
                    const Tracks &t = moves[joints[j].node];
                    p = nodes[joints[j].node].rest;
                    double v[4];
                    if (t.at) sample(*t.at, time, 3, v), p.at = {v[0], v[1], v[2]};
                    if (t.scale) sample(*t.scale, time, 3, v), p.scale = {v[0], v[1], v[2]};
                    if (t.turn) sample(*t.turn, time, 4, v), p.turn = unit(Quat{v[0], v[1], v[2], v[3]});
                    Lost lost;
                    p = pose(nodes[joints[j].node], p, &lost);
                    auto bone = [&] { return called(file.nodes[joints[j].node].name, "joint", joints[j].node); };
                    auto part = [](double off) { return ", up to " + number(static_cast<size_t>(std::ceil(std::min(off, 10.0) * 100))) + " % away from where it should be"; };
                    if (lost.turn > most_turned) most_turned = lost.turn, turned_below = bone() + " turns below something that is stretched in one direction" + part(lost.turn);
                    if (lost.scale > most_stretched) most_stretched = lost.scale, stretched = bone() + " in one direction" + part(lost.scale);
                    if (lost.mirror && mirrored.empty()) mirrored = bone();
                }
                if (dot(last[j], p.turn) < 0) p.turn = p.turn * -1;   // so that whoever mixes two frames takes the short way
                last[j] = p.turn;
                ModelPose &pose = all[f * joints.size() + j];
                pose.position[0] = static_cast<float>(p.at.x), pose.position[1] = static_cast<float>(p.at.y), pose.position[2] = static_cast<float>(p.at.z);
                const double turn[4] = {p.turn.x, p.turn.y, p.turn.z, p.turn.w};
                for (int i = 0; i < 4; i++) pose.rotation[i] = static_cast<int16_t>(std::floor(turn[i] * 32767 + 0.5));
                pose.scale = static_cast<float>(p.scale.x);
            }
        }
        if (!turned_below.empty()) warn(name + ": " + turned_below + ". Blender: Object > Apply > Scale");
        if (!stretched.empty()) warn(name + ": stretches " + stretched + ". While it plays, a bone has one scale for all directions");
        if (!mirrored.empty()) warn(name + ": mirrors " + mirrored + ", which is not shown. Only what is mirrored at rest, too, can be");
        clips.push_back(clip);
        poses.push_back(std::move(all));
    }

    // ---- pictures ----
    void add_image(const cgltf_image &image) {
        const std::string name = called(image.name, "picture", static_cast<size_t>(&image - file.images));
        if (!image.buffer_view) refuse("its picture " + name + " lies in another file. Export it as glTF Binary (.glb)");
        ModelImage size = {};
        Bytes rgba;
        std::string why;
        if (!read_picture(cgltf_buffer_view_data(image.buffer_view), image.buffer_view->size, size.width, size.height, rgba, why)) refuse("its picture " + name + " " + why);
        const uint32_t w = size.width, h = size.height;
        while (size.width > MODEL_MAX_IMAGE_SIZE || size.height > MODEL_MAX_IMAGE_SIZE) halve(size, rgba);
        if (size.width != w) warn("its picture " + name + " is made smaller, from " + number(w) + " by " + number(h) + " pixels to " + number(size.width) + " by " + number(size.height));
        bool cut_out = false;
        for (const ModelPart &part : parts) cut_out |= part.image == static_cast<int32_t>(image_sizes.size()) && (part.flags & MODEL_CUTOUT);
        if (!cook_plain && worth_packing(size.width, size.height, 0)) {
            double noise = 0;
            Bytes packed = pack_picture(rgba, size.width, size.height, cut_out, &noise);
            size.packed = worth_packing(size.width, size.height, noise);
            if (size.packed) rgba = std::move(packed);
        }
        const uint64_t key = hash_bytes(HASH_START + cut_out, rgba.data(), rgba.size());
        size.key[0] = static_cast<uint32_t>(key), size.key[1] = static_cast<uint32_t>(key >> 32);
        image_sizes.push_back(size);
        pixels.push_back(std::move(rgba));
    }
    // Averages four pixels, or two, as light: squares are close enough to it. What is not there has no colour to give.
    static void halve(ModelImage &size, Bytes &rgba) {
        const uint32_t w = std::max(size.width / 2, 1u), h = std::max(size.height / 2, 1u);
        Bytes out(static_cast<size_t>(w) * h * 4);
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) {
                uint32_t sum[3] = {0, 0, 0}, alpha = 0;
                for (uint32_t k = 0; k < 4; k++) {
                    const uint32_t from_x = std::min(x * 2 + (k & 1), size.width - 1), from_y = std::min(y * 2 + k / 2, size.height - 1);
                    const uint8_t *from = &rgba[(static_cast<size_t>(from_y) * size.width + from_x) * 4];
                    for (int c = 0; c < 3; c++) sum[c] += static_cast<uint32_t>(from[c] * from[c]) * from[3];
                    alpha += from[3];
                }
                uint8_t *to = &out[(static_cast<size_t>(y) * w + x) * 4];
                for (int c = 0; c < 3; c++) to[c] = static_cast<uint8_t>(alpha ? std::floor(std::sqrt(static_cast<double>(sum[c]) / alpha) + 0.5) : 0);
                to[3] = static_cast<uint8_t>((alpha + 2) / 4);
            }
        size.width = w;
        size.height = h;
        rgba = std::move(out);
    }

    // ---- all of it ----
    Bytes write();
};

template <class T> uint32_t put(Bytes &out, const T *items, size_t count) {
    const size_t at = out.size();
    if (at + count * sizeof(T) > INT32_MAX) refuse("is too large");
    out.resize(at + count * sizeof(T));
    if (count) std::memcpy(out.data() + at, items, count * sizeof(T));
    return static_cast<uint32_t>(at);
}

Bytes Maker::write() {
    ModelBlob head = {};
    head.version = MODEL_VERSION;
    std::vector<ModelJoint> bones;
    std::vector<Matrix> skin;
    std::vector<Matrix> places;
    for (const Joint &j : joints) {
        ModelJoint bone = {};
        Place p;
        const std::string name = j.node == NOBODY ? "still" : called(file.nodes[j.node].name, "joint", j.node);
        if (j.first < 0 && j.node != NOBODY) p = pose(nodes[j.node], nodes[j.node].rest, nullptr);
        if (j.first < 0) put_name(bone.name, name, "bones");
        else std::memcpy(bone.name, bones[static_cast<size_t>(j.first)].name, MODEL_NAME);   // the same bone once more
        bone.parent = j.parent;
        Matrix bind = j.inverse_bind;
        if (std::isnan(bind.m[0][0])) bind = SAME;     // it moves no corner
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 4; c++) bone.inverse_bind[r * 4 + c] = static_cast<float>(bind.m[r][c]);
        const double at[3] = {p.at.x, p.at.y, p.at.z}, turn[4] = {p.turn.x, p.turn.y, p.turn.z, p.turn.w}, scale[3] = {p.scale.x, p.scale.y, p.scale.z};
        for (int i = 0; i < 3; i++) bone.position[i] = static_cast<float>(at[i]), bone.scale[i] = static_cast<float>(scale[i]);
        for (int i = 0; i < 4; i++) bone.rotation[i] = static_cast<float>(turn[i]);
        places.push_back(j.parent < 0 ? matrix_of(p) : places[static_cast<size_t>(j.parent)] * matrix_of(p));
        skin.push_back(places.back() * bind);
        bones.push_back(bone);
    }
    for (int i = 0; i < 3; i++) head.low[i] = INFINITY, head.high[i] = -INFINITY;
    for (const ModelVertex &v : vertices) {
        const V3 p = {v.position[0], v.position[1], v.position[2]};
        V3 at = p;
        if (!joints.empty()) {
            at = {0, 0, 0};
            for (int k = 0; k < 4; k++) if (v.weights[k]) at = at + (skin[v.joints[k]] * p) * (v.weights[k] / 255.0);
        }
        const float all[3] = {static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z)};
        for (int i = 0; i < 3; i++) head.low[i] = std::min(head.low[i], all[i]), head.high[i] = std::max(head.high[i], all[i]);
    }
    const double largest = std::max({head.high[0] - head.low[0], head.high[1] - head.low[1], head.high[2] - head.low[2]});
    if (largest > 100 || largest < 0.01) warn("is " + number(static_cast<size_t>(largest)) + " m large. One unit in Blender should be one metre");

    std::vector<uint32_t> indices;
    for (size_t i = 0; i < parts.size(); i++) {
        parts[i].first_index = static_cast<uint32_t>(indices.size());
        parts[i].index_count = static_cast<uint32_t>(part_indices[i].size());
        indices.insert(indices.end(), part_indices[i].begin(), part_indices[i].end());
    }
    if (indices.size() > MODEL_MAX_INDICES) refuse("has " + number(indices.size() / 3) + " triangles, " + number(MODEL_MAX_INDICES / 3) + " are the most");
    head.vertex_count = static_cast<uint32_t>(vertices.size());
    head.index_count = static_cast<uint32_t>(indices.size());
    head.part_count = static_cast<uint32_t>(parts.size());
    head.image_count = static_cast<uint32_t>(image_sizes.size());
    head.joint_count = static_cast<uint32_t>(bones.size());
    head.clip_count = static_cast<uint32_t>(clips.size());
    Bytes out;
    put(out, &head, 1);
    head.vertices = put(out, vertices.data(), vertices.size());
    head.indices = put(out, indices.data(), indices.size());
    head.parts = put(out, parts.data(), parts.size());
    head.joints = put(out, bones.data(), bones.size());
    for (size_t i = 0; i < clips.size(); i++) clips[i].poses = put(out, poses[i].data(), poses[i].size());
    head.clips = put(out, clips.data(), clips.size());
    for (size_t i = 0; i < image_sizes.size(); i++) image_sizes[i].pixels = put(out, pixels[i].data(), pixels[i].size());
    head.images = put(out, image_sizes.data(), image_sizes.size());
    std::memcpy(out.data(), &head, sizeof head);
    return out;
}

}   // namespace

bool cook_model(const Source &source, Cooked &out, std::string &error) {
    try {
        const File file = read_glb(source.bytes);
        Maker maker{*file, out.warnings, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}};
        maker.read_nodes();
        maker.find_joints();
        for (size_t i : maker.order)
            if (maker.nodes[i].shown && file->nodes[i].mesh) maker.add_mesh(i);
        for (const std::vector<uint32_t> &all : maker.part_indices) if (all.empty()) refuse("is damaged: a mesh without triangles");
        if (maker.vertices.empty()) refuse("has no mesh in its scene");
        if (maker.parts.size() > MODEL_MAX_PARTS) refuse("has " + number(maker.parts.size()) + " materials, " + number(MODEL_MAX_PARTS) + " are the most");
        if (maker.images.size() > MODEL_MAX_IMAGES) refuse("has " + number(maker.images.size()) + " pictures, " + number(MODEL_MAX_IMAGES) + " are the most");
        maker.drop_idle_joints();
        for (size_t i = 0; i < file->animations_count && !maker.joints.empty(); i++) {
            if (maker.clips.size() < MODEL_MAX_CLIPS) maker.add_clip(file->animations[i], i);
            else { maker.warn("has " + number(file->animations_count) + " animations, only the first " + number(MODEL_MAX_CLIPS) + " are used, not \"" + called(file->animations[i].name, "clip", i) + "\" and what follows"); break; }
        }
        for (const cgltf_image *image : maker.images) maker.add_image(*image);
        out.cpu = maker.write();
        return true;
    } catch (const Refused &refused) {
        error = refused.why;
        return false;
    }
}
