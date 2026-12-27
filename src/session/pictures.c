// The images of a project for papers and qge.draw_image: all of them in one texture of up to eight layers, each in several sizes. Like art.c this is no part
// of the simulation: it sees files and the clock through platform.h, and no rule hears of it.
#include "session/room.h"
#include <math.h>
#include <string.h>

enum { IMAGES = 1024, SIZES = 6, SMALLEST = 16, SIDE_MAX = 4096, LAYERS_MAX = 8, NAMES = 128 * 1024, PATH = 1024, SAID = 64, ASKED = 8 };
static const uint64_t LOOK_EVERY_NS = 500000000;
static const char ENDING[] = ".blob";

typedef struct {
    char     name[ASSET_NAME];
    int64_t  bytes;                                                 // of its file; -1 = it cannot be used
    uint64_t mtime_ns;                                              // just before it was read, so whatever is written later is seen
    uint32_t w, h, columns, rows;                                   // of one picture in full size
    uint32_t first, count;                                          // of its sizes, so many are in the texture. count 0 = none
    struct { uint16_t x, y, w, h, layer; } size[SIZES];                    // where each begins, and how large one picture is there. Each is half the one before
} Image;

struct Pictures {
    void   (*log)(const char *text);
    bool     keep, ready;                                           // ready: they were loaded once
    char     folder[PATH];                                          // of the images, without '/' at the end
    char     project[PATH];                                         // project.qge, "" = none
    char     names[NAMES], new_names[NAMES];
    uint32_t count;
    Image    images[IMAGES];                                        // by name
    uint8_t *texels;                                                // side x side x layers, only with keep
    uint32_t side, layers, layers_max;                              // more than one layer only when the side is SIDE_MAX
    uint32_t said[SAID], said_count;
    // looking for changes, a few files at a time
    int32_t  list_request, asked[ASKED];                            // -1 = none
    uint32_t asked_image[ASKED];                                    // about which image
    bool     changed;                                               // they are loaded anew once the last of these is answered
    uint32_t looked;                                                // so many images were asked about since the list came
    uint64_t looked_ns;
};

size_t pictures_bytes(void) { return sizeof(Pictures) + 64; }

static bool join(char out[PATH], const char *a, const char *b, const char *c) {
    const size_t na = strlen(a), nb = strlen(b), nc = strlen(c);
    if (na + nb + nc >= PATH) return false;
    memcpy(out, a, na), memcpy(out + na, b, nb), memcpy(out + na + nb, c, nc + 1);
    return true;
}
static void say(const Pictures *p, const char *a, const char *b, const char *c) {
    char text[PATH];
    if (p->log && join(text, a, b, c)) p->log(text);
}

Pictures *pictures_open(Arena *a, const char *cooked_folder, bool keep, void (*log)(const char *text)) {
    Pictures *p = arena_push_zero(a, sizeof *p, 16);
    char folder[PATH];
    const size_t n = strlen(cooked_folder);
    if (!p || !join(folder, cooked_folder, n && cooked_folder[n - 1] != '/' ? "/" : "", "") || !join(p->folder, folder, "images", "")) return NULL;
    if (!art_project(folder, p->project, sizeof p->project)) p->project[0] = 0;
    p->log = log, p->keep = keep, p->list_request = -1, p->layers_max = LAYERS_MAX;
    for (int i = 0; i < ASKED; i++) p->asked[i] = -1;
    return p;
}

// ---- which there are ----
static bool square_texels(const Pictures *p) {                      // `images = square` in project.qge
    static char text[64 * 1024];
    const int64_t bytes = p->project[0] ? plat_read_file(p->project, text, sizeof text) : -1;
    const char *at = text;
    bool square = false;
    for (TextLine l = {0}; bytes > 0 && text_line(&at, text + bytes, &l);)
        if (l.key && text_is(l.key, l.key_bytes, "images")) square = text_is(l.value, l.value_bytes, "square");
    return square;
}

static bool path_of(const Pictures *p, const Image *i, char path[PATH]) {
    char file[ASSET_NAME + 8];
    const size_t n = strlen(i->name);
    memcpy(file, i->name, n), memcpy(file + n, ENDING, sizeof ENDING);
    return join(path, p->folder, "/", file);
}

