//
// hvnet.h
// Hyper-V network driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_NET_
#define _HV_NET_

#include <ndis.h>
#include <ntddk.h>

#include "hvdrv.h"
#include "vmbus.h"

#include "hyperv_net.h"
#include "rndis.h"

#define HV_NETWORK_RING_SIZE          (128 * PAGE_SIZE)
#define HV_NETWORK_PKT_BUFFER_SIZE    (16 * PAGE_SIZE)
#define HV_NETWORK_TIMEOUT            20000

#define HV_NETWORK_RX_BUFFER_SIZE           (1024 * 1024 * 16)
#define HV_NETWORK_RX_BUFFER_LEGACY_SIZE    (1024 * 1024 * 15)
#define HV_NETWORK_TX_BUFFER_SIZE           (1024 * 1024 * 15)

#define HV_NETWORK_RX_BUFFER_ID             0xCAFE
#define HV_NETWORK_TX_BUFFER_ID             0x0000

#define HV_NETWORK_OID_BUFFER_LENGTH        1024

#define HV_NETWORK_TX_TRANS_ID_HIGH         0xFA644856

#define HV_NETWORK_CONFIG_INSTANCE_ID       NDIS_STRING_CONST("InstanceId")

typedef struct {
  // List entry linkage.
  LIST_ENTRY  RequestList;

  PRNDIS_MSG  Message;
  ULONG       MessageLength;
  PMDL        Mdl;
} HV_NET_RNDIS_REQUEST, *PHV_NET_RNDIS_REQUEST;

//
// Per-adapter structure.
//
typedef struct {
  // VMBus channel handle.
  HV_HANDLE                   ChannelHandle;
  // Network adapter protocol version.
  HYPERV_NET_PROTOCOL_VERSION ProtocolVersion;
  // Debug level.
  ULONG                       DebugLevel;

  BOOLEAN test;

  // NDIS miniport adapter handle.
  NDIS_HANDLE     MiniportAdapterHandle;

  // NDIS RNDIS request pool.
  NDIS_HANDLE     RndisPoolHandle;

  // Packet header buffer.
  PVOID           PacketHeaderBuffer;
  // Packet header buffer length.
  ULONG           PacketHeaderBufferLength;
  // Packet buffer.
  PVOID           PacketBuffer;
  // Packet buffer length.
  ULONG           PacketBufferLength;

  // Completion message during initialization.
  HYPERV_NET_MSG  CompletionInitMsg;
  // Event triggered when a completion message is received.
  HV_EVENT        CompletionInitMsgEvent;

  // RNDIS initialization status.
  RNDIS_MSG_INIT_COMPLETE RndisInitMsg;
  // Event triggered when RNDIS initialization completes.
  HV_EVENT                RndisInitEvent;

  // Receive buffer.
  PUCHAR  RxBuffer;
  // Receive buffer length.
  ULONG   RxBufferLength;
  // Receive buffer GPADL ID.
  ULONG   RxBufferGpadlId;

  // Transmit buffer.
  PUCHAR  TxBuffer;
  // Transmit buffer length.
  ULONG   TxBufferLength;
  // Transmit buffer GPADL ID.
  ULONG   TxBufferGpadlId;
  // Transmit section length.
  ULONG   TxSectionLength;
  // Transmit section count.
  ULONG   TxSectionCount;
  // Transmit index bitmap length.
  ULONG   TxIndexMapLength;
  // Transmit index bitmap.
  PULONG  TxIndexMap;
  // Array of packets currently being sent.
  PNDIS_PACKET  *TxPackets;
  // Lock.
  NDIS_SPIN_LOCK  TxSectionLock;
  ULONG           TxSectionNextIndex;

  // NDIS query/set OID request buffer.
  PVOID                 OidBuffer;
  NDIS_PHYSICAL_ADDRESS OidBufferPhysicalAddress;


  // RNDIS request list.
  LIST_ENTRY  RndisRequestList;

  // Query request.
  PHV_NET_RNDIS_REQUEST QueryRequest;
  // Set request.
  PHV_NET_RNDIS_REQUEST SetRequest;
  // Query/set information buffer pointer.
  PVOID                 InformationBuffer;
  // Query/set information buffer length.
  ULONG                 InformationBufferLength;
  // Query/set bytes read or written to buffer.
  PULONG                BytesReadWritten;
  // Query/set bytes needed in buffer.
  PULONG                BytesNeeded;
} HV_NET_ADAPTER_DATA, *PHV_NET_ADAPTER_DATA;

//
// Global driver structure.
//
typedef struct {
  // VMBus device object.
  PDEVICE_OBJECT    VmbusDeviceObject;

  // NDIS miniport wrapper handle.
  NDIS_HANDLE       NdisWrapperHandle;
} HV_NET_DATA, *PHV_NET_DATA;

extern HV_NET_DATA mHvNetData;
extern NDIS_PHYSICAL_ADDRESS HighestAcceptableMax;

