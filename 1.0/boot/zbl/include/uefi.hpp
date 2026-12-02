#pragma once
#include <stdint.h>
using EFI_STATUS=uint64_t;using EFI_HANDLE=void*;using EFI_UINTN=uint64_t;using EFI_CHAR16=const char16_t;
struct EFI_GUID{uint32_t a;uint16_t b,c;uint8_t d[8];};
struct EFI_TABLE_HEADER{uint64_t sig;uint32_t rev,size,crc,res;};
struct EFI_MEMORY_DESCRIPTOR{uint32_t type,pad;uint64_t physical,virtual_,pages,attributes;};
struct EFI_FILE_PROTOCOL;
using FILE_OPEN=EFI_STATUS(*)(EFI_FILE_PROTOCOL*,EFI_FILE_PROTOCOL**,EFI_CHAR16*,uint64_t,uint64_t);
using FILE_CLOSE=EFI_STATUS(*)(EFI_FILE_PROTOCOL*);
using FILE_READ=EFI_STATUS(*)(EFI_FILE_PROTOCOL*,EFI_UINTN*,void*);
using FILE_INFO=EFI_STATUS(*)(EFI_FILE_PROTOCOL*,EFI_GUID*,EFI_UINTN*,void*);
struct EFI_FILE_PROTOCOL{uint64_t revision;FILE_OPEN open;FILE_CLOSE close;void* del;FILE_READ read;void* write;void* getpos;void* setpos;FILE_INFO getinfo;void* setinfo;void* flush;void* openex;void* readex;void* writeex;void* flushex;};
struct EFI_SIMPLE_FS{uint64_t revision;EFI_STATUS(*open_volume)(EFI_SIMPLE_FS*,EFI_FILE_PROTOCOL**);};
struct EFI_GOP_INFO{uint32_t version,width,height,format,mask[4],stride;};
struct EFI_GOP_MODE{uint32_t max,mode;EFI_GOP_INFO* info;uint64_t info_size,fb_base,fb_size;};
struct EFI_GOP{void* query;void* set;void* blt;EFI_GOP_MODE* mode;};
struct EFI_CONFIG{EFI_GUID guid;void* table;};
struct EFI_SYSTEM_TABLE;\nusing HANDLE_PROTOCOL=EFI_STATUS(*)(EFI_HANDLE,EFI_GUID*,void**);\nstruct EFI_LOADED_IMAGE{uint32_t revision;EFI_HANDLE parent;EFI_SYSTEM_TABLE* system;EFI_HANDLE device;void* path;void* reserved;uint32_t options_size;EFI_CHAR16* options;void* image_base;uint64_t image_size;uint32_t code_type,data_type;EFI_STATUS(*unload)(EFI_HANDLE);};\nstruct EFI_SYSTEM_TABLE{EFI_TABLE_HEADER hdr;EFI_CHAR16* vendor;uint32_t revision;EFI_HANDLE cin_handle;void* cin;EFI_HANDLE cout_handle;void* cout;EFI_HANDLE err_handle;void* err;void* runtime;void* boot;uint64_t config_count;EFI_CONFIG* config;};
using ALLOC_PAGES=EFI_STATUS(*)(uint32_t,uint32_t,uint64_t,uint64_t*);
using GET_MAP=EFI_STATUS(*)(EFI_UINTN*,EFI_MEMORY_DESCRIPTOR*,EFI_UINTN*,EFI_UINTN*,uint32_t*);
using ALLOC_POOL=EFI_STATUS(*)(uint32_t,EFI_UINTN,void**);
using LOCATE=EFI_STATUS(*)(EFI_GUID*,void*,void**);
using EXIT_BOOT=EFI_STATUS(*)(EFI_HANDLE,EFI_UINTN);
struct EFI_BOOT_SERVICES{EFI_TABLE_HEADER hdr;void* raise;void* restore;ALLOC_PAGES alloc_pages;void* free_pages;GET_MAP get_map;ALLOC_POOL alloc_pool;void* free_pool;void* create;void* timer;void* wait;void* signal;void* close;void* check;void* install;void* reinstall;void* uninstall;HANDLE_PROTOCOL handle;void* reserved;void* notify;void* locate_handle;void* locate_path;void* install_config;void* load;void* start;void* exit;void* unload;EXIT_BOOT exit_boot;void* monotonic;void* stall;void* watchdog;void* connect;void* disconnect;void* open;void* close_protocol;void* open_info;void* protocols;void* locate_buffer;LOCATE locate;};
inline EFI_BOOT_SERVICES* services(EFI_SYSTEM_TABLE*s){return static_cast<EFI_BOOT_SERVICES*>(s->boot);}
inline void say(const char*s){while(*s)__asm__ volatile("outb %0,$0xe9"::"a"(*s++));}
[[noreturn]] inline void stop(){for(;;)__asm__ volatile("cli; hlt");}
