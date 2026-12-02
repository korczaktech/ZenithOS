#include <zenith/drivers/device.hpp>
namespace zenith::drivers { namespace {
Device devices[kMaximumDevices]{}; const Driver* drivers[kMaximumDrivers]{};
u32 devices_used=0,drivers_used=0;u64 next_id=1;
bool matches(const DeviceMatch&m,const Device&d){return m.bus==d.bus&&(m.vendor_id==kAnyId||m.vendor_id==d.vendor_id)&&(m.device_id==kAnyId||m.device_id==d.device_id)&&(m.class_code==kAnyClass||m.class_code==d.class_code)&&(m.subclass==kAnyClass||m.subclass==d.subclass)&&(m.programming_interface==kAnyClass||m.programming_interface==d.programming_interface);}
}
bool initialize(){for(u32 i=0;i<kMaximumDevices;++i)devices[i]={};for(u32 i=0;i<kMaximumDrivers;++i)drivers[i]=nullptr;devices_used=drivers_used=0;next_id=1;return true;}
bool bind_device(Device&d){if(d.state!=DeviceState::Discovered)return d.state==DeviceState::Bound;for(u32 i=0;i<drivers_used;++i){const Driver*c=drivers[i];if(!c||!c->probe||!matches(c->match,d))continue;d.state=DeviceState::Probing;d.driver=c;d.driver_data=nullptr;if(c->probe(d)){d.state=DeviceState::Bound;return true;}if(c->remove)c->remove(d);d.driver=nullptr;d.driver_data=nullptr;d.state=DeviceState::Discovered;}return false;}
abi::Status register_driver(const Driver*d){if(!d||!d->name||!d->probe)return abi::Status::InvalidArgument;if(drivers_used>=kMaximumDrivers)return abi::Status::OutOfMemory;for(u32 i=0;i<drivers_used;++i)if(drivers[i]==d||drivers[i]->name==d->name)return abi::Status::InvalidArgument;drivers[drivers_used++]=d;for(u32 i=0;i<devices_used;++i)if(devices[i].state==DeviceState::Discovered)bind_device(devices[i]);return abi::Status::Success;}
abi::Status register_device(const Device&s){if(!s.name||s.resource_count>kMaximumResources)return abi::Status::InvalidArgument;if(devices_used>=kMaximumDevices)return abi::Status::OutOfMemory;Device d=s;d.id=next_id++;if(!d.id)return abi::Status::OutOfMemory;d.state=DeviceState::Discovered;d.driver=nullptr;d.driver_data=nullptr;devices[devices_used]=d;bind_device(devices[devices_used]);++devices_used;return abi::Status::Success;}
abi::Status remove_device(u64 id){Device*d=find_device(id);if(!d)return abi::Status::InvalidArgument;if(d->driver&&d->driver->remove)d->driver->remove(*d);d->driver=nullptr;d->driver_data=nullptr;d->state=DeviceState::Removed;return abi::Status::Success;}
const Device*device_at(u32 i){return i<devices_used?&devices[i]:nullptr;}
Device*find_device(u64 id){for(u32 i=0;i<devices_used;++i)if(devices[i].id==id&&devices[i].state!=DeviceState::Removed)return &devices[i];return nullptr;}
u32 device_count(){return devices_used;}
Statistics statistics(){Statistics s{devices_used,drivers_used,0,0};for(u32 i=0;i<devices_used;++i){if(devices[i].state==DeviceState::Bound)++s.bound;if(devices[i].state==DeviceState::Failed)++s.failed;}return s;}
bool validate(){if(devices_used>kMaximumDevices||drivers_used>kMaximumDrivers)return false;for(u32 i=0;i<devices_used;++i){const Device&d=devices[i];if(!d.id||!d.name||d.resource_count>kMaximumResources)return false;if((d.state==DeviceState::Bound)!=(d.driver!=nullptr))return false;}for(u32 i=0;i<drivers_used;++i)if(!drivers[i]||!drivers[i]->name||!drivers[i]->probe)return false;return true;}
}