static void take_names(Pictures *p) {
    p->count = 0;
    if (plat_list_files(p->folder, ENDING, p->names, sizeof p->names) < 0) p->names[0] = 0;       // most games have no such folder
    for (const char *at = p->names, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        const size_t bytes = (size_t)(end - at) - (sizeof ENDING - 1);
        if (bytes == 0 || bytes >= ASSET_NAME) continue;
        if (p->count == IMAGES) {
            say(p, "qge: papers and the screen know only the first 1024 images", "", "");
            break;
        }
        Image *i = &p->images[p->count++];
        *i = (Image){.bytes = -1};
        memcpy(i->name, at, bytes);
    }
}

static const ImageBlob *read_image(const Pictures *p, Image *i, void *buffer, size_t cap) {       // NULL: it cannot be used
    char path[PATH];
    const int64_t bytes = path_of(p, i, path) ? plat_read_file(path, buffer, cap) : -1;
    if (bytes < 0 || !blob_valid(buffer, (size_t)bytes, BLOB_IMAGE)) return NULL;
    return (const ImageBlob *)((const BlobHeader *)buffer + 1);
}

// ---- where each goes ----
static uint32_t half(uint32_t n) { return (n + 1) / 2; }
static void sizes_of(Image *i, const ImageBlob *blob) {
    i->columns = blob->columns, i->rows = blob->rows;
    i->w = blob->width / blob->columns, i->h = blob->height / blob->rows;
    i->first = 0;
    uint32_t w = i->w, h = i->h;
    for (i->count = 0; i->count < SIZES; w = half(w), h = half(h)) {
        i->size[i->count].w = (uint16_t)w, i->size[i->count].h = (uint16_t)h;
        i->count++;
        const bool fits = w * i->columns <= SIDE_MAX && h * i->rows <= SIDE_MAX;       // a long thin one gets even smaller until it does
        if (fits && (w <= SMALLEST || h <= SMALLEST)) break;
    }
    while (i->first + 1 < i->count && ((uint32_t)i->size[i->first].w * i->columns > SIDE_MAX || (uint32_t)i->size[i->first].h * i->rows > SIDE_MAX)) i->first++;
}

typedef struct { uint16_t image, size; uint32_t w, h; } Piece;
static bool before(const Piece *a, const Piece *b) {                // the high ones first, then by name, so that every start gives the same texture
    if (a->h != b->h) return a->h > b->h;
    if (a->w != b->w) return a->w > b->w;
    return a->image != b->image ? a->image < b->image : a->size < b->size;
}
static void sort_pieces(Piece *all, uint32_t n) {                   // Shell's way: no memory, and quick enough for six thousand
    uint32_t gap = 1;
    while (gap < n / 3) gap = gap * 3 + 1;
    for (; gap > 0; gap /= 3)
        for (uint32_t i = gap; i < n; i++) {
            const Piece one = all[i];
            uint32_t to = i;
            for (; to >= gap && before(&one, &all[to - gap]); to -= gap) all[to] = all[to - gap];
            all[to] = one;
        }
}
static uint32_t pieces_of(const Pictures *p, Piece *out) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < p->count; i++)
        for (uint32_t k = p->images[i].first; k < p->images[i].count; k++) {
            const Image *it = &p->images[i];
            out[n++] = (Piece){(uint16_t)i, (uint16_t)k, (uint32_t)it->size[k].w * it->columns, (uint32_t)it->size[k].h * it->rows};
        }
    sort_pieces(out, n);
    return n;
}
// Each on the first shelf that still has room beside the others; else on a new one, in the first layer that has room below. As the
// high ones come first, every shelf is high enough. Returns how many layers that takes, 0 = more than there may be.
static uint32_t lay_out(Pictures *p, const Piece *pieces, uint32_t count, uint32_t side, uint32_t layers) {
    static struct { uint16_t x, y, layer; } shelves[LAYERS_MAX * SIDE_MAX];         // none is lower than one texel
    uint32_t shelf_count = 0, used[LAYERS_MAX] = {0}, most = 1;
    for (uint32_t i = 0; i < count; i++) {
        const Piece *one = &pieces[i];
        uint32_t at = 0, layer = 0;
        while (at < shelf_count && one->w > side - shelves[at].x) at++;
        if (at == shelf_count) {
            while (layer < layers && one->h > side - used[layer]) layer++;
            if (layer == layers || one->w > side) return 0;
            shelves[shelf_count].x = 0, shelves[shelf_count].y = (uint16_t)used[layer], shelves[shelf_count].layer = (uint16_t)layer;
            shelf_count++;
            used[layer] += one->h;
            if (layer + 1 > most) most = layer + 1;
        }
        Image *it = &p->images[one->image];
        it->size[one->size].x = shelves[at].x, it->size[one->size].y = shelves[at].y, it->size[one->size].layer = shelves[at].layer;
        shelves[at].x = (uint16_t)(shelves[at].x + one->w);
    }
    return most;
}
static void give_up(const Pictures *p, Image *i) {
    say(p, "qge: images/", i->name, " cannot be drawn: it is so long or wide that papers and the screen have no room for it. A pink box is there");
    i->count = 0;
}
static void find_places(Pictures *p, Piece *pieces) {               // and the side and the layers
    bool softer = false;
    for (;;) {
        const uint32_t count = pieces_of(p, pieces);
        uint64_t area = 0;
        for (uint32_t i = 0; i < count; i++) area += (uint64_t)pieces[i].w * pieces[i].h;
        for (p->side = 64; p->side <= SIDE_MAX; p->side *= 2) {
            const uint32_t layers = p->side == SIDE_MAX ? p->layers_max : 1;
            if (area <= (uint64_t)p->side * p->side * layers && (p->layers = lay_out(p, pieces, count, p->side, layers)) != 0) {
                if (softer) say(p, "qge: the images together are larger than papers and the screen have room for, so the largest are drawn a little softer there", "", "");
                return;
            }
        }
        Image *largest = NULL;                                      // it does without its largest size
        uint64_t most = 0;
        for (uint32_t i = 0; i < p->count; i++) {
            Image *it = &p->images[i];
            const uint64_t texels = it->first + 1 < it->count ? (uint64_t)it->size[it->first].w * it->size[it->first].h * it->columns * it->rows : 0;
            if (texels > most) most = texels, largest = it;
        }
        if (!largest) {                                             // only long thin ones and sheets of tiny pictures come here: the largest stays out, the others do not suffer
            for (uint32_t i = 0; i < p->count; i++) {
                Image *it = &p->images[i];
                const uint64_t texels = it->count ? (uint64_t)it->size[it->first].w * it->size[it->first].h * it->columns * it->rows : 0;
                if (texels > most) most = texels, largest = it;
            }
            if (!largest) { p->side = 64, p->layers = 1; return; }
            give_up(p, largest);
            continue;
        }
        largest->first++;
        softer = true;
    }
}

