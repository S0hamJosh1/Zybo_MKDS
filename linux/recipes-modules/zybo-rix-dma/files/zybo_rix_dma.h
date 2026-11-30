/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef ZYBO_RIX_DMA_H
#define ZYBO_RIX_DMA_H
#include <linux/types.h>
#include <linux/ioctl.h>
#define ZYBO_DMA_ABI 1u
#define ZYBO_DMA_BUFFERS 3u
#define ZYBO_DMA_BYTES (1024u * 1024u)
struct zybo_dma_info { __u32 abi, buffers, bytes; };
struct zybo_dma_transfer { __u32 index, length; };
#define ZYBO_DMA_INFO _IOR('Z', 0x40, struct zybo_dma_info)
#define ZYBO_DMA_START _IOW('Z', 0x41, struct zybo_dma_transfer)
#define ZYBO_DMA_WAIT _IO('Z', 0x42)
#endif
