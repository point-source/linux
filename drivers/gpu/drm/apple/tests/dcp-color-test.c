// SPDX-License-Identifier: GPL-2.0-only OR MIT
/* Hardware-independent Apple DCP color selection tests. */

#include <kunit/test.h>
#include <linux/hdmi.h>

#include "../dptxep.h"
#include "../parser.h"

static void add_sdr(struct dcp_display_mode *mode, enum dcp_color_format format,
		    u8 depth, int score)
{
	struct dcp_color_mode color = {
		.eotf = DCP_EOTF_SDR_GAMMA,
		.score = score,
		.format = format,
		.depth = depth,
	};

	dcp_mode_add_color(mode, &color);
}

static void dcp_color_budget(struct kunit *test)
{
	struct dptx_link link = { .rate = LINK_RATE_HBR2, .lanes = 4 };
	struct dcp_display_mode mode = {
		.mode.hdisplay = 3840,
		.hdr10_rgb = {
			.eotf = DCP_EOTF_ST_2084,
			.format = DCP_COLOR_FORMAT_RGB,
			.depth = 10,
		},
	};

	mode.tunnel_port = kunit_kzalloc(test, sizeof(*mode.tunnel_port), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, mode.tunnel_port);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR422_DP, 8, 1);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 8, 3);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR422_DP, 10, 2);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 10, 4);
	KUNIT_ASSERT_EQ(test, mode.num_colors, 4);

	/* At 720 MHz the 24 bpp stream fits only without clock margin. */
	mode.mode.clock = 720000;
	KUNIT_EXPECT_PTR_EQ(test, dcp_tunnel_link_color(&mode, link, false), &mode.colors[2]);
	KUNIT_EXPECT_EQ(test, mode.colors[2].depth, 10);
	KUNIT_EXPECT_EQ(test, mode.colors[2].format, DCP_COLOR_FORMAT_YCBCR422_DP);
	KUNIT_EXPECT_NULL(test, dcp_tunnel_link_color(&mode, link, true));

	link.rate = LINK_RATE_HBR3;
	KUNIT_EXPECT_PTR_EQ(test, dcp_tunnel_link_color(&mode, link, false), &mode.colors[0]);
	KUNIT_EXPECT_PTR_EQ(test, dcp_tunnel_link_color(&mode, link, true), &mode.hdr10_rgb);
	link.rate = LINK_RATE_HBR2;
	mode.mode.clock = 600000;
	KUNIT_EXPECT_PTR_EQ(test, dcp_tunnel_link_color(&mode, link, false), &mode.colors[1]);
	mode.mode.clock = 900000;
	KUNIT_EXPECT_PTR_EQ(test, dcp_tunnel_link_color(&mode, link, false), &mode.colors[3]);
	link.lanes = 2;
	KUNIT_EXPECT_NULL(test, dcp_tunnel_link_color(&mode, link, false));
}

static void dcp_color_same_cost(struct kunit *test)
{
	struct dcp_display_mode mode = {};

	mode.tunnel_port = kunit_kzalloc(test, sizeof(*mode.tunnel_port), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, mode.tunnel_port);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR422, 12, 100);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR422, 8, 30);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR422, 10, 40);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR444, 10, 20);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 12, 50);
	KUNIT_ASSERT_EQ(test, mode.num_colors, 5);

	/* All three 24 bpp formats compete for a single entry. */
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR444, 8, 10);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 8, 5);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 10, 6);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR420, 8, 500);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 9, 500);
	KUNIT_ASSERT_EQ(test, mode.num_colors, 5);
	KUNIT_EXPECT_EQ(test, mode.colors[0].score, 6);
	KUNIT_EXPECT_EQ(test, mode.colors[1].score, 5);
	KUNIT_EXPECT_EQ(test, mode.colors[2].score, 50);
	KUNIT_EXPECT_EQ(test, mode.colors[3].score, 40);
	KUNIT_EXPECT_EQ(test, mode.colors[4].score, 30);
}

static void dcp_color_native(struct kunit *test)
{
	struct dcp_display_mode mode = {};
	struct dcp_color_mode hdr = { .score = 100, .eotf = DCP_EOTF_ST_2084, .depth = 10 };

	dcp_mode_add_color(&mode, &hdr);
	KUNIT_EXPECT_EQ(test, mode.colors[0].score, 100);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 8, 10);
	add_sdr(&mode, DCP_COLOR_FORMAT_YCBCR444, 10, 20);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 10, 10);
	KUNIT_EXPECT_EQ(test, mode.num_colors, 1);
	KUNIT_EXPECT_EQ(test, mode.colors[0].score, 10);
	KUNIT_EXPECT_EQ(test, mode.colors[0].depth, 8);
}