// ---- the texels ----
static void halve(const uint8_t *from, uint32_t w, uint32_t h, uint32_t columns, uint32_t rows, uint8_t *to) {             // each picture of a sheet by itself, or they would run into each other
    const uint32_t small_w = half(w), small_h = half(h), stride = w * columns, small_stride = small_w * columns;
    for (uint32_t y = 0; y < small_h * rows; y++)
        for (uint32_t x = 0; x < small_stride; x++) {
            const uint32_t cx = x / small_w, cy = y / small_h, in_x = x % small_w * 2, in_y = y % small_h * 2;
            uint32_t sum[4] = {0};
            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t fx = in_x + (k & 1) < w ? in_x + (k & 1) : w - 1, fy = in_y + (k >> 1) < h ? in_y + (k >> 1) : h - 1;
                const uint8_t *t = from + ((size_t)(cy * h + fy) * stride + cx * w + fx) * 4;
                for (int c = 0; c < 3; c++) sum[c] += t[c] * t[3];
                sum[3] += t[3];
            }
            uint8_t *t = to + ((size_t)y * small_stride + x) * 4;
            for (int c = 0; c < 3; c++) t[c] = (uint8_t)(sum[3] ? (sum[c] + sum[3] / 2) / sum[3] : 0);
            t[3] = (uint8_t)((sum[3] + 2) / 4);
        }
}

static void put(const Pictures *p, const Image *i, const uint8_t *texels, uint8_t *spare, uint8_t *sheet) {     // spare: as large as the texels, twice
    uint8_t *next = spare;
    for (uint32_t k = 0; k < i->count; k++) {
        const uint32_t w = (uint32_t)i->size[k].w * i->columns, h = (uint32_t)i->size[k].h * i->rows;
        for (uint32_t y = 0; k >= i->first && y < h; y++)
            memcpy(sheet + (((size_t)i->size[k].layer * p->side + i->size[k].y + y) * p->side + i->size[k].x) * 4, texels + (size_t)y * w * 4, (size_t)w * 4);
        if (k + 1 == i->count) break;
        halve(texels, i->size[k].w, i->size[k].h, i->columns, i->rows, next);
        texels = next;
        next += (size_t)i->size[k + 1].w * i->columns * i->size[k + 1].h * i->rows * 4;
    }
}

