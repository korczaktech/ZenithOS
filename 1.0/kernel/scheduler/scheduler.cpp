#include <zenith/kernel/scheduler.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/smp/topology.hpp>
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
extern "C" void zenith_arch_set_kernel_stack(zenith::u64 stack_top);
extern "C" void zenith_process_on_thread_scheduled(zenith::u64 thread_id);
extern "C" void zenith_process_on_thread_descheduled(zenith::u64 thread_id);
#endif
namespace zenith::kernel::scheduler {
namespace {
constexpr u32 kMaximumApicIds=256;
constexpr u32 kUnassignedCpu=0xFFFFFFFFU;
struct Thread {
    u64 id;
    ThreadState state;
    ThreadEntry entry;
    void* argument;
    arch::x86_64::InterruptFrame* frame;
    u64 context_switches;
    u64 address_space_root;
    u64 kernel_stack_top;
    u32 assigned_cpu;
    u32 affinity_cpu;
    bool user_mode;
    bool queued;
};
alignas(16) u8 kernel_stacks[kMaximumThreads][kKernelStackSize];
Thread threads[kMaximumThreads]{};
struct CpuRunQueue { u8 entries[kMaximumThreads]; u8 head; u8 tail; u8 count; };
CpuRunQueue run_queues[kMaximumApicIds]{};
u64 current_indices[kMaximumApicIds]{};
arch::x86_64::InterruptFrame* idle_frames[kMaximumApicIds]{};
bool exiting_cpu[kMaximumApicIds]{};
u64 next_id=1;
u64 created_count=0;
u64 completed_count=0;
bool initialized=false;
bool started=false;
u64 kernel_root=0;
u32 bootstrap_cpu_id=0;
#if defined(ZENITH_SCHEDULER_HOST_TEST)
u32 host_cpu_id=0;
#endif
synchronization::Spinlock scheduler_lock;
u32 current_cpu_id() {
#if defined(ZENITH_SCHEDULER_HOST_TEST)
    return host_cpu_id;
#else
    const u32 id=arch::x86_64::apic::current_apic_id();
    return id<kMaximumApicIds?id:0;
#endif
}
void remove_queued_thread(u32 cpu,u64 index) {
    if(cpu>=kMaximumApicIds||index>=kMaximumThreads||!threads[index].queued) return;
    CpuRunQueue& queue=run_queues[cpu];
    u8 kept[kMaximumThreads]{};
    u8 count=0;
    for(u8 offset=0;offset<queue.count;++offset) {
        const u8 candidate=queue.entries[(queue.head+offset)%kMaximumThreads];
        if(candidate==index) continue;
        kept[count++]=candidate;
    }
    queue.head=0;
    queue.tail=static_cast<u8>(count%kMaximumThreads);
    queue.count=count;
    for(u8 i=0;i<count;++i) queue.entries[i]=kept[i];
    threads[index].queued=false;
}
void enqueue_thread(u32 cpu,u64 index) {
    if(cpu>=kMaximumApicIds||index>=kMaximumThreads||threads[index].queued||
       threads[index].state!=ThreadState::Ready) return;
    CpuRunQueue& queue=run_queues[cpu];
    if(queue.count>=kMaximumThreads) return;
    queue.entries[queue.tail]=static_cast<u8>(index);
    queue.tail=static_cast<u8>((queue.tail+1)%kMaximumThreads);
    ++queue.count;
    threads[index].queued=true;
}
u64 steal_ready_thread(u32 cpu) {
    for(u32 source=0;source<kMaximumApicIds;++source) {
        if(source==cpu) continue;
        CpuRunQueue& queue=run_queues[source];
        if(!queue.count) continue;
        u8 kept[kMaximumThreads]{};
        u8 count=0;
        u64 stolen=kMaximumThreads;
        for(u8 offset=0;offset<queue.count;++offset) {
            const u8 candidate=queue.entries[(queue.head+offset)%kMaximumThreads];
            if(stolen==kMaximumThreads&&candidate<kMaximumThreads&&
               threads[candidate].state==ThreadState::Ready&&
               !threads[candidate].user_mode&&threads[candidate].affinity_cpu==kAnyCpu) {
                stolen=candidate;
                continue;
            }
            kept[count++]=candidate;
        }
        if(stolen==kMaximumThreads) continue;
        queue.head=0;
        queue.tail=static_cast<u8>(count%kMaximumThreads);
        queue.count=count;
        for(u8 i=0;i<count;++i) queue.entries[i]=kept[i];
        threads[stolen].queued=false;
        threads[stolen].assigned_cpu=cpu;
        return stolen;
    }
    return kMaximumThreads;
}
u64 next_ready_thread(u32 cpu) {
    // Unassigned kernel threads are claimed by the first CPU that becomes available.
    for(u64 index=1;index<kMaximumThreads;++index) {
        if(threads[index].state==ThreadState::Ready&&
           threads[index].assigned_cpu==kUnassignedCpu&&
           (threads[index].affinity_cpu==kAnyCpu||threads[index].affinity_cpu==cpu)) {
            threads[index].assigned_cpu=cpu;
            return index;
        }
    }
    CpuRunQueue& queue=run_queues[cpu];
    while(queue.count) {
        const u64 index=queue.entries[queue.head];
        queue.head=static_cast<u8>((queue.head+1)%kMaximumThreads);
        --queue.count;
        if(index>=kMaximumThreads) continue;
        threads[index].queued=false;
        if(threads[index].state==ThreadState::Ready&&threads[index].assigned_cpu==cpu)
            return index;
    }
    return steal_ready_thread(cpu);
}

[[noreturn]] void thread_bootstrap() {
    const u32 cpu=current_cpu_id();
    const u64 index=cpu<kMaximumApicIds?current_indices[cpu]:0;
    ThreadEntry entry=index<kMaximumThreads?threads[index].entry:nullptr;
    void* argument=index<kMaximumThreads?threads[index].argument:nullptr;
    if(entry) entry(argument);
    exit_current();
}
}
bool initialize() {
    synchronization::LockGuard guard(scheduler_lock);
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
#endif
    if(initialized) return false;
    for(u64 i=0;i<kMaximumThreads;++i) {
        threads[i]={};
        threads[i].state=ThreadState::Unused;
        threads[i].assigned_cpu=kUnassignedCpu;
    }
    for(u32 cpu=0;cpu<kMaximumApicIds;++cpu) {
        current_indices[cpu]=0;
        idle_frames[cpu]=nullptr;
        exiting_cpu[cpu]=false;
        run_queues[cpu]={};
    }
    const u32 bsp=current_cpu_id();
    bootstrap_cpu_id=bsp;
    threads[0].id=next_id++;
    threads[0].address_space_root=0;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    kernel_root=arch::x86_64::read_cr3()&0x000FFFFFFFFFF000ULL;
#else
    kernel_root=0;
#endif
    threads[0].address_space_root=kernel_root;
    threads[0].kernel_stack_top=reinterpret_cast<u64>(&kernel_stacks[0][kKernelStackSize]);
    threads[0].assigned_cpu=bsp;
    threads[0].affinity_cpu=bsp;
    threads[0].state=ThreadState::Running;
    threads[0].queued=false;
    created_count=0;
    completed_count=0;
    started=false;
    initialized=true;
    return true;
}
u64 create_thread(ThreadEntry entry,void* argument) {
    synchronization::LockGuard guard(scheduler_lock);
    if(!initialized||started||!entry) return 0;
    u64 index=kMaximumThreads;
    for(u64 i=1;i<kMaximumThreads;++i)
        if(threads[i].state==ThreadState::Unused||
           (threads[i].state==ThreadState::Terminated&&!threads[i].queued)) {
            index=i; break;
        }
    if(index==kMaximumThreads) return 0;
    auto* stack_end=&kernel_stacks[index][kKernelStackSize];
    auto* frame=reinterpret_cast<arch::x86_64::InterruptFrame*>(
        reinterpret_cast<u64>(stack_end)-sizeof(arch::x86_64::InterruptFrame));
    *frame={};
    frame->vector=48;
    frame->rip=reinterpret_cast<u64>(&thread_bootstrap);
    frame->cs=0x08;
    frame->rflags=0x202;
    frame->rsp=reinterpret_cast<u64>(stack_end)-8;
    frame->ss=arch::x86_64::read_ss();
    u32 assigned_cpu=kUnassignedCpu;
#if defined(ZENITH_SCHEDULER_HOST_TEST)
    assigned_cpu=current_cpu_id();
#endif
    threads[index]={next_id++,ThreadState::Ready,entry,argument,frame,0,
                    kernel_root,reinterpret_cast<u64>(stack_end),assigned_cpu,kAnyCpu,false,false};
    if(assigned_cpu!=kUnassignedCpu) enqueue_thread(assigned_cpu,index);
    ++created_count;
    return threads[index].id;
}
u64 create_user_thread(u64 entry_point,u64 user_stack,u64 address_space_root) {
    synchronization::LockGuard guard(scheduler_lock);
    if(!initialized||started||!entry_point||!user_stack||
       !address_space_root||(user_stack&0xFULL)) return 0;
    u64 index=kMaximumThreads;
    for(u64 i=1;i<kMaximumThreads;++i)
        if(threads[i].state==ThreadState::Unused||
           (threads[i].state==ThreadState::Terminated&&!threads[i].queued)) {
            index=i; break;
        }
    if(index==kMaximumThreads) return 0;
    auto* stack_end=&kernel_stacks[index][kKernelStackSize];
    auto* frame=reinterpret_cast<arch::x86_64::InterruptFrame*>(
        reinterpret_cast<u64>(stack_end)-sizeof(arch::x86_64::InterruptFrame));
    *frame={};
    frame->vector=48;
    frame->rip=entry_point;
    frame->cs=0x1B;
    frame->rflags=0x202;
    frame->rsp=user_stack;
    frame->ss=0x23;
    const u32 assigned_cpu=bootstrap_cpu_id;
    threads[index]={next_id++,ThreadState::Ready,nullptr,nullptr,frame,0,
                    address_space_root,reinterpret_cast<u64>(stack_end),assigned_cpu,bootstrap_cpu_id,true,false};
    enqueue_thread(assigned_cpu,index);
    ++created_count;
    return threads[index].id;
}
bool set_thread_affinity(u64 thread_id,u32 apic_id) {
    synchronization::LockGuard guard(scheduler_lock);
    if(!initialized||!thread_id||
       (apic_id!=kAnyCpu&&apic_id>=kMaximumApicIds)) return false;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    if(apic_id!=kAnyCpu) {
        smp::CpuInfo target{};
        if(!smp::get_cpu(apic_id,&target)||target.state!=smp::CpuState::Online) return false;
    } else if(!smp::online_count()) return false;
#endif
    for(u64 index=0;index<kMaximumThreads;++index) {
        Thread& thread=threads[index];
        if(thread.state==ThreadState::Unused||thread.state==ThreadState::Terminated||
           thread.id!=thread_id) continue;
        if(thread.state!=ThreadState::Ready) return false;
        if(thread.queued) remove_queued_thread(thread.assigned_cpu,index);
        thread.affinity_cpu=apic_id;
        thread.assigned_cpu=apic_id;
        if(apic_id!=kAnyCpu) enqueue_thread(apic_id,index);
        return true;
    }
    return false;
}
bool start() {
    {
        synchronization::LockGuard guard(scheduler_lock);
        if(!initialized||started||created_count==0) return false;
        started=true;
    }
#if defined(ZENITH_SCHEDULER_HOST_TEST)
    return true;
#else
    for(;;) {
        {
            synchronization::LockGuard guard(scheduler_lock);
            if(completed_count>=created_count) break;
        }
        yield();
        asm volatile("sti; hlt" ::: "memory");
    }
    arch::x86_64::disable_interrupts();
    {
        synchronization::LockGuard guard(scheduler_lock);
        started=false;
    }
    return true;
#endif
}
void yield() {
    bool active=false;
    { synchronization::LockGuard guard(scheduler_lock); active=started; }
    if(!active) return;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    asm volatile("int $0x30" ::: "memory");
#endif
}
[[noreturn]] void exit_current() {
    bool valid=false;
    const u32 cpu=current_cpu_id();
    {
        synchronization::LockGuard guard(scheduler_lock);
        if(started&&cpu<kMaximumApicIds&&current_indices[cpu]!=0) {
            const u64 index=current_indices[cpu];
            threads[index].state=ThreadState::Terminated;
            current_indices[cpu]=0;
            exiting_cpu[cpu]=true;
            ++completed_count;
            valid=true;
        }
    }
    if(!valid) arch::x86_64::halt_forever();
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
    asm volatile("int $0x30" ::: "memory");
#endif
    arch::x86_64::halt_forever();
}
arch::x86_64::InterruptFrame* on_interrupt(arch::x86_64::InterruptFrame* frame) {
    synchronization::LockGuard guard(scheduler_lock);
    if(!initialized||!started||!frame) return frame;
    const u32 cpu=current_cpu_id();
    if(cpu>=kMaximumApicIds) return frame;
    u64 current=current_indices[cpu];
    if(exiting_cpu[cpu]) {
        exiting_cpu[cpu]=false;
        current=0;
    } else if(current==0) {
        idle_frames[cpu]=frame;
        if(cpu==bootstrap_cpu_id&&threads[0].state==ThreadState::Running) {
            threads[0].frame=frame;
            threads[0].state=ThreadState::Ready;
            enqueue_thread(cpu,0);
        }
    } else {
        threads[current].frame=frame;
        if(threads[current].state==ThreadState::Running) {
            threads[current].state=ThreadState::Ready;
            enqueue_thread(cpu,current);
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
            zenith_process_on_thread_descheduled(threads[current].id);
#endif
        }
    }
    const u64 next=next_ready_thread(cpu);
    if(next==kMaximumThreads) {
        if(current!=0&&threads[current].state==ThreadState::Ready) {
            current_indices[cpu]=current;
            threads[current].state=ThreadState::Running;
            return frame;
        }
        current_indices[cpu]=0;
        return idle_frames[cpu]?idle_frames[cpu]:frame;
    }
    current_indices[cpu]=next;
    threads[next].assigned_cpu=cpu;
    threads[next].state=ThreadState::Running;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    if(threads[next].address_space_root&&
       (arch::x86_64::read_cr3()&0x000FFFFFFFFFF000ULL)!=threads[next].address_space_root)
        arch::x86_64::write_cr3(threads[next].address_space_root);
    if(threads[next].kernel_stack_top)
        zenith_arch_set_kernel_stack(threads[next].kernel_stack_top);
    zenith_process_on_thread_scheduled(threads[next].id);
#endif
    ++threads[next].context_switches;
    return threads[next].frame;
}
ThreadInfo current_thread() {
    synchronization::LockGuard guard(scheduler_lock);
    if(!initialized) return {};
    const u32 cpu=current_cpu_id();
    if(cpu>=kMaximumApicIds) return {};
    const auto& thread=threads[current_indices[cpu]];
    return {thread.id,thread.state,thread.context_switches,true};
}
u64 created_threads() { synchronization::LockGuard guard(scheduler_lock); return created_count; }
u64 completed_threads() { synchronization::LockGuard guard(scheduler_lock); return completed_count; }
bool is_initialized() { synchronization::LockGuard guard(scheduler_lock); return initialized; }
#if defined(ZENITH_SCHEDULER_HOST_TEST)
void set_test_cpu_id(u32 apic_id) { if(apic_id<kMaximumApicIds) host_cpu_id=apic_id; }
#endif
}
