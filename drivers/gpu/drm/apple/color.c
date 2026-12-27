// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Apple DCP display color selection. */

#include <linux/hdmi.h>

#include <drm/display/drm_dp_helper.h>

#include "dptxep.h"
#include "parser.h"

/*
 * The test preset selects PQ with BT.2020 RGB. We have no transport for
 * other mastering primaries, mastering luminance or content light levels.
 */
bool dcp_hdr10_preset(const struct hdr_output_metadata *meta)
{
	static const struct hdr_metadata_infoframe pq = {
		.eotf = HDMI_EOTF_SMPTE_ST2084,
		.metadata_type = HDMI_STATIC_METADATA_TYPE1,
	};
	static const struct hdr_metadata_infoframe bt2100 = {
		.eotf = HDMI_EOTF_SMPTE_ST2084,
		.metadata_type = HDMI_STATIC_METADATA_TYPE1,
		/* ITU-R BT.2100 Table 2, xy in units of 1/50000. */
		.display_primaries = { { 35400, 14600 }, { 8500, 39850 }, { 6550, 2300 } },
		.white_point = { 15635, 16450 },
	};
	const struct hdr_metadata_infoframe *info = &meta->hdmi_metadata_type1;

	/* Compare only the payload. The outer UAPI struct has tail padding. */
	static_assert(sizeof(*info) == HDMI_DRM_INFOFRAME_SIZE);
	return meta->metadata_type == HDMI_STATIC_METADATA_TYPE1 &&
	       (!memcmp(info, &pq, sizeof(*info)) || !memcmp(info, &bt2100, sizeof(*info)));
}

static unsigned int dcp_color_bpp(const struct dcp_color_mode *color)
{
	if (color->score < 0 || (color->depth != 8 && color->depth != 10 && color->depth != 12))
		return 0;

	switch (color->format) {
	case DCP_COLOR_FORMAT_RGB:
	case DCP_COLOR_FORMAT_YCBCR444:
		return color->depth * 3;
	case DCP_COLOR_FORMAT_YCBCR422:
	case DCP_COLOR_FORMAT_YCBCR422_DP:
		return color->depth * 2;
	default:
		/* The connector does not enable 4:2:0 or proprietary encodings. */
		return 0;
	}
}

/* Preserve the native SDR ordering and use firmware scores within a group. */
static int dcp_color_priority(const struct dcp_color_mode *color)
{
	if (color->eotf != DCP_EOTF_SDR_GAMMA)
		return 0;
	if (color->depth <= 10) {
		if (color->format == DCP_COLOR_FORMAT_RGB)
			return 3;
		if (color->format == DCP_COLOR_FORMAT_YCBCR444)
			return 2;
	}
	return 1;
}

static bool dcp_color_preferred(const struct dcp_color_mode *a, const struct dcp_color_mode *b)
{
	int priority = dcp_color_priority(a) - dcp_color_priority(b);

	return priority ? priority > 0 : a->score > b->score;
}

/*
 * Native outputs use one default. For tunnels, training can reduce
 * the budget after the table arrives. Keep one SDR choice for each
 * distinct payload, in preference order.
 */
void dcp_mode_add_color(struct dcp_display_mode *mode, const struct dcp_color_mode *color)
{
	struct dcp_color_mode *choices = mode->colors;
	unsigned int i = 0;

	if (mode->tunnel_port) {
		unsigned int bpp = dcp_color_bpp(color);

		if (!bpp || color->eotf != DCP_EOTF_SDR_GAMMA)
			return;

		for (; i < mode->num_colors; i++)
			if (dcp_color_bpp(&choices[i]) == bpp)
				break;
	}

	if (i == mode->num_colors) {
		if (i == ARRAY_SIZE(mode->colors))
			return;
		mode->num_colors++;
	} else if (!dcp_color_preferred(color, &choices[i])) {
		return;
	}

	while (i && dcp_color_preferred(color, &choices[i - 1])) {
		choices[i] = choices[i - 1];
		i--;
	}
	choices[i] = *color;
}

struct dptx_stream dcp_stream_requirements(const struct drm_display_mode *mode,
					   const struct dcp_color_mode *color)
{
	return (struct dptx_stream) {
		.clock = mode->clock,
		.hdisplay = mode->hdisplay,
		.bpp = dcp_color_bpp(color),
	};
}

/* Uncompressed SST, 8b/10b. The USB4 connection manager owns path allocation. */
static u32 dcp_link_kbytes(struct dptx_link link)
{
	int rate = drm_dp_bw_code_to_link_rate(link.rate);

	return drm_dp_max_dprx_data_rate(rate, link.lanes);
}

static u64 dcp_stream_kbytes(struct dptx_stream stream, unsigned int lanes)
{
	int overhead;

	if (!stream.bpp || stream.clock <= 0 || !stream.hdisplay)
		return U64_MAX;

	overhead = drm_dp_bw_overhead(lanes, stream.hdisplay, 0, stream.bpp * 16,
				      DRM_DP_BW_OVERHEAD_SSC_REF_CLK);

	/* Round up to kB/s after applying line padding and clock margin in ppm. */
	return DIV_ROUND_UP_ULL((u64)stream.clock * stream.bpp * overhead, 8000000);
}

bool dcp_stream_fits(struct dptx_link link, struct dptx_stream stream)
{
	if (!dptx_link_valid(link))
		return false;
	return dcp_stream_kbytes(stream, link.lanes) <= dcp_link_kbytes(link);
}

/* A rate change can make any one of the rejected SDR choices usable. */
void dcp_probe_add_mode(struct dptx_probe *probe, const struct dcp_display_mode *mode)
{
	unsigned int i, j;

	for (i = 0; i < mode->num_colors; i++) {
		struct dptx_stream stream;

		stream = dcp_stream_requirements(&mode->mode, &mode->colors[i]);
		for (j = 0; j < ARRAY_SIZE(probe->min_kbytes); j++) {
			u64 needed = dcp_stream_kbytes(stream, BIT(j));

			probe->min_kbytes[j] = min_not_zero(probe->min_kbytes[j], needed);
		}
	}
}

bool dcp_probe_ready(const struct dptx_probe *probe, struct dptx_link link)
{
	u64 needed;

	if (!dptx_link_valid(link))
		return false;
	needed = probe->min_kbytes[ilog2(link.lanes)];
	return needed && needed <= dcp_link_kbytes(link);
}

bool dcp_link_fits(struct dptx_link link, const struct drm_display_mode *mode,
		   const struct dcp_color_mode *color)
{
	return dcp_stream_fits(link, dcp_stream_requirements(mode, color));
}

struct dcp_color_mode *dcp_tunnel_link_color(struct dcp_display_mode *mode,
					     struct dptx_link link, bool hdr)
{
	unsigned int i;

	if (hdr)
		return dcp_link_fits(link, &mode->mode, &mode->hdr10_rgb) ?
			&mode->hdr10_rgb : NULL;

	for (i = 0; i < mode->num_colors; i++)
		if (dcp_link_fits(link, &mode->mode, &mode->colors[i]))
			return &mode->colors[i];

	return NULL;
}
