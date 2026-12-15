/*
 *  Basis Universal decoding for the player's libbasis filter - see
 *  basis_decode.h.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "basisu/basisu_transcoder.h"
#include "basis_decode.h"

using namespace basist;

static void set_msg(char *msg, size_t n, const char *text)
{
	if (msg && n)
	{
		strncpy(msg, text, n - 1);
		msg[n - 1] = 0;
	}
}

static const char *format_name(basis_tex_format f)
{
	switch (f)
	{
	case basis_tex_format::cETC1S: return "ETC1S";
	case basis_tex_format::cUASTC_LDR_4x4: return "UASTC LDR 4x4";
	case basis_tex_format::cUASTC_HDR_4x4: return "UASTC HDR 4x4";
	case basis_tex_format::cASTC_HDR_6x6: return "ASTC HDR 6x6";
	case basis_tex_format::cUASTC_HDR_6x6_INTERMEDIATE: return "UASTC HDR 6x6";
	default: break;
	}
	if (basis_tex_format_is_xuastc_ldr(f))
		return "XUASTC LDR %ux%u";
	if (basis_tex_format_is_astc_ldr(f))
		return "ASTC LDR %ux%u";
	if (basis_tex_format_is_xubc7(f))
		return "XUBC7";
	return "Basis";
}

static int is_ktx2(const unsigned char *d, size_t n)
{
	static const unsigned char magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
	return n >= 12 && !memcmp(d, magic, 12);
}

static int is_basis(const unsigned char *d, size_t n)
{
	/* a .basis file starts with the signature "sB" (0x4273, little-endian) */
	return n >= 2 && d[0] == 's' && d[1] == 'B';
}

/* IEEE half to float */
static float half_to_f32(unsigned short h)
{
	unsigned int s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
	float v;
	if (e == 0)
		v = ldexpf((float)m, -24);
	else if (e == 31)
		v = m ? NAN : INFINITY;
	else
		v = ldexpf((float)(m | 1024), (int)e - 25);
	return s ? -v : v;
}

static unsigned char linear_to_srgb8(double v)
{
	double e;
	if (!(v > 0.0))
		return 0;
	if (v >= 1.0)
		return 255;
	e = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
	return (unsigned char)(e * 255.0 + 0.5);
}

/* One transcoder, whichever the container: the first image to fmt. */
struct source
{
	ktx2_transcoder ktx2;
	basisu_transcoder basis;
	bool is_ktx2;
	const unsigned char *data;
	size_t size;
	unsigned int width, height, levels, layers, faces;
	basis_tex_format format;
	bool alpha;

	int open(const unsigned char *d, size_t n, char *msg, size_t msg_size)
	{
		data = d;
		size = n;
		if (n > 0xFFFFFFFFu)
		{
			set_msg(msg, msg_size, "file too large");
			return BASIS_ERR_BITSTREAM;
		}
		is_ktx2 = ::is_ktx2(d, n);
		if (is_ktx2)
		{
			if (!ktx2.init(d, (uint32_t)n))
			{
				/* init() refuses any KTX2 whose texels are not Basis data:
				 * plain Vulkan formats (RGBA8, BCn, ETC2, ASTC) */
				set_msg(msg, msg_size, "not a Basis Universal KTX2 file (the texels are in a plain Vulkan format)");
				return BASIS_ERR_NOT_BASIS;
			}
			if (!ktx2.start_transcoding())
			{
				set_msg(msg, msg_size, "the transcoder refused the KTX2 data");
				return BASIS_ERR_DECODE;
			}
			width = ktx2.get_width();
			height = ktx2.get_height() ? ktx2.get_height() : 1;
			levels = ktx2.get_levels() ? ktx2.get_levels() : 1;
			layers = ktx2.get_layers() ? ktx2.get_layers() : 1;
			faces = ktx2.get_faces();
			format = ktx2.get_basis_tex_format();
			alpha = ktx2.get_has_alpha() != 0;
			return BASIS_OK;
		}
		if (!is_basis(d, n))
		{
			set_msg(msg, msg_size, "neither a KTX2 nor a .basis file");
			return BASIS_ERR_BITSTREAM;
		}
		if (!basis.validate_header(d, (uint32_t)n))
		{
			set_msg(msg, msg_size, "damaged .basis header");
			return BASIS_ERR_BITSTREAM;
		}
		basisu_file_info fi;
		basisu_image_info ii;
		if (!basis.get_file_info(d, (uint32_t)n, fi) || !basis.get_image_info(d, (uint32_t)n, ii, 0) ||
		    !basis.start_transcoding(d, (uint32_t)n))
		{
			set_msg(msg, msg_size, "the transcoder refused the .basis data");
			return BASIS_ERR_DECODE;
		}
		width = ii.m_orig_width;
		height = ii.m_orig_height;
		levels = ii.m_total_levels;
		layers = fi.m_total_images;
		faces = 1;
		format = fi.m_tex_format;
		alpha = ii.m_alpha_flag;
		return BASIS_OK;
	}

