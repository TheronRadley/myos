/*
 * kernel/virtio_blk.h - minimal virtio-blk (legacy PCI) driver
 */
#ifndef MYOS_KERNEL_VIRTIO_BLK_H
#define MYOS_KERNEL_VIRTIO_BLK_H

#include <kernel/types.h>

int virtio_blk_init(uint64_t hhdm_offset);

#endif /* MYOS_KERNEL_VIRTIO_BLK_H */
