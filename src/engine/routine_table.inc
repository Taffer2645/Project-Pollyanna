/* {bank or -1 for fixed, CPU address, function, name}. Entries are added
 * as routines reached through data are ported. */
FIXED(Waste12Cycles, Waste12Cycles),
FIXED(B31_0d22, B31_0d22),
FIXED(B31_0d62, B31_0d62),
FIXED(B31_0d9b, B31_0d9b),
FIXED(B31_0dcb, B31_0dcb),
FIXED(B31_176a, B31_176a),
/* MOTHER (Japan)'s menu IRQs (engine/irq_jp.c); no address in the US table. */
FIXED(commands_irq, commands_irq),
FIXED(cashbox_irq, cashbox_irq),
FIXED(eightwindow_irq, eightwindow_irq),
FIXED(dialogue_irq, dialogue_irq),
FIXED(shopitems_irq, shopitems_irq),
FIXED(longwindow_irq, longwindow_irq),
