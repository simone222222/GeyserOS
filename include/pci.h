#ifndef GEYSEROS_PCI_H
#define GEYSEROS_PCI_H

#include <stdbool.h>
#include <stdint.h>

#define PCI_MAX_DEVICES 32

typedef struct pci_device {
    uint8_t  bus;
    uint8_t  slot;
    uint8_t  func;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t  class_code;
    uint8_t  subclass;
    uint8_t  prog_if;
    uint32_t bar0;
} pci_device_t;

void                pci_init(void);
uint32_t            pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset);
uint32_t            pci_get_device_count(void);
const pci_device_t *pci_get_device(uint32_t index);
uint32_t            pci_find_bga_framebuffer(void);
const char         *pci_class_name(uint8_t class_code, uint8_t subclass);

#endif /* GEYSEROS_PCI_H */
