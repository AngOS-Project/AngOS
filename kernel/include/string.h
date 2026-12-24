#ifndef KERNEL_STRING_H
#define KERNEL_STRING_H

#include <types.h>
#include <stddef.h>

void *memset(void *dest, int value, size_t count);
void *memcpy(void *dest, const void *src, size_t count);
int memcmp(const void *a, const void *b, size_t count);
int strcmp(const char *a, const char *b);
size_t strlen(const char *string);
char *strcpy(char *destination, const char *source);
char *strncpy(char *destination, const char *source, size_t count);

#endif