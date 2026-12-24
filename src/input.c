#include "ck.h"

#include <string.h>

/* Never reads past n, and always takes at least one byte or asks for more. */
size_t ck_input_next(const char* b, size_t n, ck_input* in) {
    memset(in, 0, sizeof(*in));
    if (n == 0) return 0;
    if (b[0] != '\x1b') { in->key = (unsigned char)b[0]; return 1; }
    if (n == 1) { in->key = 27; return 1; }
    if (b[1] != '[') { in->key = 0; return 2; }
    size_t i = 2;
    while (i < n && !(b[i] >= '@' && b[i] <= '~')) i++;
    if (i >= n) return n > 48 ? n : 0;
    if (b[2] == '<' && (b[i] == 'M' || b[i] == 'm')) {
        int v[3] = {0, 0, 0}, k = 0;
        for (size_t j = 3; j < i && k < 3; j++) {
            if (b[j] == ';') k++;
            else if (b[j] >= '0' && b[j] <= '9' && v[k] < 10000) v[k] = v[k] * 10 + (b[j] - '0');
        }
        in->mouse = 1;
        in->button = v[0]; in->x = v[1] - 1; in->y = v[2] - 1;
        in->press = b[i] == 'M' && !(v[0] & 32) && (v[0] & 3) != 3;
    }
    return i + 1;
}
