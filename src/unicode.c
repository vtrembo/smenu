#include "unicode.h"

int utf8_char_len(const char *s)
{
    unsigned char c = (unsigned char)*s;
    if (c < 0x80) {
        return 1;
    }
    if ((c & 0xE0) == 0xC0) {
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        return 3;
    }
    if ((c & 0xF8) == 0xF0) {
        return 4;
    }
    return 1;
}

int utf8_prev(const char *s, int pos)
{
    if (pos <= 0) {
        return 0;
    }
    pos--;
    while (pos > 0 && ((unsigned char)s[pos] & 0xC0) == 0x80) {
        pos--;
    }
    return pos;
}

int utf8_next(const char *s, int pos, int len)
{
    if (pos >= len) {
        return len;
    }
    return pos + utf8_char_len(&s[pos]);
}

int utf8_char_count(const char *s, int byte_len)
{
    int count = 0;
    int i = 0;
    while (i < byte_len) {
        i = utf8_next(s, i, byte_len);
        count++;
    }
    return count;
}
