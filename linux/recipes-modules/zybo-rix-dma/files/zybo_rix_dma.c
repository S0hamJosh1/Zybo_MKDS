// SPDX-License-Identifier: GPL-2.0-only
// Board bring-up transport. One owner and one outstanding request per channel.
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/uaccess.h>
#include <linux/completion.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/compat.h>
#include <linux/version.h>
#include "zybo_rix_dma.h"

#define MAP_BYTES (ZYBO_DMA_BUFFERS * ZYBO_DMA_BYTES)
struct rix_channel {
    struct dma_chan *dma;
    struct device *dev;
    struct miscdevice misc;
    enum dma_transfer_direction direction;
    void *cpu;
    dma_addr_t address;
    struct completion done;
    struct mutex lock;
    atomic_t opened;
    bool pending, registered, ready;
    dma_cookie_t cookie;
};
struct rix_proxy { struct rix_channel channels[2]; };

static void complete_transfer(void *arg) { complete(arg); }
static int rix_open(struct inode *inode, struct file *file)
{
    struct rix_channel *c = container_of(file->private_data, struct rix_channel, misc);
    if (!READ_ONCE(c->ready)) return -EAGAIN;
    if (atomic_cmpxchg(&c->opened, 0, 1)) return -EBUSY;
    file->private_data = c;
    return 0;
}
static int rix_release(struct inode *inode, struct file *file)
{
    struct rix_channel *c = file->private_data;
    mutex_lock(&c->lock);
    /* A successful WAIT already drained the transfer. Leave idle DMA alone
     * so the next renderer can reopen the channel and receive its first frame. */
    if (c->pending) {
        dmaengine_terminate_sync(c->dma);
        c->pending = false;
    }
    mutex_unlock(&c->lock);
    atomic_set(&c->opened, 0);
    return 0;
}
static long rix_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct rix_channel *c = file->private_data;
    struct zybo_dma_transfer x;
    struct dma_async_tx_descriptor *desc;
    struct zybo_dma_info info = {ZYBO_DMA_ABI, ZYBO_DMA_BUFFERS, ZYBO_DMA_BYTES};
    long rc = 0;
    if (cmd == ZYBO_DMA_INFO)
        return copy_to_user((void __user *)arg, &info, sizeof(info)) ? -EFAULT : 0;
    if (cmd != ZYBO_DMA_START && cmd != ZYBO_DMA_WAIT) return -ENOTTY;
    if (mutex_lock_interruptible(&c->lock)) return -ERESTARTSYS;
    if (cmd == ZYBO_DMA_START) {
        if (c->pending) { rc = -EBUSY; goto out; }
        if (copy_from_user(&x, (void __user *)arg, sizeof(x))) { rc = -EFAULT; goto out; }
        if (x.index >= ZYBO_DMA_BUFFERS || !x.length || x.length > ZYBO_DMA_BYTES || (x.length & 3)) {
            rc = -EINVAL; goto out;
        }
        reinit_completion(&c->done);
        desc = dmaengine_prep_slave_single(c->dma, c->address + x.index * ZYBO_DMA_BYTES,
                    x.length, c->direction, DMA_CTRL_ACK | DMA_PREP_INTERRUPT);
        if (!desc) { rc = -EIO; goto out; }
        desc->callback = complete_transfer;
        desc->callback_param = &c->done;
        c->cookie = dmaengine_submit(desc);
        if (dma_submit_error(c->cookie)) { rc = -EIO; goto out; }
        c->pending = true;
        dma_async_issue_pending(c->dma);
    } else {
        if (!c->pending) { rc = -EINVAL; goto out; }
        rc = wait_for_completion_interruptible_timeout(&c->done, msecs_to_jiffies(3000));
        if (rc <= 0) {
            // Synchronize callback and hardware before buffers can be reused/unmapped.
            dmaengine_terminate_sync(c->dma);
            rc = rc ? -ERESTARTSYS : -ETIMEDOUT;
        } else if (dma_async_is_tx_complete(c->dma, c->cookie, NULL, NULL) != DMA_COMPLETE) {
            dmaengine_terminate_sync(c->dma); rc = -EIO;
        } else rc = 0;
        c->pending = false;
    }
