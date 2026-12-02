#include <zenith/process/process.hpp>
namespace zenith::process {
u64 current_process_id() { return 0; }
[[noreturn]] void exit_current(i64) { for (;;) {} }
}
