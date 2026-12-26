// Sound in a fifth of its size: the Quite OK Audio format (Dominic Szablewski, 2023; qoaformat.org, the specification is CC0).
// Every sample is guessed from the four before it, and 3 bits say how far off the guess was. Whole numbers only, and so
// cheap to read that the mixer does it while it plays.
//   A file: 8 bytes, then frames of 256 slices for each channel. A frame begins with 8 bytes and the state of each channel, so
//   one can begin to read at every frame. A slice is 8 bytes and has 20 samples. The slices of the channels take turns.
#ifndef QGE_QOA_H
#define QGE_QOA_H
#include "base/base.h"

enum { QOA_SLICE = 20, QOA_FRAME = 256 * QOA_SLICE, QOA_CHANNELS = 2 };

size_t qoa_bytes(uint32_t frames, uint32_t channels);      // of the whole file, for frames of samples in 1 or 2 channels at 48 kHz
void   qoa_encode(const int16_t *samples, uint32_t frames, uint32_t channels, uint8_t *out);      // channels side by side; out: qoa_bytes

// Reads slices in any order, fastest one after the other. Set it to zeros first. Any bytes are safe input, as long as there are qoa_bytes of them.
typedef struct {
    uint32_t next;                                         // the slice that `past` and `weight` are ready for
    bool     ready;
    int32_t  past[QOA_CHANNELS][4], weight[QOA_CHANNELS][4];
} QoaReader;
void   qoa_slice(QoaReader *r, const uint8_t *file, uint32_t channels, uint32_t slice, int16_t out[QOA_SLICE][2]);     // one channel goes to both ears
#endif
