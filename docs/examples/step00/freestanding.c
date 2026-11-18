/* freestanding.c：只用 gcc 自己附的標頭（不需要 libc），裸機也能編 */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

uint32_t counter;
bool     ready;

uint32_t next(void) {
    counter++;
    return counter;
}
