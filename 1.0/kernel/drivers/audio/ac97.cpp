#include <zenith/drivers/audio/ac97.hpp>
#include <zenith/audio/pcm.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/mm/physical.hpp>

namespace zenith::drivers::audio::ac97 {
namespace {
constexpr u16 kVendor = 0x8086;
constexpr u16 kDevice = 0x2415;
constexpr u32 kDescriptors = 32;
constexpr u32 kBufferBytes = 4096;
constexpr u32 kSampleRate = 48000;
constexpr u32 kQueueCapacityFrames = 65536;
constexpr u32 kFramesPerDescriptor = 1024;
constexpr u32 kMaximumStreams=8;
constexpr u32 kStreamCapacityFrames=4096;
constexpr u32 kBmPoBdb = 0x10;
constexpr u32 kBmPoCiv = 0x14;
constexpr u32 kBmPoLvi = 0x15;
constexpr u32 kBmPoSr = 0x16;
constexpr u32 kBmPoCr = 0x1B;
struct __attribute__((packed, aligned(8))) BufferDescriptor {
    u32 address;
    u16 samples;
    u16 control;
};
static_assert(sizeof(BufferDescriptor) == 8);
u16 mixer_base = 0;
u16 busmaster_base = 0;
u64 bdl_physical = 0;
u64 pcm_physical[kDescriptors]{};
Information info{};
bool initialized = false;
u8 interrupt_line=0xFF;
bool irq_registered=false;
bool msi_enabled=false;
u8 msi_vector=0;
u8 pci_bus=0,pci_slot=0,pci_function=0;
volatile u32 irq_fifo_errors=0;
volatile u32 irq_status_events=0;
zenith::kernel::synchronization::Spinlock audio_lock;
u8 last_descriptor = 0;
i16 sample_queue[kQueueCapacityFrames*2]{};
u32 queue_head=0,queue_tail=0,queue_count=0;
struct PcmStream {
    u32 id;
    bool active;
    u8 gain_percent;
    u32 head,tail,count;
    i16 samples[kStreamCapacityFrames*2];
};
PcmStream pcm_streams[kMaximumStreams]{};
u32 next_stream_id=1;

u8 in8(u16 port) {
    u8 value;
    asm volatile("inb %1,%0" : "=a"(value) : "Nd"(port));
    return value;
}
u16 in16(u16 port) {
    u16 value;
    asm volatile("inw %1,%0" : "=a"(value) : "Nd"(port));
    return value;
}
void out8(u16 port,u8 value) {
    asm volatile("outb %0,%1" :: "a"(value), "Nd"(port));
}
void out16(u16 port,u16 value) {
    asm volatile("outw %0,%1" :: "a"(value), "Nd"(port));
}
void ac97_irq_handler(void*) {
    if(!busmaster_base) return;
    const u16 status=in16(static_cast<u16>(busmaster_base+kBmPoSr));
    const u16 pending=static_cast<u16>(status&((1U<<2)|(1U<<3)|(1U<<4)));
    if(pending) {
        if(pending&(1U<<4)) __atomic_add_fetch(&irq_fifo_errors,1U,__ATOMIC_RELAXED);
        __atomic_add_fetch(&irq_status_events,1U,__ATOMIC_RELEASE);
        out16(static_cast<u16>(busmaster_base+kBmPoSr),pending);
    }
}
void out32(u16 port,u32 value) {
    asm volatile("outl %0,%1" :: "a"(value), "Nd"(port));
}
void mix_streams_into_queue() {
    u32 mixed=0;
    while(mixed<kFramesPerDescriptor&&queue_count<kQueueCapacityFrames) {
        bool any=false;
        i16 left=0,right=0;
        for(auto& stream:pcm_streams) {
            if(!stream.active||!stream.count) continue;
            const u32 index=stream.head*2U;
            left=zenith::audio::mix_s16_saturating(left,stream.samples[index],stream.gain_percent);
            right=zenith::audio::mix_s16_saturating(right,stream.samples[index+1],stream.gain_percent);
            stream.head=(stream.head+1U)%kStreamCapacityFrames;
            --stream.count;
            any=true;
        }
        if(!any) break;
        sample_queue[queue_tail*2]=left;
        sample_queue[queue_tail*2+1]=right;
        queue_tail=(queue_tail+1U)%kQueueCapacityFrames;
        ++queue_count;
        ++mixed;
    }
    u8 active=0;
    for(const auto& stream:pcm_streams) if(stream.active) ++active;
    info.active_streams=active;
    info.queued_frames=queue_count;
}

void* dma_pointer(u64 physical) {
    if (!physical || physical >= 0x100000000ULL) return nullptr;
    return reinterpret_cast<void*>(physical);
}
bool allocate_dma(u64* physical) {
    *physical = mm::physical::allocate_frame();
    if (!*physical || *physical >= 0x100000000ULL) {
        if (*physical) mm::physical::free_frame(*physical);
        *physical = 0;
        return false;
    }
    auto* bytes = static_cast<u8*>(dma_pointer(*physical));
    if (!bytes) {
        mm::physical::free_frame(*physical);
        *physical = 0;
        return false;
    }
    for (u32 i=0;i<kBufferBytes;++i) bytes[i]=0;
    return true;
}
void release_dma() {
    if (bdl_physical) mm::physical::free_frame(bdl_physical);
    bdl_physical = 0;
    for (u32 i=0;i<kDescriptors;++i) {
        if (pcm_physical[i]) mm::physical::free_frame(pcm_physical[i]);
        pcm_physical[i] = 0;
    }
}
void write_volume(u8 percent) {
    const u16 value=percent==0?0x8000U:
        static_cast<u16>((((100U-percent)*31U/100U)<<8)|((100U-percent)*31U/100U));
    out16(static_cast<u16>(mixer_base+0x02),value);
    out16(static_cast<u16>(mixer_base+0x18),value);
    info.volume_percent=percent;
}
bool initialize_codec() {
    out16(static_cast<u16>(mixer_base + 0x00),0);
    write_volume(75);
    out16(static_cast<u16>(mixer_base + 0x2C),static_cast<u16>(kSampleRate));
    for (u32 i=0;i<100000;++i) asm volatile("pause");
    const u16 vendor = in16(static_cast<u16>(mixer_base + 0x7C));
    const u16 device = in16(static_cast<u16>(mixer_base + 0x7E));
    info.codec_vendor = vendor;
    info.codec_device = device;
    return vendor != 0xFFFFU && device != 0xFFFFU;
}
bool prepare_silence_ring() {
    if (!allocate_dma(&bdl_physical)) return false;
    auto* bdl = static_cast<BufferDescriptor*>(dma_pointer(bdl_physical));
    if (!bdl) { release_dma(); return false; }
    for (u32 descriptor=0; descriptor<kDescriptors; ++descriptor) {
        if (!allocate_dma(&pcm_physical[descriptor])) {
            release_dma();
            return false;
        }
        auto* samples = static_cast<i16*>(dma_pointer(pcm_physical[descriptor]));
        if (!samples) { release_dma(); return false; }
        for (u32 frame=0; frame<1024; ++frame) {
            samples[frame*2U] = 0;
            samples[frame*2U+1U] = 0;
        }
        bdl[descriptor] = {static_cast<u32>(pcm_physical[descriptor]),2048U,static_cast<u16>(1U<<15)};
    }
    asm volatile("" ::: "memory");
    return true;
}
bool start_engine(u8 last_valid_descriptor) {
    out8(static_cast<u16>(busmaster_base+kBmPoCr),1U<<1);
    for(u32 i=0;i<100000;++i) asm volatile("pause");
    out16(static_cast<u16>(busmaster_base+kBmPoSr),0x1CU);
    out32(static_cast<u16>(busmaster_base+kBmPoBdb),static_cast<u32>(bdl_physical));
    out8(static_cast<u16>(busmaster_base+kBmPoLvi),last_valid_descriptor);
    asm volatile("" ::: "memory");
    const u8 control=static_cast<u8>(1U|(irq_registered?((1U<<2)|(1U<<3)|(1U<<4)):0U));
    out8(static_cast<u16>(busmaster_base+kBmPoCr),control);
    for(u32 i=0;i<1000000;++i) {
        const u16 status=in16(static_cast<u16>(busmaster_base+kBmPoSr));
        if(!(status&1U)) {
            info.current_descriptor=in8(static_cast<u16>(busmaster_base+kBmPoCiv));
            last_descriptor=info.current_descriptor;
            info.playback_running=true;
            return true;
        }
        asm volatile("pause");
    }
    out8(static_cast<u16>(busmaster_base+kBmPoCr),0);
    info.playback_running=false;
    return false;
}
bool start_playback() {
    if(!prepare_silence_ring()) return false;
    info.descriptors_completed=0; info.fifo_errors=0; info.underruns=0;
    if(!start_engine(static_cast<u8>(kDescriptors-1))) {
        release_dma();
        return false;
    }
    return true;
}
bool refill_descriptor(u32 descriptor) {
    if(descriptor>=kDescriptors||!bdl_physical||!pcm_physical[descriptor]) return false;
    auto* bdl=static_cast<BufferDescriptor*>(dma_pointer(bdl_physical));
    auto* samples=static_cast<i16*>(dma_pointer(pcm_physical[descriptor]));
    if(!bdl||!samples) return false;
    bool supplied_audio=false;
    for(u32 frame=0;frame<kFramesPerDescriptor;++frame) {
        if(queue_count) {
            samples[frame*2]=sample_queue[queue_head*2];
            samples[frame*2+1]=sample_queue[queue_head*2+1];
            queue_head=(queue_head+1)%kQueueCapacityFrames;
            --queue_count;
            supplied_audio=true;
        } else {
            samples[frame*2]=0;
            samples[frame*2+1]=0;
        }
    }
    bdl[descriptor]={static_cast<u32>(pcm_physical[descriptor]),2048U,static_cast<u16>(1U<<15)};
    info.queued_frames=queue_count;
    if(supplied_audio) ++info.queued_batches_started;
    else ++info.underruns;
    asm volatile("" ::: "memory");
    out8(static_cast<u16>(busmaster_base+kBmPoLvi),static_cast<u8>(descriptor));
    return true;
}
bool start_queued_playback() {
    if(!queue_count||!bdl_physical) return false;
    const u32 frames_to_play=queue_count<(kDescriptors*kFramesPerDescriptor)?
        queue_count:(kDescriptors*kFramesPerDescriptor);
    const u32 descriptor_count=(frames_to_play+kFramesPerDescriptor-1)/kFramesPerDescriptor;
    auto* bdl=static_cast<BufferDescriptor*>(dma_pointer(bdl_physical));
    if(!bdl) return false;
    for(u32 descriptor=0;descriptor<descriptor_count;++descriptor) {
        auto* samples=static_cast<i16*>(dma_pointer(pcm_physical[descriptor]));
        if(!samples) return false;
        const u32 descriptor_frames=(frames_to_play-descriptor*kFramesPerDescriptor)<kFramesPerDescriptor?
            (frames_to_play-descriptor*kFramesPerDescriptor):kFramesPerDescriptor;
        for(u32 frame=0;frame<kFramesPerDescriptor;++frame) {
            if(frame<descriptor_frames) {
                samples[frame*2]=sample_queue[queue_head*2];
                samples[frame*2+1]=sample_queue[queue_head*2+1];
                queue_head=(queue_head+1)%kQueueCapacityFrames;
                --queue_count;
            } else {
                samples[frame*2]=0;
                samples[frame*2+1]=0;
            }
        }
        bdl[descriptor]={static_cast<u32>(pcm_physical[descriptor]),
                         static_cast<u16>(descriptor_frames*2U),static_cast<u16>(1U<<15)};
    }
    info.queued_frames=queue_count;
    const bool started=start_engine(static_cast<u8>(descriptor_count-1));
    if(started) ++info.queued_batches_started;
    return started;
}
bool probe(Device& device) {
    if (device.vendor_id!=kVendor || device.device_id!=kDevice) return false;
    mixer_base=0; busmaster_base=0; interrupt_line=0xFF; irq_registered=false;msi_enabled=false;msi_vector=0;
    pci_bus=device.bus_number;pci_slot=device.slot;pci_function=device.function;
    for (u8 i=0;i<device.resource_count;++i) {
        const Resource& r=device.resources[i];
        if(r.type==ResourceType::Interrupt&&r.base<16) {
            interrupt_line=static_cast<u8>(r.base);
            continue;
        }
        if (r.type!=ResourceType::IoPort || !r.base || r.base>0xFFFFU) continue;
        if (!mixer_base) mixer_base=static_cast<u16>(r.base);
        else if (!busmaster_base) busmaster_base=static_cast<u16>(r.base);
    }
    if (!mixer_base || !busmaster_base) return false;
    const u32 command=arch::x86_64::pci::read_config32(
        device.bus_number,device.slot,device.function,4);
    if (!arch::x86_64::pci::write_config32(
            device.bus_number,device.slot,device.function,4,
            (command&0xFFFFU)|0x0005U)) return false;
    if (!initialize_codec()) return false;
    __atomic_store_n(&irq_fifo_errors,0U,__ATOMIC_RELEASE);
    __atomic_store_n(&irq_status_events,0U,__ATOMIC_RELEASE);
    msi_vector=arch::x86_64::register_msi_handler(ac97_irq_handler,nullptr);
    if(msi_vector&&arch::x86_64::pci::enable_msi(pci_bus,pci_slot,pci_function,
            msi_vector,arch::x86_64::apic::current_apic_id())) {
        irq_registered=true;msi_enabled=true;
    } else {
        if(msi_vector) (void)arch::x86_64::unregister_msi_handler(msi_vector,ac97_irq_handler,nullptr);
        msi_vector=0;
        irq_registered=interrupt_line<16&&
            arch::x86_64::register_irq_handler(interrupt_line,ac97_irq_handler,nullptr);
    }
    if (!start_playback()) {
        if(msi_enabled) {
            (void)arch::x86_64::pci::disable_msi(pci_bus,pci_slot,pci_function);
            (void)arch::x86_64::unregister_msi_handler(msi_vector,ac97_irq_handler,nullptr);
        } else if(irq_registered&&interrupt_line<16)
            (void)arch::x86_64::unregister_irq_handler(interrupt_line,ac97_irq_handler,nullptr);
        irq_registered=false;msi_enabled=false;msi_vector=0;
        return false;
    }
    info.sample_rate=kSampleRate;
    info.controller_ready=true;
    info.interrupt_enabled=irq_registered;
    initialized=true;
    return true;
}
void remove(Device&) { stop(); }
const Driver kDriver{"intel-ac97",
    {BusType::Pci,kVendor,kDevice,0x04,0x01,kAnyClass},probe,remove};
}
const Driver* driver(){return &kDriver;}
bool ready(){zenith::kernel::synchronization::LockGuard guard(audio_lock);return initialized;}
Information information(){zenith::kernel::synchronization::LockGuard guard(audio_lock);return info;}
u32 write_pcm(const void* input,u32 frames,u8 channels,SampleFormat format) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||!input||!frames||(channels!=1&&channels!=2)) return 0;
    u32 bytes_per_sample=0;
    zenith::audio::SampleEncoding encoding{};
    switch(format) {
        case SampleFormat::Unsigned8: bytes_per_sample=1;encoding=zenith::audio::SampleEncoding::Unsigned8;break;
        case SampleFormat::Signed16: bytes_per_sample=2;encoding=zenith::audio::SampleEncoding::Signed16;break;
        case SampleFormat::Signed24: bytes_per_sample=3;encoding=zenith::audio::SampleEncoding::Signed24;break;
        case SampleFormat::Signed32: bytes_per_sample=4;encoding=zenith::audio::SampleEncoding::Signed32;break;
        default: return 0;
    }
    const u32 available=kQueueCapacityFrames-queue_count;
    const u32 accepted=frames<available?frames:available;
    const auto* bytes=static_cast<const u8*>(input);
    for(u32 frame=0;frame<accepted;++frame) {
        const u8* source=bytes+static_cast<u64>(frame)*channels*bytes_per_sample;
        i16 left=0,right=0;
        if(!zenith::audio::convert_sample_to_s16(source,encoding,&left)) return 0;
        if(channels==2&&!zenith::audio::convert_sample_to_s16(source+bytes_per_sample,encoding,&right)) return 0;
        if(channels==1) right=left;
        sample_queue[queue_tail*2]=left;
        sample_queue[queue_tail*2+1]=right;
        queue_tail=(queue_tail+1)%kQueueCapacityFrames;
    }
    queue_count+=accepted;
    info.queued_frames=queue_count;
    return accepted;
}
u32 mix_pcm(const void* input,u32 frames,u8 channels,SampleFormat format,u8 gain_percent) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||!input||!frames||(channels!=1&&channels!=2)||gain_percent>100) return 0;
    u32 bytes_per_sample=0;
    zenith::audio::SampleEncoding encoding{};
    switch(format) {
        case SampleFormat::Unsigned8: bytes_per_sample=1;encoding=zenith::audio::SampleEncoding::Unsigned8;break;
        case SampleFormat::Signed16: bytes_per_sample=2;encoding=zenith::audio::SampleEncoding::Signed16;break;
        case SampleFormat::Signed24: bytes_per_sample=3;encoding=zenith::audio::SampleEncoding::Signed24;break;
        case SampleFormat::Signed32: bytes_per_sample=4;encoding=zenith::audio::SampleEncoding::Signed32;break;
        default: return 0;
    }
    const auto* bytes=static_cast<const u8*>(input);
    u32 accepted=0;
    for(u32 frame=0;frame<frames;++frame) {
        if(frame>=queue_count&&queue_count>=kQueueCapacityFrames) break;
        const u8* source=bytes+static_cast<u64>(frame)*channels*bytes_per_sample;
        i16 left=0,right=0;
        if(!zenith::audio::convert_sample_to_s16(source,encoding,&left)) break;
        if(channels==2&&!zenith::audio::convert_sample_to_s16(source+bytes_per_sample,encoding,&right)) break;
        if(channels==1) right=left;
        u32 slot=0;
        if(frame<queue_count) {
            slot=(queue_head+frame)%kQueueCapacityFrames;
        } else {
            slot=queue_tail;
            queue_tail=(queue_tail+1)%kQueueCapacityFrames;
            ++queue_count;
            sample_queue[slot*2]=0;
            sample_queue[slot*2+1]=0;
        }
        sample_queue[slot*2]=zenith::audio::mix_s16_saturating(sample_queue[slot*2],left,gain_percent);
        sample_queue[slot*2+1]=zenith::audio::mix_s16_saturating(sample_queue[slot*2+1],right,gain_percent);
        ++accepted;
    }
    info.queued_frames=queue_count;
    return accepted;
}
u32 write_samples(const i16* input,u32 frames) {
    return write_pcm(input,frames,2,SampleFormat::Signed16);
}

