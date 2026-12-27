/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef _LINUX_SOC_APPLE_DP_GRAPH_H
#define _LINUX_SOC_APPLE_DP_GRAPH_H

#include <linux/of.h>
#include <linux/of_graph.h>

/* A single port or endpoint may omit reg. An invalid reg is not ID 0. */
static inline bool apple_dp_graph_id(const struct device_node *node, u32 id)
{
	u32 reg;

	if (!of_property_present(node, "reg"))
		return !id;

	return of_property_read_variable_u32_array(node, "reg", &reg, 1, 1) == 1 && reg == id;
}

static inline struct device_node *apple_dp_endpoint(struct device_node *node, u32 id)
{
	struct device_node *ports __free(device_node) = of_get_child_by_name(node, "ports");
	struct device_node *ep __free(device_node) = NULL;

	if (!of_device_is_available(node) || (ports && !of_device_is_available(ports)))
		return NULL;

	for_each_of_graph_port(ports ?: node, port) {
		if (!apple_dp_graph_id(port, id))
			continue;
		if (ep || !of_device_is_available(port) || of_get_child_count(port) != 1)
			return NULL;

		ep = of_get_child_by_name(port, "endpoint");
		if (!of_device_is_available(ep) || !apple_dp_graph_id(ep, 0) ||
		    of_property_count_u32_elems(ep, "remote-endpoint") != 1)
			return NULL;
	}

	return no_free_ptr(ep);
}

/* Return a reference only for an unambiguous, reciprocal point-to-point link. */
static inline struct device_node *apple_dp_graph_peer(struct device_node *node, u32 port,
						      u32 peer_port)
{
	struct device_node *ep __free(device_node) = apple_dp_endpoint(node, port);
	struct device_node *remote __free(device_node) = NULL;
	struct device_node *peer __free(device_node) = NULL;
	struct device_node *expected __free(device_node) = NULL;
	struct device_node *back __free(device_node) = NULL;

	if (!ep)
		return NULL;
	remote = of_graph_get_remote_endpoint(ep);
	if (!remote)
		return NULL;
	peer = of_graph_get_port_parent(remote);
	if (!peer)
		return NULL;
	expected = apple_dp_endpoint(peer, peer_port);
	back = of_graph_get_remote_endpoint(remote);
	if (remote != expected || back != ep)
		return NULL;

	return no_free_ptr(peer);
}

#endif
