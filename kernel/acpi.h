/* =============================================================================
 * acpi.h — 從 ACPI 的表找出有幾顆 CPU（Step 40）
 * =============================================================================
 *  韌體開機時在記憶體裡放了一組表，描述這台機器。這裡只看一張：MADT（簽名 "APIC"），
 *  它列出每一顆 CPU 的 local APIC ID，也就是之後用中斷叫醒它時要寫的收件人。
 * ========================================================================== */
#ifndef ACPI_H
#define ACPI_H

#include "types.h"

struct acpi_cpus {
    uint32_t lapic;               /* local APIC 暫存器的實體位址 */
    uint32_t count;               /* 表上列了幾顆插著的；可能比 max 大，多的沒有抄 */
};

/* 把每一顆的 APIC ID 抄進 ids（最多 max 個）。0；沒有表或表是壞的回 -1 */
int acpi_find_cpus(struct acpi_cpus *out, uint8_t *ids, uint32_t max);

#endif /* ACPI_H */
