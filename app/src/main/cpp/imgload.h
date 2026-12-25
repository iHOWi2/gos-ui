// PNG / JPEG decoding for the background picture of the demo. Uses stb_image.
#pragma once
#include <vector>

struct DecodedImage
{
    int w = 0, h = 0;
    bool hasAlpha = false;
    std::vector<unsigned char> rgba;    // w * h * 4, straight alpha
};

// Decodes a PNG or JPEG file held in memory. Images larger than maxDim are halved until they fit.
// Returns false when the data is not a readable image.
bool DecodeImage(const unsigned char* data, int size, DecodedImage& out, int maxDim);