	bool level0(transcoder_texture_format fmt, void *out, uint32_t units, unsigned int flags)
	{
		if (is_ktx2)
			return ktx2.transcode_image_level(0, 0, 0, out, units, fmt, flags);
		return basis.transcode_image_level(data, (uint32_t)size, 0, 0, out, units, fmt, flags);
	}
};

extern "C" int basis_decode(const unsigned char *data, size_t size, basis_picture *pic, char *msg, size_t msg_size)
{
	static bool initialised = false;
	if (!initialised)
	{
		basisu_transcoder_init();
		initialised = true;
	}
	memset(pic, 0, sizeof(*pic));

	source *src = new source();
	int err = src->open(data, size, msg, msg_size);
	if (err)
	{
		delete src;
		return err;
	}
	size_t px = (size_t)src->width * src->height;
	if (!src->width || px > ((size_t)1 << 26))
	{
		delete src;
		set_msg(msg, msg_size, "bad or excessive picture size");
		return BASIS_ERR_BITSTREAM;
	}
	pic->rgb = (unsigned char *)malloc(px * 3);
	if (!pic->rgb)
	{
		delete src;
		return BASIS_ERR_MEMORY;
	}
	pic->hdr = basis_tex_format_is_hdr(src->format);
	if (pic->hdr)
	{
		unsigned short *half = (unsigned short *)malloc(px * 8);
		if (!half || !src->level0(transcoder_texture_format::cTFRGBA_HALF, half, (uint32_t)px, 0))
		{
			free(half);
			free(pic->rgb);
			pic->rgb = NULL;
			delete src;
			set_msg(msg, msg_size, "the transcoder could not decode the HDR texture");
			return half ? BASIS_ERR_DECODE : BASIS_ERR_MEMORY;
		}
		for (size_t i = 0; i < px; i++)
			for (int c = 0; c < 3; c++)
				pic->rgb[i * 3 + c] = linear_to_srgb8(half_to_f32(half[i * 4 + c]));
		free(half);
	}
	else
	{
		unsigned char *rgba = (unsigned char *)malloc(px * 4);
		if (!rgba || !src->level0(transcoder_texture_format::cTFRGBA32, rgba, (uint32_t)px, 0))
		{
			free(rgba);
			free(pic->rgb);
			pic->rgb = NULL;
			delete src;
			set_msg(msg, msg_size, "the transcoder could not decode the texture");
			return rgba ? BASIS_ERR_DECODE : BASIS_ERR_MEMORY;
		}
		for (size_t i = 0; i < px; i++)
			memcpy(pic->rgb + i * 3, rgba + i * 4, 3);
		free(rgba);
	}
	pic->width = src->width;
	pic->height = src->height;
	pic->levels = src->levels;
	pic->layers = src->layers;
	pic->faces = src->faces;
	pic->alpha = src->alpha;
	pic->container = src->is_ktx2 ? "KTX2" : ".basis";
	snprintf(pic->format, sizeof pic->format, format_name(src->format),
	         basis_tex_format_get_block_width(src->format), basis_tex_format_get_block_height(src->format));
	delete src;
	return BASIS_OK;
}

extern "C" void basis_picture_free(basis_picture *pic)
{
	free(pic->rgb);
	pic->rgb = NULL;
}

extern "C" int basis_transcode_raw(const unsigned char *data, size_t size, int fmt, unsigned int flags,
                                   unsigned char **out, size_t *out_size, unsigned int *width, unsigned int *height,
                                   unsigned int *block_w, unsigned int *block_h)
{
	basisu_transcoder_init();
	source *src = new source();
	char msg[128];
	int err = src->open(data, size, msg, sizeof msg);
	if (err)
	{
		delete src;
		return err;
	}
	transcoder_texture_format f = (transcoder_texture_format)fmt;
	uint32_t bw = basis_get_block_width(f), bh = basis_get_block_height(f);
	bool raw = basis_transcoder_format_is_uncompressed(f);
	uint32_t units = raw ? src->width * src->height
	                     : ((src->width + bw - 1) / bw) * ((src->height + bh - 1) / bh);
	size_t bytes = (size_t)units * basis_get_bytes_per_block_or_pixel(f);
	*out = (unsigned char *)malloc(bytes);
	if (!*out || !src->level0(f, *out, units, flags))
	{
		free(*out);
		*out = NULL;
		delete src;
		return BASIS_ERR_DECODE;
	}
	*out_size = bytes;
	*width = src->width;
	*height = src->height;
	*block_w = raw ? 1 : bw;
	*block_h = raw ? 1 : bh;
	delete src;
	return BASIS_OK;
}
