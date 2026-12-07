#include "gpu_inventory.h"
gpu_vendor gpu_classify(const pci_device_t *d){
    if(!d||d->class_code!=3)return GPU_NONE;
    switch(d->vendor_id){
        case 0x8086:return GPU_INTEL;
        case 0x1002:return GPU_AMD;
        case 0x10de:return GPU_NVIDIA;
        case 0x1af4:return GPU_VIRTIO;
        default:return GPU_OTHER;
    }
}
const char *gpu_vendor_name(gpu_vendor v){
    switch(v){
        case GPU_INTEL:return "Intel";
        case GPU_AMD:return "AMD";
        case GPU_NVIDIA:return "NVIDIA";
        case GPU_VIRTIO:return "VirtIO";
        case GPU_OTHER:return "Other";
        default:return "Not a display controller";
    }
}

const char *gpu_nvidia_architecture(const pci_device_t *d){
    if(gpu_classify(d)!=GPU_NVIDIA)return 0;
    switch(d->device_id){
        case 0x1b80:return "Pascal GP104";
        case 0x1db4:return "Volta GV100";
        case 0x1e04:return "Turing TU102";
        case 0x2204:return "Ampere GA102";
        case 0x2684:return "Ada AD102";
        default:return 0;
    }
}

/* Explicit identity profiles; not a hardware initialization whitelist.
 * Sources: Intel supported-hardware legacy and i915 tables; Linux PCI ID database. */
static const intel_gpu_profile intel_profiles[]={
    {0x0102, "Sandy Bridge", "Gen6"},
    {0x0106, "Sandy Bridge", "Gen6"},
    {0x010a, "Sandy Bridge", "Gen6"},
    {0x0162, "Ivy Bridge", "Gen7"},
    {0x0166, "Ivy Bridge", "Gen7"},
    {0x016a, "Ivy Bridge", "Gen7"},
    {0x0412, "Haswell", "Gen7.5"},
    {0x0416, "Haswell", "Gen7.5"},
    {0x041e, "Haswell", "Gen7.5"},
    {0x1612, "Broadwell", "Gen8"},
    {0x1616, "Broadwell", "Gen8"},
    {0x161e, "Broadwell", "Gen8"},
    {0x1912, "Skylake", "Gen9"},
    {0x1916, "Skylake", "Gen9"},
    {0x191b, "Skylake", "Gen9"},
    {0x5916, "Kaby Lake", "Gen9"},
    {0x5921, "Kaby Lake", "Gen9"},
    {0x5927, "Kaby Lake", "Gen9"},
    {0x3e91, "Coffee Lake", "Gen9"},
    {0x3e92, "Coffee Lake", "Gen9"},
    {0x3e98, "Coffee Lake", "Gen9"},
    {0x3e9b, "Coffee Lake", "Gen9"},
    {0x3ea5, "Coffee Lake", "Gen9"},
    {0x3ea8, "Coffee Lake", "Gen9"},
    {0x8a50, "Ice Lake", "Gen11"},
    {0x8a51, "Ice Lake", "Gen11"},
    {0x8a52, "Ice Lake", "Gen11"},
    {0x8a53, "Ice Lake", "Gen11"},
    {0x8a54, "Ice Lake", "Gen11"},
    {0x8a56, "Ice Lake", "Gen11"},
    {0x8a57, "Ice Lake", "Gen11"},
    {0x8a58, "Ice Lake", "Gen11"},
    {0x8a59, "Ice Lake", "Gen11"},
    {0x8a5a, "Ice Lake", "Gen11"},
    {0x8a5b, "Ice Lake", "Gen11"},
    {0x8a5c, "Ice Lake", "Gen11"},
    {0x8a5d, "Ice Lake", "Gen11"},
    {0x8a70, "Ice Lake", "Gen11"},
    {0x8a71, "Ice Lake", "Gen11"},
    {0x9a40, "Tiger Lake", "Xe-LP"},
    {0x9a49, "Tiger Lake", "Xe-LP"},
    {0x46a0, "Alder Lake-P", "Xe-LP"},
    {0x46a6, "Alder Lake-P", "Xe-LP"},
    {0x46a8, "Alder Lake-P", "Xe-LP"},
    {0x46aa, "Alder Lake-P", "Xe-LP"},
    {0x46b0, "Alder Lake-P", "Xe-LP"},
    {0x46c0, "Alder Lake-P", "Xe-LP"},
    {0x4626, "Alder Lake-P", "Xe-LP"},
    {0x4628, "Alder Lake-P", "Xe-LP"},
    {0x462a, "Alder Lake-P", "Xe-LP"},
    {0x4682, "Alder Lake-S", "Xe-LP"},
    {0x4692, "Alder Lake-S", "Xe-LP"},
    {0x4693, "Alder Lake-S", "Xe-LP"},
    {0x46d0, "Alder Lake-N", "Xe-LP"},
    {0x46d1, "Alder Lake-N", "Xe-LP"},
    {0x46d2, "Alder Lake-N", "Xe-LP"},
    {0x7dd5, "Meteor Lake", "Xe-LPG"},
    {0x7d45, "Meteor Lake", "Xe-LPG"},
    {0x7d51, "Arrow Lake", "Xe-LPG"},
    {0x7d67, "Arrow Lake", "Xe-LPG"},
    {0x7d41, "Arrow Lake", "Xe-LPG"},
    {0x56b3, "Alchemist", "Xe-HPG"},
};
const intel_gpu_profile *intel_gpu_profile_lookup(const pci_device_t *d){
    if(gpu_classify(d)!=GPU_INTEL)return 0;
    for(unsigned i=0;i<sizeof(intel_profiles)/sizeof(intel_profiles[0]);i++)
        if(intel_profiles[i].device_id==d->device_id)return &intel_profiles[i];
    return 0;
}
