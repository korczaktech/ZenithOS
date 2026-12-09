#pragma once
#include <zenith/types.hpp>

namespace zenith::network::dhcpv6 {
enum class Status : u8 { Success, InvalidArgument, Truncated, Malformed, NotFound, BufferTooSmall };
struct Message { u8 type; u32 transaction_id; const u8* options; u16 options_size; };
struct Option { u16 code; const u8* data; u16 length; };
struct Cursor { const u8* data; u16 size; u16 offset; };
Status parse(const void* packet,u32 size,Message* output);
void cursor_init(const Message& message,Cursor* cursor);
Status next_option(Cursor* cursor,Option* output);
Status find_option(const Message& message,u16 code,Option* output);
Status validate_client_id(const Option& option);
Status validate_server_id(const Option& option);
Status validate_ia_na(const Option& option);
Status build_message(u8 type,u32 transaction_id,const Option* options,u16 option_count,
                     void* output,u32 capacity,u32* written);
}