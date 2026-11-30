#include <pci.h>
#include <io.h>
#include <string.h>
#include <log.h>

static pci_device_t g_devices[PCI_MAX_DEVICES];
static uint32_t     g_device_count = 0;

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31)
                  | ((uint32_t)bus  << 16)
                  | ((uint32_t)slot << 11)
                  | ((uint32_t)func << 8)
                  | ((uint32_t)offset & 0xFCU);
    outl(0xCF8, addr);
    return inl(0xCFC);
}

const char *pci_class_name(uint8_t class_code, uint8_t subclass) {
    switch (class_code) {
        case 0x01:
            if (subclass == 0x01) return "IDE Storage";
            if (subclass == 0x06) return "SATA AHCI";
            return "Mass Storage";
        case 0x02:
            if (subclass == 0x00) return "Ethernet NIC";
            return "Network Controller";
        case 0x03:
            if (subclass == 0x00) return "VGA/VBE Display";
            return "Display Controller";
        case 0x04: return "Multimedia Audio";
        case 0x06:
            if (subclass == 0x00) return "Host Bridge";
            if (subclass == 0x01) return "ISA Bridge";
            if (subclass == 0x80) return "ACPI/Other Bridge";
            return "PCI Bridge";
        case 0x0C:
            if (subclass == 0x03) return "USB Controller";
            return "Serial Bus";
        default:   return "PCI Device";
    }
}

void pci_init(void) {
    g_device_count = 0;
    memset(g_devices, 0, sizeof(g_devices));

    for (uint16_t bus = 0; bus < 8; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id0 = pci_config_read32((uint8_t)bus, slot, 0, 0x00);
            uint16_t vendor0 = (uint16_t)(id0 & 0xFFFFU);
            if (vendor0 == 0xFFFFU || vendor0 == 0x0000U) continue;

            uint32_t hdr = pci_config_read32((uint8_t)bus, slot, 0, 0x0C);
            uint8_t max_func = ((hdr >> 16) & 0x80U) ? 8 : 1;

            for (uint8_t func = 0; func < max_func; func++) {
                uint32_t id = pci_config_read32((uint8_t)bus, slot, func, 0x00);
                uint16_t vendor = (uint16_t)(id & 0xFFFFU);
                uint16_t device = (uint16_t)((id >> 16) & 0xFFFFU);
                if (vendor == 0xFFFFU || vendor == 0x0000U) continue;

                if (g_device_count < PCI_MAX_DEVICES) {
                    uint32_t cls  = pci_config_read32((uint8_t)bus, slot, func, 0x08);
                    uint32_t bar0 = pci_config_read32((uint8_t)bus, slot, func, 0x10);
                    pci_device_t *d = &g_devices[g_device_count++];
                    d->bus        = (uint8_t)bus;
                    d->slot       = slot;
                    d->func       = func;
                    d->vendor_id  = vendor;
                    d->device_id  = device;
                    d->class_code = (uint8_t)((cls >> 24) & 0xFFU);
                    d->subclass   = (uint8_t)((cls >> 16) & 0xFFU);
                    d->prog_if    = (uint8_t)((cls >> 8) & 0xFFU);
                    d->bar0       = bar0 & 0xFFFFFFF0U;
                }
            }
        }
    }

    KLOG_OK("PCI", "Enumerated %u PCI devices", g_device_count);
}

uint32_t pci_get_device_count(void) {
    return g_device_count;
}

const pci_device_t *pci_get_device(uint32_t index) {
    if (index >= g_device_count) return NULL;
    return &g_devices[index];
}

uint32_t pci_find_bga_framebuffer(void) {
    for (uint32_t i = 0; i < g_device_count; i++) {
        const pci_device_t *d = &g_devices[i];
        /* QEMU/Bochs stdvga (1234:1111) or VirtualBox VBE (80EE:BEEF) */
        if ((d->vendor_id == 0x1234U && d->device_id == 0x1111U) ||
            (d->vendor_id == 0x80EEU && d->device_id == 0xBEEFU)) {
            if (d->bar0 != 0) return d->bar0;
        }
    }
    /* Fallback: any VGA display controller with a valid MMIO BAR0 */
    for (uint32_t i = 0; i < g_device_count; i++) {
        const pci_device_t *d = &g_devices[i];
        if (d->class_code == 0x03 && d->bar0 >= 0xC0000000U) {
            return d->bar0;
        }
    }
    return 0xE0000000U;
}
