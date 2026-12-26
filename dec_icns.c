/*
 *			GPAC - Multimedia Framework C SDK
 *
 *  This file is part of GPAC / Apple icon (ICNS) filter.
 *
 *  An .icns file holds the same icon at several sizes. The largest one is taken.
 *  If it is a PNG or a JPEG 2000 file, that file comes out as it is, for the
 *  filter that decodes it (libpng, openjpeg); the older run-length coded ones
 *  are decoded here, see icns.h.
 */

#include <gpac/filters.h>
#include <gpac/constants.h>
#include <string.h>
#include <stdlib.h>

#include "icns.h"

typedef struct
{
	GF_FilterPid *ipid, *opid;
	Bool is_playing, done;
} GF_IcnsDecCtx;

static GF_Err icnsdec_configure_pid(GF_Filter *filter, GF_FilterPid *pid, Bool is_remove)
{
	GF_IcnsDecCtx *ctx = (GF_IcnsDecCtx *)gf_filter_get_udta(filter);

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

	/* the output is declared once the file is read: a picture, or a file */
	return GF_OK;
}

static Bool icnsdec_process_event(GF_Filter *filter, const GF_FilterEvent *evt)
{
	GF_IcnsDecCtx *ctx = (GF_IcnsDecCtx *)gf_filter_get_udta(filter);
	switch (evt->base.type)
	{
	case GF_FEVT_PLAY:
		ctx->is_playing = GF_TRUE;
		return GF_FALSE;
	case GF_FEVT_STOP:
		ctx->is_playing = GF_FALSE;
		return GF_FALSE;
	default:
		return GF_FALSE;
	}
}

/* Without an output pid yet, the session would wait for one. */
static GF_Err fails(GF_Filter *filter, GF_IcnsDecCtx *ctx, GF_Err e)
{
	ctx->done = GF_TRUE;
	gf_filter_setup_failure(filter, e);
	return e;
}

static GF_Err hand_over(GF_Filter *filter, GF_IcnsDecCtx *ctx, GF_FilterPacket *pck, const u8 *data, const IcnsPicture *pic)
{
	GF_FilterPacket *dst;
	Bool png = pic->kind == ICNS_PNG;
	ctx->opid = gf_filter_pid_new(filter);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_FILE));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_FILE_EXT, &PROP_STRING(png ? "png" : "jp2"));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_MIME, &PROP_STRING(png ? "image/png" : "image/jp2"));
	dst = gf_filter_pck_new_ref(ctx->opid, (u32)(pic->file - data), (u32)pic->file_size, pck);
	if (!dst)
		return GF_OUT_OF_MEM;
	gf_filter_pck_set_framing(dst, GF_TRUE, GF_TRUE);
	gf_filter_pck_set_sap(dst, GF_FILTER_SAP_1);
	return gf_filter_pck_send(dst);
}

