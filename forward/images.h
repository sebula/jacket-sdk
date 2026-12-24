/* images.h: several GPU images in one, the SDK's own format (built by bin/jacket-cc, embedded by clang where
   it would put one image). The forwarder's __cudaRegisterFatBinary hands NVIDIA's runtime the one for the card:
   machine code for its exact architecture ("a" variants run only there), else for its generation (same major,
   lower or equal minor), else PTX of the highest architecture at or below it, which the driver compiles. Images are
   compressed (as nvcc's are: llama.cpp's GPU code is 1.5 GB for six generations otherwise); only the chosen one
   is inflated. */
#ifndef JACKET_IMAGES_H
#define JACKET_IMAGES_H
#include <stdint.h>
#define JK_IMAGES_MAGIC "JKIMAGES"
enum { JK_CUBIN = 0, JK_CUBIN_EXACT = 1, JK_PTX = 2 };
struct jk_image { uint32_t arch, kind; uint64_t off, size, usize; };   /* arch: major * 10 + minor; off from the
                                       start; usize != size: zlib-compressed, usize once inflated */
#define JK_IMAGES_VERSION 1   /* as the table's (table.h): the forwarder takes every version up to its own */
struct jk_images { char magic[8]; uint32_t n, version; struct jk_image e[]; };
/* the image for cards of compute capability arch (0: unknown, or cards that differ): its index, or -1 */
static inline int jk_pick(const struct jk_images *im, int arch) {
    int best = -1;
    for (uint32_t i = 0; i < im->n; i++) {   /* machine code: exact, else the generation's highest that fits */
        const struct jk_image *e = &im->e[i];
        if (e->kind == JK_PTX || e->arch / 10 != arch / 10 || e->arch > (uint32_t)arch || (e->kind == JK_CUBIN_EXACT && e->arch != (uint32_t)arch)) continue;
        if (best < 0 || e->arch > im->e[best].arch || (e->arch == im->e[best].arch && e->kind == JK_CUBIN_EXACT)) best = (int)i;
    }
    if (best < 0)   /* PTX: the highest at or below the card (the lowest if the card is unknown) */
        for (uint32_t i = 0; i < im->n; i++) {
            const struct jk_image *e = &im->e[i];
            if (e->kind != JK_PTX || (arch && e->arch > (uint32_t)arch)) continue;
            if (best < 0 || (arch ? e->arch > im->e[best].arch : e->arch < im->e[best].arch)) best = (int)i;
        }
    return best;
}
#endif
