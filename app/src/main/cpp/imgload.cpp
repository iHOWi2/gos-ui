// PNG / JPEG decoding for the background picture of the demo. Uses stb_image.
#include "imgload.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace
{

// 2x2 box filter. Colours are weighted by alpha so transparent pixels do not darken the edges.
void Halve(DecodedImage& im)
{
    const int nw = im.w / 2, nh = im.h / 2;
    std::vector<unsigned char> dst((size_t)nw * nh * 4);
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++)
        {
            unsigned sum[3] = { 0, 0, 0 }, wsum[3] = { 0, 0, 0 }, asum = 0;
            for (int k = 0; k < 4; k++)
            {
                const unsigned char* s = &im.rgba[((size_t)(y * 2 + (k >> 1)) * im.w + (x * 2 + (k & 1))) * 4];
                asum += s[3];
                for (int c = 0; c < 3; c++)
                {
                    sum[c] += s[c];
                    wsum[c] += (unsigned)s[c] * s[3];
                }
            }
            unsigned char* d = &dst[((size_t)y * nw + x) * 4];
            for (int c = 0; c < 3; c++)
                d[c] = (unsigned char)(asum ? wsum[c] / asum : sum[c] / 4);
            d[3] = (unsigned char)(asum / 4);
        }
    im.rgba.swap(dst);
    im.w = nw;
    im.h = nh;
}

// Copies the colour of the nearest visible pixels into fully transparent ones.
// Without this, bilinear filtering pulls the hidden colour (usually white) into the outline.
void BleedAlpha(DecodedImage& im, int passes)
{
    const int w = im.w, h = im.h;
    std::vector<unsigned char> filled((size_t)w * h), next;
    for (size_t i = 0; i < filled.size(); i++)
        filled[i] = im.rgba[i * 4 + 3] > 0 ? 1 : 0;
    for (int pass = 0; pass < passes; pass++)
    {
        next = filled;
        bool changed = false;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
            {
                const size_t i = (size_t)y * w + x;
                if (filled[i])
                    continue;
                unsigned sum[3] = { 0, 0, 0 }, cnt = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h)
                            continue;
                        const size_t j = (size_t)yy * w + xx;
                        if (!filled[j])
                            continue;
                        for (int c = 0; c < 3; c++)
                            sum[c] += im.rgba[j * 4 + c];
                        cnt++;
                    }
                if (!cnt)
                    continue;
                for (int c = 0; c < 3; c++)
                    im.rgba[i * 4 + c] = (unsigned char)(sum[c] / cnt);
                next[i] = 1;
                changed = true;
            }
        filled.swap(next);
        if (!changed)
            break;
    }
}

} // namespace

bool DecodeImage(const unsigned char* data, int size, DecodedImage& out, int maxDim)
{
    out = DecodedImage();
    if (!data || size <= 0)
        return false;
    int w = 0, h = 0, comp = 0;
    unsigned char* px = stbi_load_from_memory(data, size, &w, &h, &comp, 4);
    if (!px)
        return false;
    if (w <= 0 || h <= 0)
    {
        stbi_image_free(px);
        return false;
    }
    out.w = w;
    out.h = h;
    out.hasAlpha = (comp == 2 || comp == 4);
    out.rgba.assign(px, px + (size_t)w * h * 4);
    stbi_image_free(px);

    while ((out.w > maxDim || out.h > maxDim) && out.w >= 2 && out.h >= 2)
        Halve(out);
    if (out.hasAlpha)
        BleedAlpha(out, 6);
    return true;
}
