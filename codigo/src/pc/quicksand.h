#ifndef QUICKSAND_H
#define QUICKSAND_H

#include <stdint.h>

// Quicksand looks like the sand around it, so the renderer needs to know where it is
enum QuicksandKind {
    QUICKSAND_NONE,
    QUICKSAND_STILL,  // Flat ground
    QUICKSAND_PIT,    // Flows to the middle, which is at the origin of the model
    QUICKSAND_SLOPE,  // Flows along x of the texture
    QUICKSAND_STREAM, // Not dangerous: the sand that the player can ride on in the pyramid
};

// For a triangle and the texture it is drawn with. The positions are those of the model.
enum QuicksandKind quicksand_kind(const int16_t *const p[3], const uint8_t *texture);

#endif
