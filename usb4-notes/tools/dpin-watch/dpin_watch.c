// SPDX-License-Identifier: GPL-2.0-only
/*
 * First-event diagnostic for the j614c front-left DP input on lab build 29.
 * Use only with the powered, guarded lab route. No DP register access.
 */
#define pr_fmt(fmt) KBUILD_MODNAME ": " fmt

#include <linux/completion.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>
#include <linux/ktime.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>

#include <dt-bindings/interrupt-controller/apple-aic.h>

#define DPIN0_EVENT 1834
#define NHI_PATH "/soc/cio@389ac0000/nhi@389f00000"

static bool observe;
module_param(observe, bool, 0000);
MODULE_PARM_DESC(observe, "Allow one bounded observation on the guarded DP IN 0 route");

struct dpin_sample {
	struct completion done;
	u64 ns;
};

static irqreturn_t dpin_event(int irq, void *data)
{
	struct dpin_sample *sample = data;

	/* The source may remain asserted. Mask at the interrupt controller. */
	disable_irq_nosync(irq);
	sample->ns = ktime_get_ns();
	complete(&sample->done);
	return IRQ_HANDLED;
}

static int dpin_observe(unsigned int irq)
{
	struct dpin_sample sample = {};
	const unsigned long timeout = msecs_to_jiffies(45000);
	long waited;
	u64 start;
	int ret;

	init_completion(&sample.done);
	ret = request_irq(irq, dpin_event, IRQF_NO_AUTOEN | IRQF_NO_THREAD,
			  KBUILD_MODNAME, &sample);
	if (ret)
		return ret;

	irq_set_status_flags(irq, IRQ_DISABLE_UNLAZY);
	start = ktime_get_ns();
	enable_irq(irq);
	pr_info("armed ns=%llu\n", start);
	waited = wait_for_completion_interruptible_timeout(&sample.done, timeout);

	/* Synchronize even if delivery raced the timeout. */
	free_irq(irq, &sample);
	if (sample.ns)
		pr_info("first ns=%llu elapsed_us=%llu\n", sample.ns,
			div_u64(sample.ns - start, NSEC_PER_USEC));
	else if (waited < 0)
		pr_info("cancelled\n");
	else
		pr_info("timeout\n");
	return 0;
}

static int dpin_map_and_watch(struct device_node *aic)
{
	struct irq_fwspec spec = {
		.fwnode = of_fwnode_handle(aic),
		.param_count = 3,
		.param = { AIC_IRQ, DPIN0_EVENT, IRQ_TYPE_LEVEL_HIGH },
	};
	struct irq_domain *domain = irq_find_host(aic);
	irq_hw_number_t hwirq;
	unsigned int type, irq;
	int ret;

	/* The lab DT has no DP IN node. Never borrow an existing mapping. */
	if (!domain || !domain->ops->translate ||
	    !of_device_is_compatible(aic, "apple,t6041-aic3"))
		return -ENODEV;

	ret = domain->ops->translate(domain, &spec, &hwirq, &type);
	if (ret)
		return ret;
	if (type != IRQ_TYPE_LEVEL_HIGH || irq_find_mapping(domain, hwirq))
		return -EBUSY;

	irq = irq_create_fwspec_mapping(&spec);
	if (!irq)
		return -ENXIO;

	ret = dpin_observe(irq);
	if (!irq_has_action(irq))
		irq_dispose_mapping(irq);
	return ret;
}

static int __init dpin_init(void)
{
	struct platform_device *nhi;
	struct device_node *node;
	struct of_phandle_args ring;
	int ret;

	if (!observe || !of_machine_is_compatible("apple,j614c") ||
	    !of_machine_is_compatible("apple,t6041"))
		return -ENODEV;

	node = of_find_node_by_path(NHI_PATH);
	if (!node)
		return -ENODEV;
	nhi = of_find_device_by_node(node);
	of_node_put(node);
	if (!nhi)
		return -ENODEV;

	/* Verify the live NHI's interrupt parent and the unmodified ring list. */
	device_lock(&nhi->dev);
	node = nhi->dev.of_node;
	ret = -ENODEV;
	if (device_is_bound(&nhi->dev) &&
	    !strcmp(dev_driver_string(&nhi->dev), "thunderbolt-apple-nhi") &&
	    of_device_is_compatible(node, "apple,t6041-usb4-nhi") &&
	    of_irq_count(node) == 24)
		ret = of_irq_parse_one(node, 23, &ring);
	device_unlock(&nhi->dev);
	put_device(&nhi->dev);
	if (ret)
		return ret;

	ret = -EINVAL;
	if (ring.args_count == 3 && ring.args[0] == AIC_IRQ &&
	    ring.args[1] == 1833 && ring.args[2] == IRQ_TYPE_LEVEL_HIGH)
		ret = dpin_map_and_watch(ring.np);
	of_node_put(ring.np);
	return ret;
}

static void __exit dpin_exit(void)
{
	/* No mapping or handler survives module initialization. */
}

module_init(dpin_init);
module_exit(dpin_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Single DP IN event timestamp for the j614c lab route");
