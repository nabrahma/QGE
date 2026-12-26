// A cooked model: tools/cook writes it from a .glb, draw3d reads it after checking every number in it.
// One file is one model: any number of parts, at most one skeleton, any number of clips.
// Offsets are bytes from the start of ModelBlob. y is up, one unit is a metre, the model looks along +z.
//
// tools/cook/model.cpp: a part is everything with one material. What was animated without a skeleton has joints all the same.
// To place a corner: sum of weight / 255 * place of joint * inverse_bind * position, where the place of a joint is its parent's
// place * its own position, rotation and scale, from ModelJoint at rest or from ModelPose in a clip.
#ifndef QGE_MODEL_BLOB_H
#define QGE_MODEL_BLOB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    MODEL_VERSION = 3,
    MODEL_MAX_VERTICES = 262144, MODEL_MAX_INDICES = 1048576, MODEL_MAX_PARTS = 32, MODEL_MAX_IMAGES = 16, MODEL_MAX_IMAGE_SIZE = 2048,
    MODEL_MAX_JOINTS = 64, MODEL_MAX_CLIPS = 64, MODEL_MAX_FRAMES = 3600, MODEL_CLIP_HZ = 30,
    MODEL_NAME = 32,                      // bytes with the zero; longer names are cut by cook, with a warning
};
enum { MODEL_CUTOUT = 1, MODEL_TWO_SIDED = 2, MODEL_UNLIT = 4 };   // ModelPart.flags

typedef struct {
    float    position[3];
    int8_t   normal[4];                   // -127 to 127, the fourth is 0
    float    uv[2];
    uint8_t  joints[4], weights[4];       // the weights add up to 255; without a skeleton all are 0
    uint32_t color;                       // R in the low byte, multiplies the part's colour
    uint16_t light_uv[2];                 // on the picture of baked light, 65535 = 1
} ModelVertex;

typedef struct {
    uint32_t first_index, index_count;
    float    color[4], glow[3];           // linear light; glow is added and may be brighter than 1
    int32_t  image;                       // -1 = none
    int32_t  light;                       // the picture of the light that was baked in Blender, -1 = none. Then `glow` is its strength and nothing glows
    uint32_t flags;
    char     name[MODEL_NAME];            // of the material
} ModelPart;

typedef struct {
    uint32_t width, height;
    uint32_t pixels;                      // offset of RGBA8, sRGB, not premultiplied; or of packed_bytes of BC7 as in ImageBlob, premultiplied when a part cuts it out
    uint32_t packed;                      // 1 = BC7
    uint32_t key[2];                      // of the content: models with the same picture share it on the GPU. 0 0 = nobody shares it
} ModelImage;

typedef struct {
    int32_t parent;                       // -1 = root; always smaller than its own number
    float   inverse_bind[12];             // three rows of four
    float   position[3], rotation[4], scale[3];   // at rest, relative to the parent; quaternion x y z w. cook writes a scale of 1, or 0 for what is hidden
    char    name[MODEL_NAME];
} ModelJoint;

typedef struct {                          // one joint in one frame, relative to the parent
    float   position[3];
    int16_t rotation[4];                  // quaternion x y z w, 32767 = 1
    float   scale;
} ModelPose;

typedef struct {
    char     name[MODEL_NAME];
    uint32_t frames;                      // at MODEL_CLIP_HZ; the last one is where a loop meets the first
    uint32_t poses;                       // offset of ModelPose[frames][joint_count]
} ModelClip;

typedef struct {
    uint32_t version, vertex_count, index_count, part_count, image_count, joint_count, clip_count;
    uint32_t vertices, indices, parts, images, joints, clips;     // offsets; indices are uint32_t
    float    low[3], high[3];             // the box around the model at rest
} ModelBlob;

bool model_valid(const void *model, size_t bytes);   // `bytes` from the start of ModelBlob. Any bytes are safe input at an address that is a multiple of 4

_Static_assert(sizeof(ModelVertex) == 40, "ModelVertex");
_Static_assert(sizeof(ModelPart) == 80, "ModelPart");
_Static_assert(sizeof(ModelJoint) == 124, "ModelJoint");
_Static_assert(sizeof(ModelPose) == 24, "ModelPose");
_Static_assert(sizeof(ModelClip) == 40, "ModelClip");
_Static_assert(sizeof(ModelBlob) == 76, "ModelBlob");
#endif
