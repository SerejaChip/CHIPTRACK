/* Freestanding C operations absent from the base's small libc. */
#include <stddef.h>
#include <stdint.h>
void *memmove(void *dst,const void *src,unsigned n){
    unsigned char *d=dst;const unsigned char *s=src;
    if((uintptr_t)d<(uintptr_t)s){for(unsigned i=0;i<n;++i)d[i]=s[i];}
    else if((uintptr_t)d>(uintptr_t)s){while(n){--n;d[n]=s[n];}}return dst;
}
size_t strlen(const char *s){size_t n=0;while(s[n])++n;return n;}
char *strchr(const char *s,int c){do{if(*s==(char)c)return (char *)s;}while(*s++);return 0;}
char *strcpy(char *d,const char *s){char *out=d;while((*d++=*s++));return out;}
int strcmp(const char *a,const char *b){while(*a&&*a==*b){++a;++b;}return (unsigned char)*a-(unsigned char)*b;}
int strncmp(const char *a,const char *b,size_t n){while(n){if(*a!=*b||!*a)return (unsigned char)*a-(unsigned char)*b;++a;++b;--n;}return 0;}
