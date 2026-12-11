/*
 * kernel/arch/x86_64/virtio_blk.c - minimal virtio-blk legacy PCI driver
 *
 * Supports legacy (transitional) virtio-blk over PCI I/O BAR (BAR0).
 * Polling-only, single request at a time. Intended as a Phase 4 block-device
 * proof (QEMU: -device virtio-blk-pci,disable-modern=on).
 */

#include <kernel/virtio_blk.h>
#include <kernel/block.h>
#include <kernel/pci.h>
#include <kernel/io.h>
#include <kernel/pmm.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#define VIRTIO_VENDOR_ID        0x1AF4
#define VIRTIO_BLK_DEVICE_LEGACY 0x1001

/* Legacy virtio PCI I/O register offsets */
#define VIRTIO_PCI_HOST_FEATURES  0x00
#define VIRTIO_PCI_GUEST_FEATURES 0x04
#define VIRTIO_PCI_QUEUE_PFN      0x08
#define VIRTIO_PCI_QUEUE_NUM      0x0C
#define VIRTIO_PCI_QUEUE_SEL      0x0E
#define VIRTIO_PCI_QUEUE_NOTIFY   0x10
#define VIRTIO_PCI_STATUS         0x12
#define VIRTIO_PCI_ISR            0x13
#define VIRTIO_PCI_CONFIG         0x14

/* Device status bits */
#define VIRTIO_STATUS_ACKNOWLEDGE 1
#define VIRTIO_STATUS_DRIVER      2
#define VIRTIO_STATUS_DRIVER_OK   4
#define VIRTIO_STATUS_FAILED      128

/* Virtqueue descriptor flags */
#define VIRTQ_DESC_F_NEXT  1
#define VIRTQ_DESC_F_WRITE 2

/* Virtio-blk request types */
#define VIRTIO_BLK_T_IN  0 /* read */
#define VIRTIO_BLK_T_OUT 1 /* write */

#define VIRTIO_BLK_S_OK     0
#define VIRTIO_BLK_S_IOERR  1
#define VIRTIO_BLK_S_UNSUPP 2

struct virtq_desc {
    uint64_t addr;
    uint32_t len;
    uint16_t flags;
    uint16_t next;
} __attribute__((packed));

struct virtq_avail {
    uint16_t flags;
    uint16_t idx;
    uint16_t ring[];
    /* followed by uint16_t used_event; */
} __attribute__((packed));

struct virtq_used_elem {
    uint32_t id;
    uint32_t len;
} __attribute__((packed));

struct virtq_used {
    uint16_t flags;
    uint16_t idx;
    struct virtq_used_elem ring[];
    /* followed by uint16_t avail_event; */
} __attribute__((packed));

struct virtio_blk_req_hdr {
    uint32_t type;
    uint32_t reserved;
    uint64_t sector;
} __attribute__((packed));

struct virtio_blk_dev {
    uint16_t io_base;
    uint16_t queue_size;
    uint64_t queue_phys;
    uint8_t *queue_virt;
    struct virtq_desc *desc;
    struct virtq_avail *avail;
    struct virtq_used *used;
    uint16_t last_used_idx;
    uint64_t hhdm_offset;

    /* Single in-flight request buffers (physically accessible via HHDM). */
    uint64_t req_phys;
    uint8_t *req_virt;
    struct virtio_blk_req_hdr *req_hdr;
    uint8_t *req_data;
    uint8_t *req_status;

    struct block_device blk;
    int ready;
};

static struct virtio_blk_dev g_vblk;

static inline uint64_t virt_to_phys(struct virtio_blk_dev *d, void *ptr) {
    return (uint64_t)(uintptr_t)ptr - d->hhdm_offset;
}

static inline void mb(void) { __asm__ volatile ("" ::: "memory"); }

static uint32_t virtq_avail_size(uint16_t qsz) {
    return (uint32_t)(4u + 2u * (uint32_t)qsz + 2u);
}

static uint32_t virtq_used_offset(uint16_t qsz) {
    uint32_t off = 16u * (uint32_t)qsz + virtq_avail_size(qsz);
    /* align to 4096 */
    off = (off + 4095u) & ~4095u;
    return off;
}

static uint32_t virtq_total_size(uint16_t qsz) {
    uint32_t used_off = virtq_used_offset(qsz);
    uint32_t used_size = 4u + 8u * (uint32_t)qsz + 2u;
    return (used_off + used_size + 4095u) & ~4095u;
}

static void virtio_blk_reset(struct virtio_blk_dev *d) {
    outb((uint16_t)(d->io_base + VIRTIO_PCI_STATUS), 0);
}

static uint8_t virtio_blk_status(struct virtio_blk_dev *d) {
    return inb((uint16_t)(d->io_base + VIRTIO_PCI_STATUS));
}

static void virtio_blk_add_status(struct virtio_blk_dev *d, uint8_t bits) {
    outb((uint16_t)(d->io_base + VIRTIO_PCI_STATUS), (uint8_t)(virtio_blk_status(d) | bits));
}

