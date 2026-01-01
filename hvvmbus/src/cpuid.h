//
// cpuid.h
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_CPUID_
#define _HV_CPUID_

#define REG_EAX   0
#define REG_EBX   1
#define REG_ECX   2
#define REG_EDX   3

#define CPUID_LEAF_FUNC         0x00000000
#define CPUID_LEAF_FEATURE      0x00000001
#define CPUID_LEAF_HYPERVISOR   0x40000000

//
// Hyper-V CPUID leaves.
// See https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/feature-discovery.
//
#define CPUID_LEAF_HV_INTID       0x40000001
#define CPUID_LEAF_HV_SYSID       0x40000002
#define CPUID_LEAF_HV_FEATURE     0x40000003
#define CPUID_LEAF_HV_RECOMMENDS  0x40000004
#define CPUID_LEAF_HV_LIMITS      0x40000005
#define CPUID_LEAF_HV_HW_FEATURE  0x40000006

#define CPUID_HV_ID               0x31237648

#endif
