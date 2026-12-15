/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / Basis Universal decoder filter, based on
 *  Binomial's transcoder (https://github.com/BinomialLLC/basis_universal).
 *
 *  Takes a whole .ktx2 or .basis file and outputs one raw RGB frame: the
 *  first image of the texture (mipmap level 0, layer 0, face 0), alpha
 *  dropped; HDR textures are shown at exposure 0, clamped to [0, 1] and
 *  encoded with the sRGB curve. The transcoder calls live in
 *  basis_decode.cpp - see basis_decode.h.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>
#include <stdlib.h>

#include "basis_decode.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;
} GF_BasisDecCtx;

static GF_Err basisdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_BasisDecCtx *ctx = (GF_BasisDecCtx *)gf_filter_get_udta(filter);

	if (is_remove)
	{
		if (ctx->opid)
		{
			gf_filter_pid_remove(ctx->opid);
			ctx->opid = NULL;
		}
		ctx->ipid = NULL;
		return GF_OK;
	}
	if (!gf_filter_pid_check_caps(pid))
		return GF_NOT_SUPPORTED;

	ctx->ipid = pid;
	gf_filter_pid_set_framing_mode(pid, GF_TRUE);

	if (!ctx->opid)
		ctx->opid = gf_filter_pid_new(filter);

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));

	return GF_OK;
}

static GF_Err basisdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck;
	u8 *data, *output;
	u32 size, width, height;
	basis_picture pic;
	char msg[256];
	int res;
	GF_BasisDecCtx *ctx = (GF_BasisDecCtx *)gf_filter_get_udta(filter);

	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = (u8 *)gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return GF_IO_ERR;
	}

	res = basis_decode(data, size, &pic, msg, sizeof(msg));
	gf_filter_pid_drop_packet(ctx->ipid);

	switch (res)
	{
	case BASIS_OK:
		break;
	case BASIS_ERR_MEMORY:
		return GF_OUT_OF_MEM;
	case BASIS_ERR_NOT_BASIS:
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[BasisDec] %s\n", msg));
		return GF_NOT_SUPPORTED;
	default:
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[BasisDec] %s\n", msg));
		return GF_NON_COMPLIANT_BITSTREAM;
	}

	width = pic.width;
	height = pic.height;
	GF_LOG(GF_LOG_INFO, GF_LOG_CODEC, ("[BasisDec] %ux%u %s %s, %u level(s), %u layer(s), %u face(s)%s\n", width, height,
	                                   pic.container, pic.format, pic.levels, pic.layers, pic.faces,
	                                   pic.alpha ? ", alpha dropped" : ""));

	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(height));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(width * 3));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));

	dst_pck = gf_filter_pck_new_alloc(ctx->opid, width * height * 3, &output);
	if (!dst_pck)
	{
		basis_picture_free(&pic);
		return GF_OUT_OF_MEM;
	}
	memcpy(output, pic.rgb, (size_t)width * height * 3);
	basis_picture_free(&pic);

	gf_filter_pck_set_cts(dst_pck, 0);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);

	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

static const char *basisdec_probe_data(const u8 *data, u32 size, GF_FilterProbeScore *score)
{
	static const u8 ktx2[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
	if (size >= 12 && !memcmp(data, ktx2, 12))
	{
		*score = GF_FPROBE_SUPPORTED;
		return "image/ktx2";
	}
	return NULL;
}

static const GF_FilterCapability BasisDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "ktx2|basis"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "image/ktx2|image/x-basis"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
};

GF_FilterRegister BasisDecoderRegister = {
	.name = "basisdec",
	GF_FS_SET_DESCRIPTION("Basis Universal decoder (KTX2, .basis)")
		GF_FS_SET_HELP("This filter decodes Basis Universal textures - KTX2 files holding ETC1S, UASTC, ASTC, XUASTC or XUBC7 data, and .basis files - with Binomial's transcoder. It outputs the full-resolution picture of the first layer and face, alpha dropped; HDR textures are shown as an image viewer does at exposure 0: linear values clamped to [0, 1] and encoded with the sRGB curve.")
			.private_size = sizeof(GF_BasisDecCtx),
	SETCAPS(BasisDecCaps),
	.configure_pid = basisdec_configure_pid,
	.process = basisdec_process,
	.probe_data = basisdec_probe_data,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE basisdec_register(GF_FilterSession *session)
{
	return &BasisDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_basisdec(void) {
    gf_filter_auto_register("basisdec", basisdec_register);
}