static int virtio_blk_setup_queue(struct virtio_blk_dev *d) {
    outw((uint16_t)(d->io_base + VIRTIO_PCI_QUEUE_SEL), 0);
    uint16_t qsz = inw((uint16_t)(d->io_base + VIRTIO_PCI_QUEUE_NUM));
    if (qsz == 0 || qsz == 0xFFFF) {
        kprintf("[virtio-blk] invalid queue size %u\n", (unsigned)qsz);
        return -1;
    }
    /* Legacy virtio: queue size is device-defined; use it as-is. */
    d->queue_size = qsz;
    kprintf("[virtio-blk] queue size=%u\n", (unsigned)qsz);

    uint32_t total = virtq_total_size(qsz);
    uint32_t pages = (total + 4095u) / 4096u;
    uint64_t phys = pmm_alloc_frames(pages);
    if (phys == 0) {
        kprintf("[virtio-blk] failed to allocate queue memory (%u pages)\n", (unsigned)pages);
        return -1;
    }
    d->queue_phys = phys;
    d->queue_virt = (uint8_t *)(uintptr_t)(d->hhdm_offset + phys);
    k_memset(d->queue_virt, 0, pages * 4096u);

    d->desc = (struct virtq_desc *)d->queue_virt;
    d->avail = (struct virtq_avail *)(d->queue_virt + 16 * qsz);
    d->used = (struct virtq_used *)(d->queue_virt + virtq_used_offset(qsz));
    d->last_used_idx = 0;

    /* Tell device the queue physical page frame number. */
    outl((uint16_t)(d->io_base + VIRTIO_PCI_QUEUE_PFN), (uint32_t)(phys / 4096u));

    /* Allocate request buffer (1 page): header + data + status. */
    uint64_t req_phys = pmm_alloc_frames(1);
    if (req_phys == 0) {
        kprintf("[virtio-blk] failed to allocate request buffer\n");
        return -1;
    }
    d->req_phys = req_phys;
    d->req_virt = (uint8_t *)(uintptr_t)(d->hhdm_offset + req_phys);
    k_memset(d->req_virt, 0, 4096);
    d->req_hdr = (struct virtio_blk_req_hdr *)d->req_virt;
    d->req_data = d->req_virt + 16;
    d->req_status = d->req_virt + 16 + 512;

    return 0;
}

static int virtio_blk_rw(struct block_device *blk, uint64_t lba, uint32_t count, void *buf, int write) {
    struct virtio_blk_dev *d = (struct virtio_blk_dev *)blk->driver_data;
    if (!d || !d->ready) return -1;
    if (count != 1) {
        /* Minimal driver: single-sector transfers only. */
        return -1;
    }

    d->req_hdr->type = write ? VIRTIO_BLK_T_OUT : VIRTIO_BLK_T_IN;
    d->req_hdr->reserved = 0;
    d->req_hdr->sector = lba;
    *d->req_status = 0xFF;

    if (write) {
        k_memcpy(d->req_data, buf, 512);
    } else {
        k_memset(d->req_data, 0, 512);
    }

    /* Descriptor 0: header (device-readable) */
    d->desc[0].addr = virt_to_phys(d, d->req_hdr);
    d->desc[0].len = sizeof(struct virtio_blk_req_hdr);
    d->desc[0].flags = VIRTQ_DESC_F_NEXT;
    d->desc[0].next = 1;

    /* Descriptor 1: data */
    d->desc[1].addr = virt_to_phys(d, d->req_data);
    d->desc[1].len = 512;
    d->desc[1].flags = VIRTQ_DESC_F_NEXT | (write ? 0 : VIRTQ_DESC_F_WRITE);
    d->desc[1].next = 2;

    /* Descriptor 2: status (device-writable) */
    d->desc[2].addr = virt_to_phys(d, d->req_status);
    d->desc[2].len = 1;
    d->desc[2].flags = VIRTQ_DESC_F_WRITE;
    d->desc[2].next = 0;

    uint16_t avail_idx = d->avail->idx;
    d->avail->ring[avail_idx % d->queue_size] = 0;
    mb();
    d->avail->idx = (uint16_t)(avail_idx + 1);
    mb();

    /* Notify queue 0 */
    outw((uint16_t)(d->io_base + VIRTIO_PCI_QUEUE_NOTIFY), 0);

    /* Poll for completion. */
    for (volatile uint32_t spin = 0; spin < 5000000u; spin++) {
        mb();
        uint16_t used_idx = *(volatile uint16_t *)&d->used->idx;
        if (used_idx != d->last_used_idx) {
            d->last_used_idx = used_idx;
            if (*d->req_status != VIRTIO_BLK_S_OK) {
                kprintf("[virtio-blk] I/O error status=%u lba=%lu\n",
                        (unsigned)*d->req_status, (unsigned long)lba);
                return -1;
            }
            if (!write) {
                k_memcpy(buf, d->req_data, 512);
            }
            return 0;
        }
        __asm__ volatile ("pause");
    }

    kprintf("[virtio-blk] timeout lba=%lu used_idx=%u last=%u status=0x%x isr=0x%x\n",
            (unsigned long)lba, (unsigned)d->used->idx, (unsigned)d->last_used_idx,
            (unsigned)*d->req_status, (unsigned)inb((uint16_t)(d->io_base + VIRTIO_PCI_ISR)));
    return -1;
}