out:
    mutex_unlock(&c->lock);
    return rc;
}
#ifdef CONFIG_COMPAT
static long rix_compat_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    return rix_ioctl(file, cmd, (unsigned long)compat_ptr(arg));
}
#endif
static int rix_mmap(struct file *file, struct vm_area_struct *vma)
{
    struct rix_channel *c = file->private_data;
    if (vma->vm_pgoff || vma->vm_end - vma->vm_start != MAP_BYTES || !(vma->vm_flags & VM_SHARED))
        return -EINVAL;
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6,3,0)
    vm_flags_set(vma, VM_DONTCOPY | VM_DONTEXPAND | VM_DONTDUMP);
#else
    vma->vm_flags |= VM_DONTCOPY | VM_DONTEXPAND | VM_DONTDUMP;
#endif
    return dma_mmap_coherent(c->dev, vma, c->cpu, c->address, MAP_BYTES);
}
static const struct file_operations rix_fops = {
    .owner = THIS_MODULE, .open = rix_open, .release = rix_release,
    .unlocked_ioctl = rix_ioctl, .mmap = rix_mmap,
#ifdef CONFIG_COMPAT
    .compat_ioctl = rix_compat_ioctl,
#endif
    .llseek = no_llseek,
};
static void cleanup(struct rix_proxy *p)
{
    int i;
    for (i=1; i>=0; --i) {
        struct rix_channel *c = &p->channels[i];
        if (c->registered) misc_deregister(&c->misc);
        if (c->dma) dmaengine_terminate_sync(c->dma);
        if (c->cpu) dma_free_coherent(c->dev, MAP_BYTES, c->cpu, c->address);
        if (c->dma) dma_release_channel(c->dma);
    }
}
static int rix_probe(struct platform_device *pdev)
{
    static const char * const names[] = {"zybo_rix_tx", "zybo_rix_rx"};
    static const char * const channels[] = {"tx", "rx"};
    struct rix_proxy *p;
    int i, rc;
    p = devm_kzalloc(&pdev->dev, sizeof(*p), GFP_KERNEL);
    if (!p) return -ENOMEM;
    platform_set_drvdata(pdev,p);
    for (i=0;i<2;++i) {
        struct rix_channel *c=&p->channels[i];
        c->dma=dma_request_chan(&pdev->dev,channels[i]);
        if (IS_ERR(c->dma)) { rc=PTR_ERR(c->dma); c->dma=NULL; goto fail; }
        c->dev=dmaengine_get_dma_device(c->dma);
        c->direction=i ? DMA_DEV_TO_MEM : DMA_MEM_TO_DEV;
        mutex_init(&c->lock); init_completion(&c->done); atomic_set(&c->opened,0);
        c->cpu=dma_alloc_coherent(c->dev,MAP_BYTES,&c->address,GFP_KERNEL);
        if (!c->cpu) { rc=-ENOMEM; goto fail; }
        if ((u64)c->address + MAP_BYTES > (1ULL<<32)) { rc=-ERANGE; goto fail; }
        memset(c->cpu,0,MAP_BYTES);
        c->misc.minor=MISC_DYNAMIC_MINOR; c->misc.name=names[i];
        c->misc.fops=&rix_fops; c->misc.parent=&pdev->dev; c->misc.mode=0600;
    }
    // Publish only after both channels are ready.
    for(i=0;i<2;++i) {
        rc=misc_register(&p->channels[i].misc);
        if(rc) goto fail;
        p->channels[i].registered=true;
    }
    for(i=0;i<2;++i) WRITE_ONCE(p->channels[i].ready,true);
    return 0;
fail:
    cleanup(p); return dev_err_probe(&pdev->dev,rc,"RasterIX DMA initialization failed\n");
}
static int rix_remove(struct platform_device *pdev)
{
    cleanup(platform_get_drvdata(pdev)); return 0;
}
static const struct of_device_id rix_match[] = {{.compatible="zybo,rasterix-dma"},{}};
MODULE_DEVICE_TABLE(of,rix_match);
static struct platform_driver rix_driver = {
    .probe=rix_probe, .remove=rix_remove,
    .driver={.name="zybo-rix-dma",.of_match_table=rix_match,.suppress_bind_attrs=true},
};
module_platform_driver(rix_driver);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Bounded DMA transport for the Zybo RasterIX offscreen renderer");
