#ifndef SMENU_UNICODE_H
#define SMENU_UNICODE_H

#include <stddef.h>

int utf8_char_len(const char *s);
int utf8_prev(const char *s, int pos);
int utf8_next(const char *s, int pos, int len);
int utf8_char_count(const char *s, int byte_len);

#endif
