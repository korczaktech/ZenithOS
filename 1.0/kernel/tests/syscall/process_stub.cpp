#include <zenith/process/process.hpp>
namespace {
zenith::u64 test_process_id=0;
zenith::u8 test_user_memory[65536]{};
}
extern "C" void syscall_test_set_process_id(zenith::u64 id) { test_process_id=id; }
namespace zenith::process {
u64 current_process_id() { return test_process_id; }
bool validate_user_buffer(u64 process_id,u64 address,u64 size,bool writable) {
    (void)writable;
    return process_id==test_process_id&&process_id&&address>=0x1000&&
        address-0x1000<=sizeof(test_user_memory)&&
        size<=sizeof(test_user_memory)-(address-0x1000);
}
bool copy_from_user(u64 process_id,u64 source,void* destination,u64 size) {
    if(process_id!=test_process_id||!process_id||!destination||source<0x1000||
       source-0x1000>sizeof(test_user_memory)||size>sizeof(test_user_memory)-(source-0x1000))
        return false;
    auto* output=static_cast<u8*>(destination);
    for(u64 i=0;i<size;++i) output[i]=test_user_memory[source-0x1000+i];
    return true;
}
bool copy_to_user(u64 process_id,u64 destination,const void* source,u64 size) {
    if(process_id!=test_process_id||!process_id||!source||destination<0x1000||
       destination-0x1000>sizeof(test_user_memory)||size>sizeof(test_user_memory)-(destination-0x1000))
        return false;
    const auto* input=static_cast<const u8*>(source);
    for(u64 i=0;i<size;++i) test_user_memory[destination-0x1000+i]=input[i];
    return true;
}
[[noreturn]] void exit_current(i64) { for (;;) {} }
}