#pragma once
/* Ported routines reachable through stored addresses (routine_table.inc). */
void Waste12Cycles(void);
/* battle_fixed.c: raster IRQs and the battle post-NMI hook */
void B31_0d22(void);
void B31_0d62(void);
void B31_0d9b(void);
void B31_0dcb(void);
void B31_176a(void);

/* engine/irq_jp.c */
void commands_irq(void);
void cashbox_irq(void);
void eightwindow_irq(void);
void dialogue_irq(void);
void shopitems_irq(void);
void longwindow_irq(void);
