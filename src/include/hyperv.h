//
// hyperv.h
// Hyper-V interface definitions
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_HYPERV_
#define _HV_HYPERV_

#pragma pack(push, 1)

//
// GUID structure (16 bytes).
//
typedef union {
  struct {
    ULONG   Data1;
    USHORT  Data2;
    USHORT  Data3;
    UCHAR   Data4[8];
  };
  UCHAR Bytes[16];
} HV_GUID, *PHV_GUID;

//
// Hypercall MSRs.
// See https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/hypercall-interface.
//
// Guest OS Identity.
#define HV_MSR_GUEST                  0x40000000

typedef union {
  struct {
    union {
      struct {
        ULONGLONG BuildNumber : 16;
        ULONGLONG ServiceVersion : 8;
        ULONGLONG MinorVersion : 8;
        ULONGLONG MajorVersion : 8;
        ULONGLONG OsId : 8;
#define HV_OS_ID_UNDEFINED    0x0
#define HV_OS_ID_MSDOS        0x1
#define HV_OS_ID_WINDOWS3X    0x2
#define HV_OS_ID_WINDOWS9X    0x3
#define HV_OS_ID_WINDOWSNT    0x4
#define HV_OS_ID_WINDOWSCE    0x5
        ULONGLONG VendorId : 15;
#define HV_VENDOR_ID_MICROSOFT    0x0001
#define HV_VENDOR_ID_HPE          0x0002
#define HV_VENDOR_ID_BLACKBERRY   0x0003
#define HV_VENDOR_ID_LANCOM       0x0200
      } ClosedSource;
      struct {
        ULONGLONG BuildNumber : 16;
        ULONGLONG Version : 32;
        ULONGLONG OsId : 8;
        ULONGLONG OsType : 7;
#define HV_OS_TYPE_LINUX      0x1
#define HV_OS_TYPE_FREEBSD    0x2
#define HV_OS_TYPE_XEN        0x3
#define HV_OS_TYPE_ILLUMOS    0x4
      } OpenSource;
    };
    ULONGLONG IsOpenSource : 1;
  };
  ULONGLONG Value;
} HV_GUEST_ID;

// Hypercall Interface.
#define HV_MSR_HYPERCALL              0x40000001
#define HV_MSR_HYPERCALL_ENABLE       BIT0
#define HV_MSR_HYPERCALL_RSVD_MASK    0x0000000000000FFCULL
#define HV_MSR_HYPERCALL_GPFN_MASK    0xFFFFFFFFFFFFF000ULL
#define HV_MSR_HYPERCALL_GPFN_SHIFT   12

//
// APIC MSRs.
// See https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/virtual-interrupts#local-apic-msr-accesses-x64-only.
//
#define HV_MSR_EOI                  0x40000070
#define HV_MSR_ICR                  0x40000071
#define HV_MSR_TPR                  0x40000072

//
// SynIC MSRs.
// See https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/inter-partition-communication.
//
// SynIC Control.
#define HV_MSR_SCONTROL             0x40000080
#define HV_MSR_SCONTROL_ENABLE      BIT0
#define HV_MSR_SCONTROL_RSVD_MASK   BITRange64(1, 63)
// SynIC Version.
#define HV_MSR_SVERSION             0x40000081
#define HV_MSR_SVERSION_MASK        BITRange64(0, 31)
// SynIC Interrupt Event Flags Page.
#define HV_MSR_SIEFP                0x40000082
#define HV_MSR_SIEFP_ENABLE         BIT0
#define HV_MSR_SIEFP_RSVD_MASK      BITRange64(1, 11)
#define HV_MSR_SIEFP_BASE_MASK      BITRange64(12, 63)
// SynIC Interrupt Message Page.
#define HV_MSR_SIMP                 0x40000083
#define HV_MSR_SIMP_ENABLE          BIT0
#define HV_MSR_SIMP_RSVD_MASK       BITRange64(1, 11)
#define HV_MSR_SIMP_BASE_MASK       BITRange64(12, 63)
// End of Message.
#define HV_MSR_EOM                  0x40000084
// Interrupt sources (0 based, 0 to 15).
#define HV_MSR_SINT                 0x40000090
#define HV_MSR_SINT_VECTOR_MASK     BITRange64(0, 7)
#define HV_MSR_SINT_MASKED          BIT16
#define HV_MSR_SINT_AUTOEOI         BIT17
#define HV_MSR_SINT_POLLING         BIT18
#define HV_MSR_SINT_RSVD_MASK       (BITRange64(8, 15) | BITRange64(19, 63))

//
// Common hypercalls.
//
// Slow hypercall, memory-based
#define HYPERCALL_POST_MESSAGE        0x0005C
// Fast hypercall, register-based
#define HYPERCALL_SIGNAL_EVENT        0x1005D

#define HYPERCALL_MAX_DATA_SIZE       240
#define HYPERCALL_RETRY_COUNT         20

//
// Hypercall statuses.
//
typedef USHORT HYPERCALLSTATUS;

