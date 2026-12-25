// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Apple DCP display color selection. */

#include <drm/display/drm_dp_helper.h>

#include "dptxep.h"
#include "parser.h"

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

/* Uncompressed SST, 8b/10b. The USB4 connection manager owns path allocation. */
static bool dcp_link_fits(struct dptx_link link, const struct drm_display_mode *mode,
			  const struct dcp_color_mode *color)
{
	unsigned int bpp = dcp_color_bpp(color);
	int rate, capacity, overhead;

	if (!link.rate || !link.lanes || !bpp || mode->clock <= 0 || !mode->hdisplay)
		return false;

	rate = drm_dp_bw_code_to_link_rate(link.rate);
	capacity = drm_dp_max_dprx_data_rate(rate, link.lanes);
	overhead = drm_dp_bw_overhead(link.lanes, mode->hdisplay, 0, bpp * 16,
				      DRM_DP_BW_OVERHEAD_SSC_REF_CLK);

	/* Compare kbit/s with the per-line alignment and clock margin in ppm. */
	return (u64)mode->clock * bpp * overhead <= (u64)capacity * 8 * 1000000;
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