static void load(Pictures *p) {
    size_t largest = 0;
    char path[PATH];
    take_names(p);
    for (uint32_t i = 0; i < p->count; i++) {
        const int64_t bytes = path_of(p, &p->images[i], path) ? plat_file_time(path, &p->images[i].mtime_ns) : -1;
        p->images[i].bytes = bytes;
        if (bytes > (int64_t)largest) largest = (size_t)bytes;
    }
    // Two times over all files: first how large they are, then what is in them. Holding all of them at once could take a gigabyte.
    uint8_t *buffer = plat_allocate(largest + 64), *spare = NULL, *sheet = NULL;
    Piece *pieces = plat_allocate(IMAGES * SIZES * sizeof *pieces);
    if (buffer && pieces) {
        for (uint32_t i = 0; i < p->count; i++) {
            const ImageBlob *blob = read_image(p, &p->images[i], buffer, largest);
            if (blob) {
                sizes_of(&p->images[i], blob);
                const Image *it = &p->images[i];
                if ((uint32_t)it->size[it->first].w * it->columns > SIDE_MAX || (uint32_t)it->size[it->first].h * it->rows > SIDE_MAX) give_up(p, &p->images[i]);
            } else say(p, "qge: images/", p->images[i].name, " cannot be used: it is damaged, or cooked by another version of QGE");
        }
        find_places(p, pieces);
        spare = plat_allocate(2 * largest + 1024);
        sheet = plat_allocate((size_t)p->side * p->side * p->layers * 4);
    }
    for (uint32_t i = 0; spare && sheet && i < p->count; i++) {
        Image *it = &p->images[i];
        const uint32_t w = it->w, h = it->h;
        const ImageBlob *blob = it->count ? read_image(p, it, buffer, largest) : NULL;
        if (blob && blob->width / blob->columns == w && blob->height / blob->rows == h && blob->columns == it->columns)          // else it was written anew right now, and the next look sees it
            put(p, it, buffer + ((const BlobHeader *)buffer)->gpu_offset, spare, sheet);
    }
    const bool ok = spare && sheet && draw2d_sheet(sheet, p->side, p->layers, square_texels(p));
    if (!ok) {
        say(p, "qge: there is not enough memory for the images on papers and on the screen", "", "");
        for (uint32_t i = 0; i < p->count; i++) p->images[i].count = 0;
    }
    plat_free(buffer), plat_free(spare), plat_free(pieces), plat_free(p->texels);
    p->texels = NULL;
    if (p->keep && ok) p->texels = sheet;
    else plat_free(sheet);
    p->ready = true;
    p->said_count = 0;                                              // what was missing may be there now
}

// ---- looking again ----
static bool look(Pictures *p) {                                     // true: something is not as it was, and nobody waits for an answer
    const uint64_t now = plat_now_ns();
    bool busy = false;
    for (int k = 0; k < ASKED; k++) {
        if (p->asked[k] < 0) continue;
        const FileResult r = plat_file_poll(p->asked[k]);
        if (r.state == FILE_PENDING) { busy = true; continue; }
        Image *i = &p->images[p->asked_image[k]];
        p->asked[k] = -1;
        if (r.state != FILE_DONE) continue;                         // it goes away, or somebody writes it: the next look knows more
        p->changed |= r.bytes != i->bytes || r.mtime_ns != i->mtime_ns;
    }
    if (p->list_request >= 0) {
        const FileState state = plat_file_poll(p->list_request).state;
        if (state == FILE_PENDING) return false;
        p->list_request = -1;
        if (state != FILE_DONE) p->new_names[0] = 0;
        p->looked = 0;
        p->changed |= strcmp(p->names, p->new_names) != 0;
    }
    if (busy || p->changed) return !busy;
    for (int k = 0; k < ASKED && p->looked < p->count; k++) {
        char path[PATH];
        const int32_t request = path_of(p, &p->images[p->looked], path) ? plat_file_stat(path) : -1;
        if (request < 0) return false;                              // the queue is full
        p->asked[k] = request, p->asked_image[k] = p->looked++;
        busy = true;
    }
    if (!busy && now - p->looked_ns >= LOOK_EVERY_NS) p->list_request = plat_file_list(p->folder, ENDING, p->new_names, sizeof p->new_names), p->looked_ns = now;
    return false;
}

