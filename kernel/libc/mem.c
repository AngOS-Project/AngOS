#include <stddef.h>
#include <types.h>

void *memset(void *dest, int value, size_t count) {
    unsigned char *ptr = dest;

    while (count--)
        *ptr++ = (unsigned char)value;

    return dest;
}

void *memcpy(void *dest, const void *src, size_t count) {
    unsigned char *d = dest;
    const unsigned char *s = src;

    while (count--)
        *d++ = *s++;

    return dest;
}

int memcmp(const void *a, const void *b, size_t count) {
    const unsigned char *x = a;
    const unsigned char *y = b;

    while (count--) {
        if (*x != *y)
            return (int)*x - (int)*y;
        ++x;
        ++y;
    }

    return 0;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }

    return (unsigned char)*a - (unsigned char)*b;
}

size_t strlen(const char *string) {
    size_t length = 0;
    while (string[length])
        ++length;
    return length;
}

char *strcpy(char *destination, const char *source) {
    char *result = destination;
    while ((*destination++ = *source++) != '\0')
        ;
    return result;
}

char *strncpy(char *destination, const char *source, size_t count) {
    char *result = destination;
    size_t i = 0;
    while (i < count && source[i]) {
        destination[i] = source[i];
        ++i;
    }
    while (i < count)
        destination[i++] = '\0';
    return result;
}