static int virtio_blk_read(struct block_device *blk, uint64_t lba, uint32_t count, void *buf) {
    uint8_t *p = (uint8_t *)buf;
    for (uint32_t i = 0; i < count; i++) {
        if (virtio_blk_rw(blk, lba + i, 1, p + i * 512, 0) != 0) return -1;
    }
    return 0;
}

static int virtio_blk_write(struct block_device *blk, uint64_t lba, uint32_t count, const void *buf) {
    const uint8_t *p = (const uint8_t *)buf;
    for (uint32_t i = 0; i < count; i++) {
        if (virtio_blk_rw(blk, lba + i, 1, (void *)(uintptr_t)(p + i * 512), 1) != 0) return -1;
    }
    return 0;
}

int virtio_blk_init(uint64_t hhdm_offset) {
    k_memset(&g_vblk, 0, sizeof(g_vblk));
    g_vblk.hhdm_offset = hhdm_offset;

    /* Find virtio-blk legacy PCI device. */
    const struct pci_device *pci = NULL;
    for (size_t i = 0; i < pci_device_count(); i++) {
        const struct pci_device *d = pci_get_device(i);
        if (d && d->vendor_id == VIRTIO_VENDOR_ID && d->device_id == VIRTIO_BLK_DEVICE_LEGACY) {
            pci = d;
            break;
        }
    }
    if (!pci) {
        kprintf("[virtio-blk] no legacy virtio-blk PCI device found\n");
        return -1;
    }

    uint32_t bar0 = pci_config_read32(pci->bus, pci->slot, pci->func, 0x10);
    if ((bar0 & 0x1) == 0) {
        kprintf("[virtio-blk] BAR0 is MMIO (expected legacy I/O BAR)\n");
        return -1;
    }
    g_vblk.io_base = (uint16_t)(bar0 & 0xFFFCu);
    if (g_vblk.io_base == 0) {
        kprintf("[virtio-blk] BAR0 I/O base is zero\n");
        return -1;
    }

    /* Enable PCI I/O space + bus mastering. */
    uint16_t cmd = pci_config_read16(pci->bus, pci->slot, pci->func, 0x04);
    cmd |= 0x0005; /* I/O space + bus master */
    pci_config_write16(pci->bus, pci->slot, pci->func, 0x04, cmd);

    kprintf("[virtio-blk] found %02x:%02x.%u io_base=0x%x\n",
            (unsigned)pci->bus, (unsigned)pci->slot, (unsigned)pci->func,
            (unsigned)g_vblk.io_base);

    /* Reset + acknowledge + driver. */
    virtio_blk_reset(&g_vblk);
    virtio_blk_add_status(&g_vblk, VIRTIO_STATUS_ACKNOWLEDGE);
    virtio_blk_add_status(&g_vblk, VIRTIO_STATUS_DRIVER);

    /* Accept no advanced features for minimal legacy driver. */
    (void)inl((uint16_t)(g_vblk.io_base + VIRTIO_PCI_HOST_FEATURES));
    outl((uint16_t)(g_vblk.io_base + VIRTIO_PCI_GUEST_FEATURES), 0);

    if (virtio_blk_setup_queue(&g_vblk) != 0) {
        virtio_blk_add_status(&g_vblk, VIRTIO_STATUS_FAILED);
        return -1;
    }

    virtio_blk_add_status(&g_vblk, VIRTIO_STATUS_DRIVER_OK);

    /* Read capacity (64-bit, at config offset 0). */
    uint32_t cap_lo = inl((uint16_t)(g_vblk.io_base + VIRTIO_PCI_CONFIG + 0));
    uint32_t cap_hi = inl((uint16_t)(g_vblk.io_base + VIRTIO_PCI_CONFIG + 4));
    uint64_t capacity = ((uint64_t)cap_hi << 32) | cap_lo;

    g_vblk.blk.sector_size = 512;
    g_vblk.blk.sector_count = capacity;
    g_vblk.blk.read = virtio_blk_read;
    g_vblk.blk.write = virtio_blk_write;
    g_vblk.blk.driver_data = &g_vblk;
    k_memcpy(g_vblk.blk.name, "virtio-blk0", 12);
    g_vblk.ready = 1;

    if (block_register(&g_vblk.blk) != 0) {
        kprintf("[virtio-blk] failed to register block device\n");
        g_vblk.ready = 0;
        return -1;
    }

    kprintf("[virtio-blk] ready (capacity=%lu sectors, %lu MiB)\n",
            (unsigned long)capacity,
            (unsigned long)((capacity * 512) / (1024 * 1024)));
    return 0;
}