bool pictures_update(Pictures *p, bool wanted, bool watch) {
    if (!p || (!p->ready && !wanted)) return false;
    if (p->ready && (!watch || !look(p))) return false;
    load(p);
    p->changed = false;
    p->looked = p->count;
    p->looked_ns = plat_now_ns();
    return true;
}

void pictures_layers(Pictures *p, uint32_t most) { p->layers_max = most; }

void pictures_close(Pictures *p) {
    if (!p) return;
    plat_free(p->texels);
    p->texels = NULL;
}

bool pictures_sources(const Pictures *p, DrawSources *out) {
    if (!p || !p->texels) return false;
    out->sprites = p->texels;
    out->sprite_w = out->sprite_h = p->side;
    out->sprite_layers = p->layers;
    return true;
}

const char *pictures_name(const Pictures *p, uint32_t nth, uint32_t *w, uint32_t *h) {
    for (uint32_t i = 0; p && i < p->count; i++) {
        if (!p->images[i].count || nth--) continue;
        if (w) *w = p->images[i].w;
        if (h) *h = p->images[i].h;
        return p->images[i].name;
    }
    return NULL;
}

// ---- for session_draw ----
static const Image *find(const Pictures *p, const char *name) {
    uint32_t low = 0, high = p->count;
    while (low < high) {                                            // the list of the files is sorted by bytes, with their ending; so close enough to where it is
        const uint32_t mid = (low + high) / 2;
        const int order = strcmp(p->images[mid].name, name);
        if (order == 0) return &p->images[mid];
        if (order < 0) low = mid + 1;
        else high = mid;
    }
    for (uint32_t i = 0; i < p->count; i++)
        if (strcmp(p->images[i].name, name) == 0) return &p->images[i];
    return NULL;
}

static bool first_time(Pictures *p, const char *name) {             // each is said once
    const uint32_t key = hash_name(name);
    for (uint32_t i = 0; i < p->said_count; i++)
        if (p->said[i] == key) return false;
    if (p->said_count == SAID) return false;
    p->said[p->said_count++] = key;
    return true;
}
static void missing(Pictures *p, const char *name) {
    if (first_time(p, name)) say(p, "qge: there is no image '", name, "' in assets/images, or it was not cooked yet. A pink box with its name is there");
}
static void too_fine(Pictures *p, const char *name) {
    if (first_time(p, name)) say(p, "qge: the image '", name, "' has fewer pixels than the columns and rows it is to be cut into. A pink box with its name is there");
}

bool pictures_find(Pictures *p, const char *name, int32_t frame, int32_t columns, int32_t rows, float pixels, bool flip, PictureCut *out) {
    if (!p || !p->ready) return false;                              // not ready: for one frame, nobody knew that this game wants images
    const Image *i = find(p, name);
    if (!i || !i->count) {
        missing(p, name);
        return false;
    }
    // Other columns than the file says cut the whole image anew.
    const uint32_t across = columns ? (uint32_t)columns : i->columns, down = columns ? (uint32_t)rows : i->rows;
    if (across > i->w * i->columns || down > i->h * i->rows) {
        too_fine(p, name);
        return false;
    }
    const float full = (float)(i->w * i->columns) / (float)across;
    uint32_t k = 0;
    while (k + 1 < i->count && pixels * (float)(2u << k) <= full && (uint32_t)i->size[k + 1].w * i->columns >= across && (uint32_t)i->size[k + 1].h * i->rows >= down) k++;       // never fewer texels than pixels
    if (k < i->first) k = i->first;
    const uint32_t whole_w = (uint32_t)i->size[k].w * i->columns, whole_h = (uint32_t)i->size[k].h * i->rows, n = (uint32_t)frame % (across * down);
    const uint32_t cx = n % across, cy = n / across;
    const uint16_t left = (uint16_t)(i->size[k].x + whole_w * cx / across), right = (uint16_t)(i->size[k].x + whole_w * (cx + 1) / across);
    const uint16_t top = (uint16_t)(i->size[k].y + whole_h * cy / down), bottom = (uint16_t)(i->size[k].y + whole_h * (cy + 1) / down);
    *out = (PictureCut){.uv = {flip ? right : left, top, flip ? left : right, bottom}, .layer = i->size[k].layer, .w = i->w * i->columns / across, .h = i->h * i->rows / down};
    return true;
}
