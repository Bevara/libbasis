/*
 *  Decodes a Basis Universal texture - a .ktx2 file holding Basis data, or a
 *  .basis file - to 8-bit RGB, through Binomial's transcoder.
 *
 *  This file is the only one that sees the transcoder's C++ headers; the GPAC
 *  side (dec_basis.c) sees only this small C API, with no borrowed types.
 *
 *  What is decoded: the first image of the file - mipmap level 0, layer 0,
 *  face 0 - which is the full-resolution picture of a texture, the first
 *  slice of an array, the +X face of a cube map, the first frame of a
 *  sequence. LDR textures come out as their texels are stored, alpha
 *  dropped. HDR textures (UASTC HDR, ASTC HDR) are shown as an image viewer
 *  shows them at exposure 0: linear values clamped to [0, 1], then the sRGB
 *  curve, as the OpenEXR filter does.
 */

#ifndef _BASIS_DECODE_H_
#define _BASIS_DECODE_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
	unsigned char *rgb;      /* width * height * 3, top row first */
	unsigned int width, height;
	unsigned int levels, layers, faces;
	int hdr;                 /* 1 for UASTC HDR / ASTC HDR */
	int alpha;               /* the texture had alpha, which was dropped */
	const char *container;   /* "KTX2" or ".basis" */
	char format[32];         /* "ETC1S", "UASTC LDR 4x4", "XUASTC LDR 6x6", ... */
} basis_picture;

#define BASIS_OK              0
#define BASIS_ERR_MEMORY     -1
#define BASIS_ERR_BITSTREAM  -2   /* not a Basis file, or a damaged one */
#define BASIS_ERR_NOT_BASIS  -3   /* a KTX2 file whose texels are not Basis data */
#define BASIS_ERR_DECODE     -4   /* the transcoder refused the data */

/* Decodes data; on success fills *pic (release with basis_picture_free). On
 * failure writes a short reason into msg. */
int basis_decode(const unsigned char *data, size_t size, basis_picture *pic, char *msg, size_t msg_size);

void basis_picture_free(basis_picture *pic);

/* For checking the decoder against an independent one: transcodes the same
 * image to the transcoder's raw block format fmt (a basist::
 * transcoder_texture_format value) into a malloc()'d buffer, or, for the
 * uncompressed formats, to pixels. flags are basist decode flags. */
int basis_transcode_raw(const unsigned char *data, size_t size, int fmt, unsigned int flags,
                        unsigned char **out, size_t *out_size, unsigned int *width, unsigned int *height,
                        unsigned int *block_w, unsigned int *block_h);

#ifdef __cplusplus
}
#endif

#endif
