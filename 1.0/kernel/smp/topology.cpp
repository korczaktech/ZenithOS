#include <zenith/smp/topology.hpp>
namespace zenith::smp {
namespace {
CpuInfo cpus[kMaximumCpus]{};
u32 count=0;
bool initialized=false;
bool topology_locked=false;
class TopologyGuard {
public:
    TopologyGuard() {
        while (__atomic_test_and_set(&topology_locked,__ATOMIC_ACQUIRE))
            asm volatile("pause" ::: "memory");
    }
    ~TopologyGuard() { __atomic_clear(&topology_locked,__ATOMIC_RELEASE); }
    TopologyGuard(const TopologyGuard&)=delete;
    TopologyGuard& operator=(const TopologyGuard&)=delete;
};
}
bool initialize() { TopologyGuard guard; if(initialized) return false; for(u32 i=0;i<kMaximumCpus;++i) cpus[i]={}; count=0; initialized=true; return true; }
bool add_cpu(u32 id,u32 uid,bool bsp,bool enabled) {
    TopologyGuard guard;
    if(!initialized || count==kMaximumCpus || (bsp && count!=0)) return false;
    for(u32 i=0;i<count;++i) if(cpus[i].apic_id==id) return false;
    cpus[count++]={id,uid,(bsp && enabled)?CpuState::Online:(enabled?CpuState::Discovered:CpuState::Offline),bsp};
    return true;
}
bool set_state(u32 id,CpuState state) {
    TopologyGuard guard;
    if(!initialized || state==CpuState::Empty || state==CpuState::Discovered) return false;
    for(u32 i=0;i<count;++i) if(cpus[i].apic_id==id) {
        auto* state_byte=reinterpret_cast<u8*>(&cpus[i].state);
        u8 expected=__atomic_load_n(state_byte,__ATOMIC_ACQUIRE);
        const CpuState old=static_cast<CpuState>(expected);
        const bool allowed=(old==CpuState::Discovered && (state==CpuState::Starting || state==CpuState::Offline)) ||
            (old==CpuState::Starting && (state==CpuState::Online || state==CpuState::Failed)) ||
            (old==CpuState::Online && state==CpuState::Offline) ||
            (old==CpuState::Failed && state==CpuState::Starting);
        if(!allowed) return false;
        return __atomic_compare_exchange_n(state_byte,&expected,static_cast<u8>(state),false,
                                            __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    return false;
}
bool get_cpu(u32 id,CpuInfo* out) { TopologyGuard guard; if(!out) return false; for(u32 i=0;i<count;++i) if(cpus[i].apic_id==id){out->apic_id=cpus[i].apic_id;out->acpi_uid=cpus[i].acpi_uid;out->bootstrap=cpus[i].bootstrap;out->state=static_cast<CpuState>(__atomic_load_n(reinterpret_cast<const u8*>(&cpus[i].state),__ATOMIC_ACQUIRE));return true;} return false; }
u32 cpu_count(){TopologyGuard guard;return count;}
u32 online_count(){TopologyGuard guard;u32 n=0;for(u32 i=0;i<count;++i)if(static_cast<CpuState>(__atomic_load_n(reinterpret_cast<const u8*>(&cpus[i].state),__ATOMIC_ACQUIRE))==CpuState::Online)++n;return n;}
bool validate(){TopologyGuard guard;if(!initialized || count>kMaximumCpus)return false;u32 bsp=0;for(u32 i=0;i<count;++i){if(static_cast<CpuState>(__atomic_load_n(reinterpret_cast<const u8*>(&cpus[i].state),__ATOMIC_ACQUIRE))==CpuState::Empty)return false;if(cpus[i].bootstrap)++bsp;for(u32 j=i+1;j<count;++j)if(cpus[i].apic_id==cpus[j].apic_id)return false;}return count==0 || bsp==1;}
}