static void dcp_color_pq_metadata(struct kunit *test)
{
	struct hdr_output_metadata meta = {
		.metadata_type = HDMI_STATIC_METADATA_TYPE1,
		.hdmi_metadata_type1 = {
			.eotf = HDMI_EOTF_SMPTE_ST2084,
			.metadata_type = HDMI_STATIC_METADATA_TYPE1,
		},
	};
	struct hdr_metadata_infoframe *info = &meta.hdmi_metadata_type1;

	KUNIT_EXPECT_TRUE(test, dcp_hdr10_preset(&meta));
	info->max_cll = 1;
	KUNIT_EXPECT_FALSE(test, dcp_hdr10_preset(&meta));

	*info = (struct hdr_metadata_infoframe) {
		.eotf = HDMI_EOTF_SMPTE_ST2084,
		.metadata_type = HDMI_STATIC_METADATA_TYPE1,
		.display_primaries = { { 35400, 14600 }, { 8500, 39850 }, { 6550, 2300 } },
		.white_point = { 15635, 16450 },
	};
	KUNIT_EXPECT_TRUE(test, dcp_hdr10_preset(&meta));
	info->white_point.x++;
	KUNIT_EXPECT_FALSE(test, dcp_hdr10_preset(&meta));
	info->white_point.x--;
	info->max_display_mastering_luminance = 1000;
	KUNIT_EXPECT_FALSE(test, dcp_hdr10_preset(&meta));
	info->max_display_mastering_luminance = 0;
	meta.metadata_type++;
	KUNIT_EXPECT_FALSE(test, dcp_hdr10_preset(&meta));
}

static void dcp_color_link_encoding(struct kunit *test)
{
	const struct drm_display_mode mode = { .clock = 25175, .hdisplay = 640 };
	const struct dcp_color_mode color = { .format = DCP_COLOR_FORMAT_RGB, .depth = 8 };
	struct dptx_link link = { .rate = LINK_RATE_HBR2, .lanes = 4 };

	/* The mode fits even the lowest allowed single-lane grant. */
	for (int rate = 0; rate <= U8_MAX; rate++) {
		bool supported = rate == LINK_RATE_RBR || rate == LINK_RATE_HBR ||
				 rate == LINK_RATE_HBR2 || rate == LINK_RATE_HBR3;

		link.rate = rate;
		KUNIT_EXPECT_EQ_MSG(test, dcp_link_fits(link, &mode, &color),
				    supported, "rate %d", rate);
	}

	link.rate = LINK_RATE_HBR2;
	for (int lanes = 0; lanes <= 8; lanes++) {
		link.lanes = lanes;
		KUNIT_EXPECT_EQ_MSG(test, dcp_link_fits(link, &mode, &color),
				    lanes == 1 || lanes == 2 || lanes == 4, "lanes %d", lanes);
	}
}

static void dcp_color_probe_threshold(struct kunit *test)
{
	struct dcp_display_mode mode = {
		.mode = { .hdisplay = 1366, .clock = 143110 },
	};
	struct dptx_link one = { .rate = LINK_RATE_HBR2, .lanes = 1 };
	struct dptx_link two = { .rate = LINK_RATE_HBR, .lanes = 2 };
	struct dptx_probe probe = {};

	/* Same throughput, different line padding for 1366 RGB10 pixels. */
	KUNIT_EXPECT_FALSE(test, dcp_probe_ready(&probe, one));
	mode.tunnel_port = kunit_kzalloc(test, sizeof(*mode.tunnel_port), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, mode.tunnel_port);
	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 10, 2);
	dcp_probe_add_mode(&probe, &mode);
	KUNIT_EXPECT_TRUE(test, dcp_probe_ready(&probe, one));
	KUNIT_EXPECT_FALSE(test, dcp_probe_ready(&probe, two));

	add_sdr(&mode, DCP_COLOR_FORMAT_RGB, 8, 1);
	dcp_probe_add_mode(&probe, &mode);
	KUNIT_EXPECT_TRUE(test, dcp_probe_ready(&probe, two));
	mode.mode.clock *= 2;
	dcp_probe_add_mode(&probe, &mode);
	KUNIT_EXPECT_TRUE(test, dcp_probe_ready(&probe, two));
}

static struct kunit_case dcp_color_cases[] = {
	KUNIT_CASE(dcp_color_link_encoding),
	KUNIT_CASE(dcp_color_probe_threshold),
	KUNIT_CASE(dcp_color_budget),
	KUNIT_CASE(dcp_color_same_cost),
	KUNIT_CASE(dcp_color_native),
	KUNIT_CASE(dcp_color_pq_metadata),
	{}
};

static struct kunit_suite dcp_color_suite = {
	.name = "apple-dcp-color",
	.test_cases = dcp_color_cases,
};

kunit_test_suite(dcp_color_suite);
