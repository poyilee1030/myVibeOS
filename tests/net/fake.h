/* fake.h — 在主機上編譯 kernel/tcp.c 時，最先讀進來的（gcc -include）：關中斷是特權指令，主機的程式不能用 */
#define IO_H
static inline unsigned irq_save(void) { return 0; }
static inline void irq_restore(unsigned flags) { (void)flags; }