#define HYPERCALL_STATUS_SUCCESS                                  0x0000
#define HYPERCALL_STATUS_INVALID_HYPERCALL_CODE                   0x0002
#define HYPERCALL_STATUS_INVALID_HYPERCALL_INPUT                  0x0003
#define HYPERCALL_STATUS_INVALID_ALIGNMENT                        0x0004
#define HYPERCALL_STATUS_INVALID_PARAMETER                        0x0005
#define HYPERCALL_STATUS_ACCESS_DENIED                            0x0006
#define HYPERCALL_STATUS_INVALID_PARTITION_STATE                  0x0007
#define HYPERCALL_STATUS_OPERATION_DENIED                         0x0008
#define HYPERCALL_STATUS_UNKNOWN_PROPERTY                         0x0009
#define HYPERCALL_STATUS_PROPERTY_VALUE_OUT_OF_RANGE              0x000A
#define HYPERCALL_STATUS_INSUFFICIENT_MEMORY                      0x000B
#define HYPERCALL_STATUS_PARTITION_TOO_DEEP                       0x000C
#define HYPERCALL_STATUS_INVALID_PARTITION_ID                     0x000D
#define HYPERCALL_STATUS_INVALID_VP_INDEX                         0x000E
#define HYPERCALL_STATUS_INVALID_PORT_ID                          0x0011
#define HYPERCALL_STATUS_INVALID_CONNECTION_ID                    0x0012
#define HYPERCALL_STATUS_INSUFFICIENT_BUFFERS                     0x0013
#define HYPERCALL_STATUS_NOT_ACKNOWLEDGED                         0x0014
#define HYPERCALL_STATUS_ACKNOWLEDGED                             0x0016
#define HYPERCALL_STATUS_INVALID_SAVE_RESTORE_STATE               0x0017
#define HYPERCALL_STATUS_INVALID_SYNIC_STATE                      0x0018
#define HYPERCALL_STATUS_OBJECT_IN_USE                            0x0019
#define HYPERCALL_STATUS_INVALID_PROXIMITY_DOMAIN_INFO            0x001A
#define HYPERCALL_STATUS_NO_DATA                                  0x001B
#define HYPERCALL_STATUS_INACTIVE                                 0x001C
#define HYPERCALL_STATUS_NO_RESOURCES                             0x001D
#define HYPERCALL_STATUS_FEATURE_UNAVAILABLE                      0x001E
#define HYPERCALL_STATUS_PARTIAL_PACKET                           0x001F

// Message types.
typedef enum {
  HypercallMessageTypeNone          = 0x0,
  HypercallMessageTypeChannel       = 0x1,
  HypercallMessageTypeTimerExpired  = 0x80000010
} HYPERCALL_POST_MESSAGE_TYPE;

//
// Hypercall post message parameters.
// See https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/hypercalls/hvcallpostmessage.
//
typedef struct {
  // Connection ID.
  ULONG   ConnectionId;
  // Reserved.
  ULONG   Reserved;
  // Message type.
  ULONG   MessageType;
  // Size of data payload.
  ULONG   PayloadSize;
  // Data payload.
  UCHAR   Message[HYPERCALL_MAX_DATA_SIZE];
} HYPERCALL_POST_MESSAGE_PARAMS, *PHYPERCALL_POST_MESSAGE_PARAMS;

//
// SynIC structures.
//
#define HV_SYNIC_INTERRUPT              5
#define HV_SYNIC_MAX_INTS               16
#define HV_MESSAGE_TYPE_HYPERVISOR_MASK 0x80000000

typedef enum {
  HvMessageTypeNone       = 0x00000000,
  HvMessageTypeChannel    = 0x00000001,
  HvMessageTimerExpired   = 0x80000010
} HV_MESSAGE_TYPE;

typedef union {
  ULONG   U32;
  struct {
    ULONG Id : 24;
    ULONG Reserved : 8;
  };
} HV_PORT_ID;

#define HV_MESSAGE_SIZE               256

typedef struct {
  UCHAR MessagePending : 1;
  UCHAR Reserved : 7;
} HV_MESSAGE_FLAGS;

typedef struct {
  HV_MESSAGE_TYPE   MessageType;
  UCHAR             PayloadSize;
  HV_MESSAGE_FLAGS  MessageFlags;
  USHORT            Reserved;

  union {
    ULONGLONG       SenderId;
    HV_PORT_ID      PortId;       
  };

  CHAR              Data[HYPERCALL_MAX_DATA_SIZE];
} HV_MESSAGE, *PHV_MESSAGE;

//
// SIMP.
// SynIC Message Page.
//
typedef struct {
  HV_MESSAGE Interrupts[HV_SYNIC_MAX_INTS];
} HV_SYNIC_MESSAGE_PAGE, *PHV_SYNIC_MESSAGE_PAGE;

#define HV_EVENT_FLAGS_COUNT  (256 * 8)
#define HV_EVENT_FLAGS_SIZE   256

typedef struct {
  union {
    UCHAR Flags[HV_EVENT_FLAGS_SIZE];
    ULONG Flags32[HV_EVENT_FLAGS_SIZE / sizeof (ULONG)];
  };
} HV_SYNIC_EVENT_FLAGS, *PHV_SYNIC_EVENT_FLAGS;

//
// SIEFP.
// SynIC Event Flags Page.
//
typedef struct {
  HV_SYNIC_EVENT_FLAGS Interrupts[HV_SYNIC_MAX_INTS];
} HV_SYNIC_EVENT_FLAGS_PAGE, *PHV_SYNIC_EVENT_FLAGS_PAGE;

typedef struct {
  // Number of bytes in the GPADL range.
  ULONG           ByteCount;
  // Offset of this range into the GPADL.
  ULONG           ByteOffset;
  // Array of page numbers encompassing the range.
  ULARGE_INTEGER  Pfns[];
} HV_GPADL_RANGE, *PHV_GPADL_RANGE;

//
// Hyper-v HRESULT status codes.
//
typedef ULONG HV_RESULT;

#define HV_RESULT_OK                0x00000000
#define HV_RESULT_FAILURE           0x80004005
#define HV_RESULT_TIMED_OUT         0x800705B4
#define HV_RESULT_INVALID_ARGUMENT  0x80070057
#define HV_RESULT_ALREADY_EXISTS    0x80070050
#define HV_RESULT_DISK_FULL         0x80070070

#pragma pack(pop)

#endif