static GF_Err icnsdec_process(GF_Filter *filter)
{
	GF_FilterPacket *pck, *dst_pck;
	const u8 *data;
	u8 *output;
	u32 size;
	IcnsPicture pic;
	int res;
	GF_IcnsDecCtx *ctx = (GF_IcnsDecCtx *)gf_filter_get_udta(filter);

	if (ctx->done)
		return GF_EOS;
	pck = gf_filter_pid_get_packet(ctx->ipid);
	if (!pck)
	{
		if (gf_filter_pid_is_eos(ctx->ipid))
		{
			ctx->done = GF_TRUE;
			if (ctx->opid)
				gf_filter_pid_set_eos(ctx->opid);
			return GF_EOS;
		}
		return GF_OK;
	}
	data = gf_filter_pck_get_data(pck, &size);
	if (!data)
	{
		gf_filter_pid_drop_packet(ctx->ipid);
		return fails(filter, ctx, GF_IO_ERR);
	}
	res = icns_read(data, size, &pic);
	if (res == ICNS_OK && pic.kind != ICNS_PIXELS)
	{
		GF_Err e = hand_over(filter, ctx, pck, data, &pic);
		GF_LOG(GF_LOG_INFO, GF_LOG_CODEC, ("[ICNSDec] The %s icon is a %s file\n", pic.type, pic.kind == ICNS_PNG ? "PNG" : "JPEG 2000"));
		gf_filter_pid_drop_packet(ctx->ipid);
		ctx->done = GF_TRUE;
		gf_filter_pid_set_eos(ctx->opid);
		return e ? e : GF_EOS;
	}
	gf_filter_pid_drop_packet(ctx->ipid);

	switch (res)
	{
	case ICNS_OK:
		break;
	case ICNS_ERR_MEMORY:
		return fails(filter, ctx, GF_OUT_OF_MEM);
	case ICNS_ERR_EMPTY:
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[ICNSDec] No 32-bit icon in the file\n"));
		return fails(filter, ctx, GF_NOT_SUPPORTED);
	default:
		GF_LOG(GF_LOG_ERROR, GF_LOG_CODEC, ("[ICNSDec] Truncated or malformed file\n"));
		return fails(filter, ctx, GF_NON_COMPLIANT_BITSTREAM);
	}

	ctx->done = GF_TRUE;
	ctx->opid = gf_filter_pid_new(filter);
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STREAM_TYPE, &PROP_UINT(GF_STREAM_VISUAL));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_CODECID, &PROP_UINT(GF_CODECID_RAW));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_PIXFMT, &PROP_UINT(GF_PIXEL_RGB));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_WIDTH, &PROP_UINT(pic.width));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_HEIGHT, &PROP_UINT(pic.height));
	gf_filter_pid_set_property(ctx->opid, GF_PROP_PID_STRIDE, &PROP_UINT(pic.width * 3));
	dst_pck = gf_filter_pck_new_alloc(ctx->opid, pic.width * pic.height * 3, &output);
	if (!dst_pck)
	{
		free(pic.rgb);
		return GF_OUT_OF_MEM;
	}
	memcpy(output, pic.rgb, (size_t)pic.width * pic.height * 3);
	free(pic.rgb);

	gf_filter_pck_set_cts(dst_pck, 0);
	gf_filter_pck_set_sap(dst_pck, GF_FILTER_SAP_1);
	gf_filter_pck_send(dst_pck);

	gf_filter_pid_set_eos(ctx->opid);
	return GF_EOS;
}

static void icnsdec_finalize(GF_Filter *filter)
{
}

static const GF_FilterCapability IcnsDecCaps[] =
	{
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "icns"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "image/icns|image/x-icns"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_VISUAL),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_CODECID, GF_CODECID_RAW),
		{0},
		CAP_UINT(GF_CAPS_INPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_FILE_EXT, "icns"),
		CAP_STRING(GF_CAPS_INPUT, GF_PROP_PID_MIME, "image/icns|image/x-icns"),
		CAP_UINT(GF_CAPS_OUTPUT, GF_PROP_PID_STREAM_TYPE, GF_STREAM_FILE),
};

GF_FilterRegister IcnsDecoderRegister = {
	.name = "icnsdec",
	GF_FS_SET_DESCRIPTION("Apple icon (ICNS) reader")
		GF_FS_SET_HELP("This filter takes the largest icon of an Apple ICNS file. The run-length coded ones are decoded here; a PNG or JPEG 2000 icon comes out as a file, for libpng or openjpeg.")
			.private_size = sizeof(GF_IcnsDecCtx),
	SETCAPS(IcnsDecCaps),
	.configure_pid = icnsdec_configure_pid,
	.process = icnsdec_process,
	.process_event = icnsdec_process_event,
	.finalize = icnsdec_finalize,
};

const GF_FilterRegister *EMSCRIPTEN_KEEPALIVE icnsdec_register(GF_FilterSession *session)
{
	return &IcnsDecoderRegister;
}

#include "filter_register.h"
__attribute__((constructor))
void register_icnsdec(void) {
    gf_filter_auto_register("icnsdec", icnsdec_register);
}
