#pragma once
#ifdef FM1_HOST_TEST
#include_next <string.h>
#else
#include <stddef.h>
void *memcpy(void *,const void *,unsigned);
void *memmove(void *,const void *,unsigned);
void *memset(void *,int,unsigned);
int memcmp(const void *,const void *,unsigned);
size_t strlen(const char *);
char *strchr(const char *,int);
char *strcpy(char *,const char *);
int strcmp(const char *,const char *);
int strncmp(const char *,const char *,size_t);
#endif