#define HV_NET_DBG_ALL        0
#define HV_NET_DBG_TX_PKT     BIT0
#define HV_NET_DBG_RX_PKT     BIT1
#define HV_NET_DBG_INIT       BIT2
#define HV_NET_DBG_VMBUS      BIT3
#define HV_NET_DBG_OID        BIT4
#define HV_NET_DBG_RNDIS      BIT5

#if DBG
#define HvNetDbgPrint(netAdapterData, level, fmt, ...) { \
  if ((level == HV_NET_DBG_ALL) || ((netAdapterData)->DebugLevel & level)) { HvDbgPrint(fmt, ##__VA_ARGS__) } \
}
#else
#define HvNetDbgPrint(netAdapterData, level, fmt, ...)
#endif

//
// RNDIS functions.
//

VOID
HvpNetRndisProcessQueryCompletion(
  IN PHV_NET_ADAPTER_DATA           NetAdapterData,
  IN PRNDIS_MSG_QUERY_OID_COMPLETE  QueryCompleteMsg
  );

VOID
HvpNetRndisProcessSetCompletion(
  IN PHV_NET_ADAPTER_DATA         NetAdapterData,
  IN PRNDIS_MSG_SET_OID_COMPLETE  SetCompleteMsg
  );

NTSTATUS
HvpNetAllocateRndisRequest(
  IN  PHV_NET_ADAPTER_DATA    NetAdapterData,
  IN  ULONG                   MessageLength,
  OUT PHV_NET_RNDIS_REQUEST   *Request
  );

VOID
HvpNetFreeRndisRequest(
  IN PHV_NET_ADAPTER_DATA   NetAdapterData,
  IN PHV_NET_RNDIS_REQUEST  Request
  );

NTSTATUS
HvpNetSendRndisControlRequest(
  IN PHV_NET_ADAPTER_DATA   NetAdapterData,
  IN PHV_NET_RNDIS_REQUEST  Request
  );

NTSTATUS
HvpNetInitializeRndis(
  IN PHV_NET_ADAPTER_DATA NetAdapterData
  );

/// @brief Callback function invoked when new network adapter packets get received.
/// @param ChannelHandle The VMBus channel handle.
/// @param NetAdapterData A pointer to the network driver state.
VOID
HvpNetChannelCallback(
  IN HV_HANDLE            ChannelHandle,
  IN PHV_NET_ADAPTER_DATA NetAdapterData
  );

ULONG
HvpNetGetFreeTxIndex(
  IN OUT PHV_NET_ADAPTER_DATA NetAdapterData
  );


PHYPERV_NET_MSG
HvpNetAllocateMessage(
  VOID
  );

NTSTATUS
HvpNetNegotiateVersion(
  IN OUT PHV_NET_ADAPTER_DATA         NetAdapterData,
  IN     HYPERV_NET_PROTOCOL_VERSION  ProtocolVersion
  );

NTSTATUS
HvpNetSetupAdapter(
  IN OUT PHV_NET_ADAPTER_DATA      NetAdapterData
  );

/// @brief Sets up a NIC (or virtual NIC) for network I/O operations, claims all hardware resources necessary to the
///        NIC in the registry, and allocates resources the driver needs to carry out network I/O operations.
/// @param OpenErrorStatus Points to a variable that MiniportInitialize sets to an NDIS_STATUS_XXX code specifying
///                        additional information about the error if MiniportInitialize will return NDIS_STATUS_OPEN_ERROR. 
/// @param SelectedMediumIndex Points to a variable in which MiniportInitialize sets the index of the MediumArray element
///                            that specifies the medium type the driver or its NIC uses.
/// @param MediumArray Specifies an array of NdisMediumXxx values from which MiniportInitialize selects one that its NIC
///                    supports or that the driver supports as an interface to higher-level drivers.
/// @param MediumArraySize Specifies the number of elements at MediumArray.
/// @param MiniportAdapterHandle Specifies a handle identifying the miniport's NIC, which is assigned by the NDIS library.
///                              MiniportInitialize should save this handle; it is a required parameter in subsequent calls
///                              to NdisXxx functions.
/// @param WrapperConfigurationContext Specifies a handle used only during initialization for calls to NdisXxx configuration and
///                                    initialization functions. For example, this handle is a required parameter to NdisOpenConfiguration
///                                    and the NdisImmediateReadXxx and NdisImmediateWriteXxx functions.
/// @return NDIS return code.
NDIS_STATUS
HvNetNdisInitialize(
  OUT PNDIS_STATUS  OpenErrorStatus,
  OUT PUINT         SelectedMediumIndex,
  IN  PNDIS_MEDIUM  MediumArray,
  IN  UINT          MediumArraySize,
  IN  NDIS_HANDLE   MiniportAdapterHandle,
  IN  NDIS_HANDLE   WrapperConfigurationContext
  );

#endif
