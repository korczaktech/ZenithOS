#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <time.h>

#define NML_HEAP_SIZE (24u * 1024u * 1024u)
typedef struct { size_t size; size_t capacity; } NmlAllocHeader;
static unsigned char nml_heap[NML_HEAP_SIZE] __attribute__((aligned(16)));
static size_t nml_heap_used;
static int nml_errno_value;
FILE *stderr = (FILE *)0;
FILE *stdout = (FILE *)0;

/* Freestanding stubs for the generated PGO epilogue. */
clock_t clock(void) { return (clock_t)0; }
int atexit(void (*handler)(void)) { (void)handler; return 0; }
char *getenv(const char *name) { (void)name; return NULL; }

static size_t nml_align(size_t n) { return (n + 15u) & ~(size_t)15u; }
void *malloc(size_t size) {
    if (!size) size = 1;
    size = nml_align(size);
    if (size > NML_HEAP_SIZE || nml_heap_used > NML_HEAP_SIZE - sizeof(NmlAllocHeader) - size)
        return NULL;
    NmlAllocHeader *header = (NmlAllocHeader *)(void *)(nml_heap + nml_heap_used);
    header->size = size;
    header->capacity = size;
    nml_heap_used += sizeof(NmlAllocHeader) + size;
    return (void *)(header + 1);
}
void free(void *pointer) { (void)pointer; }
void *realloc(void *pointer, size_t size) {
    if (!pointer) return malloc(size);
    if (!size) return NULL;
    NmlAllocHeader *header = ((NmlAllocHeader *)pointer) - 1;
    size_t capacity = nml_align(size);
    if (capacity <= header->capacity) { header->size = size; return pointer; }
    unsigned char *end = (unsigned char *)(header + 1) + header->capacity;
    if (end == nml_heap + nml_heap_used &&
        capacity - header->capacity <= NML_HEAP_SIZE - nml_heap_used) {
        nml_heap_used += capacity - header->capacity;
        header->capacity = capacity;
        header->size = size;
        return pointer;
    }
    void *replacement = malloc(size);
    if (!replacement) return NULL;
    size_t copy_size = header->size < size ? header->size : size;
    unsigned char *dst = (unsigned char *)replacement;
    unsigned char *src = (unsigned char *)pointer;
    for (size_t i = 0; i < copy_size; ++i) dst[i] = src[i];
    return replacement;
}
void *calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    size_t total = count * size;
    unsigned char *p = (unsigned char *)malloc(total);
    if (!p) return NULL;
    for (size_t i = 0; i < total; ++i) p[i] = 0;
    return p;
}
void *memcpy(void *destination, const void *source, size_t count) {
    unsigned char *d = (unsigned char *)destination;
    const unsigned char *s = (const unsigned char *)source;
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}
void *memmove(void *destination, const void *source, size_t count) {
    unsigned char *d = (unsigned char *)destination;
    const unsigned char *s = (const unsigned char *)source;
    if (d < s) for (size_t i = 0; i < count; ++i) d[i] = s[i];
    else if (d > s) for (size_t i = count; i > 0; --i) d[i - 1] = s[i - 1];
    return destination;
}
void *memset(void *destination, int value, size_t count) {
    unsigned char *d = (unsigned char *)destination;
    for (size_t i = 0; i < count; ++i) d[i] = (unsigned char)value;
    return destination;
}
int memcmp(const void *left, const void *right, size_t count) {
    const unsigned char *a = (const unsigned char *)left;
    const unsigned char *b = (const unsigned char *)right;
    for (size_t i = 0; i < count; ++i) if (a[i] != b[i]) return (int)a[i] - (int)b[i];
    return 0;
}
void *memchr(const void *memory, int value, size_t count) {
    const unsigned char *p = (const unsigned char *)memory;
    for (size_t i = 0; i < count; ++i) if (p[i] == (unsigned char)value) return (void *)(p + i);
    return NULL;
}
size_t strlen(const char *s) { size_t n = 0; if (s) while (s[n]) ++n; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { ++a; ++b; } return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (size_t i=0;i<n;++i) { unsigned char x=a[i],y=b[i]; if(x!=y||!x||!y)return x-y; } return 0; }
char *strcpy(char *d, const char *s) { char *r=d; while ((*d++=*s++)) {} return r; }
char *strncpy(char *d, const char *s, size_t n) { size_t i=0; for(;i<n&&s[i];++i)d[i]=s[i]; for(;i<n;++i)d[i]=0; return d; }
char *strchr(const char *s, int c) { for(;*s;++s)if(*s==(char)c)return (char *)s; return c==0?(char *)s:NULL; }
char *strrchr(const char *s, int c) { const char *last=NULL; for(;*s;++s)if(*s==(char)c)last=s; if(c==0)return (char *)s; return (char *)last; }
char *strstr(const char *s, const char *needle) { if(!*needle)return (char *)s; for(;*s;++s)if(*s==*needle&&strncmp(s,needle,strlen(needle))==0)return (char *)s; return NULL; }
char *strdup(const char *s) { size_t n=strlen(s)+1; char *p=(char *)malloc(n); if(p)memcpy(p,s,n); return p; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f'||c=='\v'; }
int isxdigit(int c) { return isdigit(c)||(c>='a'&&c<='f')||(c>='A'&&c<='F'); }
int tolower(int c) { return c>='A'&&c<='Z'?c+('a'-'A'):c; }
int toupper(int c) { return c>='a'&&c<='z'?c-('a'-'A'):c; }
static size_t nml_number(char *out, uint64_t value, unsigned base, int upper) {
    char tmp[32]; size_t n=0; const char *digits=upper?"0123456789ABCDEF":"0123456789abcdef";
    do { tmp[n++]=digits[value%base]; value/=base; } while(value);
    for(size_t i=0;i<n;++i)out[i]=tmp[n-1-i]; return n;
}
static void nml_emit(char *out,size_t cap,size_t *length,char c) {
    if(cap && *length<cap-1)out[*length]=c;
    ++*length;
}
static void nml_emit_text(char *out,size_t cap,size_t *length,const char *s) {
    if(!s)s="(null)"; while(*s)nml_emit(out,cap,length,*s++);
}
int vsnprintf(char *out,size_t cap,const char *format,va_list args) {
    size_t length=0;
    for(const char *p=format;*p;++p) {
        if(*p!='%'){nml_emit(out,cap,&length,*p);continue;}
        ++p;if(!*p)break;if(*p=='%'){nml_emit(out,cap,&length,'%');continue;}
        int long_count=0;while(*p=='l'){++long_count;++p;}if(*p=='z'){++p;long_count=2;}
        char num[32];size_t n=0;int negative=0;
        switch(*p) {
            case 's': nml_emit_text(out,cap,&length,va_arg(args,const char *));break;
            case 'c': nml_emit(out,cap,&length,(char)va_arg(args,int));break;
            case 'd': case 'i': {
                int64_t v=long_count>=2?va_arg(args,long long):(long_count?va_arg(args,long):va_arg(args,int));
                uint64_t u;if(v<0){negative=1;u=(uint64_t)(-(v+1))+1;}else u=(uint64_t)v;
                n=nml_number(num,u,10,0);if(negative)nml_emit(out,cap,&length,'-');for(size_t i=0;i<n;++i)nml_emit(out,cap,&length,num[i]);break;
            }
            case 'u': case 'x': case 'X': {
                uint64_t v=long_count>=2?va_arg(args,unsigned long long):(long_count?va_arg(args,unsigned long):(long_count==2?va_arg(args,size_t):va_arg(args,unsigned int)));
                n=nml_number(num,v,*p=='u'?10:16,*p=='X');for(size_t i=0;i<n;++i)nml_emit(out,cap,&length,num[i]);break;
            }
            case 'p': { uint64_t v=(uint64_t)(uintptr_t)va_arg(args,void *);nml_emit_text(out,cap,&length,"0x");n=nml_number(num,v,16,0);for(size_t i=0;i<n;++i)nml_emit(out,cap,&length,num[i]);break; }
            default: nml_emit(out,cap,&length,'%');nml_emit(out,cap,&length,*p);break;
        }
    }
    if(cap)out[length<cap?length:cap-1]=0;
    return (int)length;
}
int snprintf(char *out,size_t cap,const char *format,...) { va_list args;va_start(args,format);int n=vsnprintf(out,cap,format,args);va_end(args);return n; }
int printf(const char *format,...) { (void)format; return 0; }
int fprintf(FILE *stream,const char *format,...) { (void)stream;(void)format;return 0; }
int vfprintf(FILE *stream,const char *format,va_list args) { (void)stream;(void)format;(void)args;return 0; }
int puts(const char *s) { (void)s; return 0; }
int putchar(int c) { (void)c; return c; }
int fputs(const char *s,FILE *stream) { (void)s;(void)stream;return 0; }
void perror(const char *s) { (void)s; }
char *realpath(const char *path,char *resolved) { (void)path;(void)resolved;return NULL; }
size_t fwrite(const void *p,size_t size,size_t count,FILE *stream) { (void)p;(void)size;(void)stream;return count; }
size_t fread(void *p,size_t size,size_t count,FILE *stream) { (void)p;(void)size;(void)count;(void)stream;return 0; }
FILE *fopen(const char *path,const char *mode) { (void)path;(void)mode;return NULL; }
int fclose(FILE *stream) { (void)stream;return 0; }
int fseek(FILE *stream,long offset,int origin) { (void)stream;(void)offset;(void)origin;return -1; }
long ftell(FILE *stream) { (void)stream;return -1; }
int *__errno_location(void) { return &nml_errno_value; }
int atoi(const char *s) { return (int)strtol(s,NULL,10); }
long strtol(const char *s,char **end,int base) {
    while(isspace(*s))++s;int neg=0;if(*s=='-'||*s=='+'){neg=*s=='-';++s;}
    if(base==0){base=10;if(s[0]=='0'){base=8;if(s[1]=='x'||s[1]=='X'){base=16;s+=2;}}}
    long v=0;while(*s){int d=isdigit(*s)?*s-'0':(tolower(*s)>='a'&&tolower(*s)<='f'?tolower(*s)-'a'+10:-1);if(d<0||(unsigned)d>=(unsigned)base)break;v=v*base+d;++s;}
    if(end)*end=(char *)s;return neg?-v:v;
}
unsigned long strtoul(const char *s,char **end,int base) { return (unsigned long)strtol(s,end,base); }
unsigned long long strtoull(const char *s,char **end,int base) { return (unsigned long long)strtol(s,end,base); }
void abort(void) { __asm__ volatile("mov $4, %%rax; mov $127, %%rdi; int $0x80" ::: "rax","rdi","memory"); for(;;){} }
void exit(int status) { __asm__ volatile("mov $4, %%rax; int $0x80" : : "D"((uint64_t)status) : "rax","rcx","r11","memory"); for(;;){} }
void _Exit(int status) { exit(status); }
void __stack_chk_fail(void) { exit(126); }
void __assert_fail(const char *a,const char *b,unsigned int c,const char *d) { (void)a;(void)b;(void)c;(void)d;exit(125); }
void *__dso_handle;
int __cxa_atexit(void (*fn)(void *),void *arg,void *dso) { (void)fn;(void)arg;(void)dso;return 0; }
void __cxa_finalize(void *dso) { (void)dso; }

clock_t clock(void) { return (clock_t)0; }
int atexit(void (*function)(void)) { (void)function; return 0; }
char *getenv(const char *name) { (void)name; return NULL; }