u32 open_stream(u8 gain_percent) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||gain_percent>100) return 0;
    for(auto& stream:pcm_streams) {
        if(stream.active) continue;
        u32 id=next_stream_id++;
        if(!id) id=next_stream_id++;
        stream={}; stream.id=id; stream.active=true; stream.gain_percent=gain_percent;
        u8 active=0;for(const auto& item:pcm_streams)if(item.active)++active;
        info.active_streams=active;
        return id;
    }
    return 0;
}
bool close_stream(u32 stream_id) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    for(auto& stream:pcm_streams) if(stream.active&&stream.id==stream_id) {
        stream={};
        u8 active=0;for(const auto& item:pcm_streams)if(item.active)++active;
        info.active_streams=active;
        return true;
    }
    return false;
}
bool set_stream_gain(u32 stream_id,u8 gain_percent) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(gain_percent>100) return false;
    for(auto& stream:pcm_streams)
        if(stream.active&&stream.id==stream_id) { stream.gain_percent=gain_percent;return true; }
    return false;
}
u32 write_stream(u32 stream_id,const void* input,u32 frames,u8 channels,SampleFormat format) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||!input||!frames||(channels!=1&&channels!=2)) return 0;
    PcmStream* stream=nullptr;
    for(auto& item:pcm_streams) if(item.active&&item.id==stream_id) { stream=&item;break; }
    if(!stream) return 0;
    u32 bytes_per_sample=0;
    zenith::audio::SampleEncoding encoding{};
    switch(format) {
        case SampleFormat::Unsigned8: bytes_per_sample=1;encoding=zenith::audio::SampleEncoding::Unsigned8;break;
        case SampleFormat::Signed16: bytes_per_sample=2;encoding=zenith::audio::SampleEncoding::Signed16;break;
        case SampleFormat::Signed24: bytes_per_sample=3;encoding=zenith::audio::SampleEncoding::Signed24;break;
        case SampleFormat::Signed32: bytes_per_sample=4;encoding=zenith::audio::SampleEncoding::Signed32;break;
        default: return 0;
    }
    const u32 available=kStreamCapacityFrames-stream->count;
    const u32 accepted=frames<available?frames:available;
    const auto* bytes=static_cast<const u8*>(input);
    for(u32 frame=0;frame<accepted;++frame) {
        const u8* source=bytes+static_cast<u64>(frame)*channels*bytes_per_sample;
        i16 left=0,right=0;
        if(!zenith::audio::convert_sample_to_s16(source,encoding,&left)) return frame;
        if(channels==2&&!zenith::audio::convert_sample_to_s16(source+bytes_per_sample,encoding,&right)) return frame;
        if(channels==1) right=left;
        const u32 index=stream->tail*2U;
        stream->samples[index]=left;stream->samples[index+1]=right;
        stream->tail=(stream->tail+1U)%kStreamCapacityFrames;
        ++stream->count;
    }
    return accepted;
}
u8 stream_count() {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    u8 count=0;for(const auto& stream:pcm_streams)if(stream.active)++count;
    return count;
}
u32 queued_frames() { zenith::kernel::synchronization::LockGuard guard(audio_lock); return queue_count; }
bool set_volume(u8 percent) {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||percent>100) return false;
    write_volume(percent);
    return true;
}
void poll() {
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if(!initialized||!busmaster_base) return;
    mix_streams_into_queue();
    const u8 current=in8(static_cast<u16>(busmaster_base+kBmPoCiv));
    const u16 status=in16(static_cast<u16>(busmaster_base+kBmPoSr));
    const u32 irq_errors=__atomic_exchange_n(&irq_fifo_errors,0U,__ATOMIC_ACQ_REL);
    if(irq_errors) info.fifo_errors+=irq_errors;
    (void)__atomic_exchange_n(&irq_status_events,0U,__ATOMIC_ACQ_REL);
    if(current!=last_descriptor) {
        const u8 delta=static_cast<u8>((current+kDescriptors-last_descriptor)%kDescriptors);
        info.descriptors_completed+=delta;
        for(u32 completed=0;completed<delta;++completed) {
            const u32 descriptor=(last_descriptor+completed)%kDescriptors;
            (void)refill_descriptor(descriptor);
        }
        last_descriptor=current;
        info.current_descriptor=current;
    }
    if(status&(1U<<3)) out16(static_cast<u16>(busmaster_base+kBmPoSr),1U<<3);
    if(status&(1U<<4)) {
        ++info.fifo_errors;
        out16(static_cast<u16>(busmaster_base+kBmPoSr),1U<<4);
    }
    if(status&1U) {
        if(info.playback_running) {
            info.playback_running=false;
            if(!queue_count) ++info.underruns;
        }
        if(queue_count) (void)start_queued_playback();
    }
}
void stop() {
    if(irq_registered) {
        if(busmaster_base) out8(static_cast<u16>(busmaster_base+kBmPoCr),0);
        if(msi_enabled) {
            (void)arch::x86_64::pci::disable_msi(pci_bus,pci_slot,pci_function);
            (void)arch::x86_64::unregister_msi_handler(msi_vector,ac97_irq_handler,nullptr);
        } else if(interrupt_line<16)
            (void)arch::x86_64::unregister_irq_handler(interrupt_line,ac97_irq_handler,nullptr);
        irq_registered=false;msi_enabled=false;msi_vector=0;
    }
    zenith::kernel::synchronization::LockGuard guard(audio_lock);
    if (busmaster_base) out8(static_cast<u16>(busmaster_base+kBmPoCr),0);
    initialized=false;
    queue_head=queue_tail=queue_count=0;
    for(auto& stream:pcm_streams) stream={};
    info.active_streams=0;
    info.queued_frames=0;
    info.playback_running=false;
    info.controller_ready=false;
    release_dma();
    mixer_base=busmaster_base=0;
}
}
