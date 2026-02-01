//
// hvnet.c
// Hyper-V network driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvnet.h"

// Constant for NdisAllocateMemory calls.
NDIS_PHYSICAL_ADDRESS HighestAcceptableMax = NDIS_PHYSICAL_ADDRESS_CONST(-1,-1);

//
// Global driver data.
//
HV_NET_DATA gHvNetDriverData = { 0 };

static HV_GUID mVmbusNetworkId = VMBUS_ID_NETWORK;

VOID
HvNetNdisHalt(
  IN NDIS_HANDLE MiniportAdapterContext
  )
{
 // HvDbgPrint("start");
}

NDIS_STATUS
HvNetNdisInitialize(
  OUT PNDIS_STATUS  OpenErrorStatus,
  OUT PUINT         SelectedMediumIndex,
  IN  PNDIS_MEDIUM  MediumArray,
  IN  UINT          MediumArraySize,
  IN  NDIS_HANDLE   MiniportAdapterHandle,
  IN  NDIS_HANDLE   WrapperConfigurationContext
  )
{
  PNDIS_CONFIGURATION_PARAMETER configParam;

#if DBG
  NDIS_STRING           debugLevelStr = NDIS_STRING_CONST("DebugLevel");
#endif
  NDIS_STRING           instanceIdStr = HV_NETWORK_CONFIG_INSTANCE_ID;

  HV_HANDLE             channelHandle;
  HV_GUID               channelInstanceId;
  PHV_NET_ADAPTER_DATA  netAdapterData;
  NDIS_HANDLE           configHandle;
  UINT                  mediumIndex;
  NDIS_STATUS           ndisStatus;
  NTSTATUS              ntStatus;

  HvDebugPrint(1, "Initializing adapter (adapter: 0x%X, config: 0x%X)", MiniportAdapterHandle, WrapperConfigurationContext);

  //
  // Ensure 802.3 is a supported medium, as it is the only supported medium.
  //
  for (mediumIndex = 0; mediumIndex < MediumArraySize; mediumIndex++) {
    if (MediumArray[mediumIndex] == NdisMedium802_3) {
      break;
    }
  }

  if (mediumIndex == MediumArraySize) {
    HvDebugPrint(0, "Adapter medium is not supported");
    return NDIS_STATUS_UNSUPPORTED_MEDIA;
  }
  *SelectedMediumIndex = mediumIndex;

  //
  // Create the adapter data.
  //
  ntStatus = HvAllocateBuffer(sizeof (*netAdapterData), &netAdapterData, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to allocate adapter data buffer (0x%X)", ntStatus);
    return NDIS_STATUS_RESOURCES;
  }
  NdisZeroMemory(netAdapterData, sizeof (*netAdapterData));

  //
  // Open the NDIS config space.
  //
  NdisOpenConfiguration(&ndisStatus, &configHandle, WrapperConfigurationContext);
  if (ndisStatus != NDIS_STATUS_SUCCESS) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to open configuration (0x%X)", ndisStatus);
    HvFreeBuffer(netAdapterData, NULL);
    return ndisStatus;
  }

#if DBG
  //
  // Get the debug level from the registry.
  //
  NdisReadConfiguration(
    &ndisStatus,
    &configParam,
    configHandle,
    &debugLevelStr,
    NdisParameterInteger
  );
  if (ndisStatus == NDIS_STATUS_SUCCESS) {
    netAdapterData->DebugLevel = configParam->ParameterData.IntegerData;
  }
#endif

  //
  // Get the adapter instance ID from the registry.
  //
  NdisReadConfiguration(
    &ndisStatus,
    &configParam,
    configHandle,
    &instanceIdStr,
    NdisParameterString
  );
  if (ndisStatus != NDIS_STATUS_SUCCESS) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to read instance ID (0x%X)", ndisStatus);
    HvFreeBuffer(netAdapterData, NULL);
    return ndisStatus;
  }

  //
  // Convert string to GUID.
  //
  ntStatus = HvGuidFromUnicodeString(&configParam->ParameterData.StringData, &channelInstanceId);
  NdisCloseConfiguration(configHandle);
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to parse instance ID (0x%X)", ntStatus);
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_ADAPTER_NOT_FOUND;
  }

  HvNetDebugPrint(netAdapterData, 1, "Instance ID: %08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
    channelInstanceId.Data1, channelInstanceId.Data2, channelInstanceId.Data3,
    channelInstanceId.Data4[0], channelInstanceId.Data4[1], channelInstanceId.Data4[2], channelInstanceId.Data4[3],
    channelInstanceId.Data4[4], channelInstanceId.Data4[5], channelInstanceId.Data4[6], channelInstanceId.Data4[7]
  );

  //
  // Get the Hyper-V network adapter channel handle.
  //
  ntStatus = HvVmbusGetChannelInstance(
    gHvNetDriverData.VmbusDeviceObject,
    &mVmbusNetworkId,
    &channelInstanceId,
    &channelHandle
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to get channel VMBus network device object (0x%X)", ntStatus);
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_ADAPTER_NOT_FOUND;
  }
  HvNetDebugPrint(netAdapterData, 1, "Got network adapter on channel %u", HvVmbusChannelGetId(channelHandle));

  //HvVmbusChannelSetDebug(channelHandle, HVCHANNEL_DEBUG_MGMT | HVCHANNEL_DEBUG_MSG_WRAP);

  //HvVmbusChannelSetStatsDebug(channelHandle, TRUE);


  netAdapterData->ChannelHandle = channelHandle;
  netAdapterData->MiniportAdapterHandle = MiniportAdapterHandle;

  NdisMSetAttributes(
    MiniportAdapterHandle,
    (NDIS_HANDLE) netAdapterData,
    TRUE,
    NdisInterfaceInternal
  );

  ndisStatus = NdisMAllocateMapRegisters(
    MiniportAdapterHandle,
    0,
    TRUE,
    20,
    1514
  );
  if (ndisStatus != NDIS_STATUS_SUCCESS) {
   // HvNetDbgPrint(netAdapterData, 0, "Failed to allocate the map registers");
    HvFreeBuffer(netAdapterData, NULL);
    return ndisStatus;
  }

  InitializeListHead(&netAdapterData->RndisRequestList);

  NdisAllocateSpinLock(&netAdapterData->TxSectionLock);

  netAdapterData->PacketBufferLength = HV_NETWORK_PKT_BUFFER_SIZE;
  ntStatus = HvAllocateBuffer(
    netAdapterData->PacketBufferLength,
    &netAdapterData->PacketBuffer,
    NULL
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_RESOURCES;
  }

  netAdapterData->PacketHeaderBufferLength = PAGE_SIZE;
  ntStatus = HvAllocateBuffer(
    netAdapterData->PacketHeaderBufferLength,
    &netAdapterData->PacketHeaderBuffer,
    NULL
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_RESOURCES;
  }

  // Initialize events.
  HvInitializeEvent(&netAdapterData->CompletionInitMsgEvent);
  HvInitializeEvent(&netAdapterData->RndisInitEvent);

  //
  // Open the network adapter channel.
  //
  ntStatus = HvVmbusChannelOpen(
    channelHandle,
    HV_NETWORK_RING_SIZE,
    HV_NETWORK_RING_SIZE,
    (PHVCHANNEL_CALLBACK) HvpNetChannelCallback,
    netAdapterData
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to open channel (0x%X)", ntStatus);
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_OPEN_FAILED;
  }

  ntStatus = HvpNetSetupAdapter(netAdapterData);
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_OPEN_FAILED;
  }

  //
  // Initialize the RNDIS channel.
  //
  ntStatus = HvpNetInitializeRndis(netAdapterData);
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(netAdapterData, NULL);
    return NDIS_STATUS_OPEN_FAILED;
  }

  return ndisStatus;
}

NDIS_STATUS
HvNetNdisQueryInformation(
  IN  NDIS_HANDLE MiniportAdapterContext,
  IN  NDIS_OID    Oid,
  IN  PVOID       InformationBuffer,
  IN  ULONG       InformationBufferLength,
  OUT PULONG      BytesWritten,
  OUT PULONG      BytesNeeded
  )
{
  PHV_NET_ADAPTER_DATA    netAdapterData;
  PRNDIS_MSG_QUERY_OID    queryOidMsg;
  NTSTATUS                ntStatus;

  netAdapterData = (PHV_NET_ADAPTER_DATA) MiniportAdapterContext;

  if (netAdapterData->QueryRequest != NULL) {
    return NDIS_STATUS_NOT_ACCEPTED;
  }

  //
  // Allocate a new RNDIS request for querying the specified OID.
  //
  ntStatus = HvpNetAllocateRndisRequest(
    netAdapterData,
    sizeof (*queryOidMsg),
    &netAdapterData->QueryRequest
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to allocate OID query request");
    return NDIS_STATUS_RESOURCES;
  }

  //
  // Configure OID query request.
  // Buffer offset must not be zero for Hyper-V, even though RNDIS spec says it should be for a query.
  //
  queryOidMsg = &netAdapterData->QueryRequest->Message->QueryOid;

  queryOidMsg->Header.Type      = RndisMsgTypeQuery;
  queryOidMsg->Header.Length    = sizeof (*queryOidMsg);
  queryOidMsg->Oid              = Oid;
  queryOidMsg->BufferOffset     = sizeof (*queryOidMsg) - sizeof (queryOidMsg->Header);
  queryOidMsg->BufferLength     = 0;
  queryOidMsg->DeviceVcHandle   = 0;

  //
  // Store function params for completion later.
  //
  netAdapterData->InformationBuffer       = InformationBuffer;
  netAdapterData->InformationBufferLength = InformationBufferLength;
  netAdapterData->BytesReadWritten        = BytesWritten;
  netAdapterData->BytesNeeded             = BytesNeeded;

  //
  // Send the OID query request to Hyper-V.
  //
  HvNetDebugPrint(netAdapterData, 2, "Query OID 0x%X started to buffer: 0x%X, length: 0x%X",
    queryOidMsg->Oid, netAdapterData->InformationBuffer, netAdapterData->InformationBufferLength);
  ntStatus = HvpNetSendRndisControlRequest(netAdapterData, netAdapterData->QueryRequest);
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to send OID query request (0x%X)", ntStatus);

    HvpNetFreeRndisRequest(netAdapterData, netAdapterData->QueryRequest);
    netAdapterData->QueryRequest = NULL;

    *BytesWritten = 0;
    *BytesNeeded  = 0;
    return NDIS_STATUS_FAILURE;
  }

  return NDIS_STATUS_PENDING;
}

NDIS_STATUS
HvNetNdisReset(
    OUT PBOOLEAN AddressingReset,
    IN NDIS_HANDLE MiniportAdapterContext
    )

    {
  //HvDbgPrint("start");
  return NDIS_STATUS_SUCCESS;
    }

NDIS_STATUS
HvNetNdisSend(
  IN NDIS_HANDLE  MiniportAdapterContext,
  IN PNDIS_PACKET Packet,
  IN UINT         Flags
  )
{
  PHV_NET_ADAPTER_DATA    netAdapterData;
  PRNDIS_MSG_DATA_PACKET  rndisDataMsg;
  HYPERV_NET_MSG          networkMsg;
  UINT                    physicalBufferCount;
  UINT                    ndisBufferCount;
  PNDIS_BUFFER            ndisCurrentBuffer;
  UINT                    totalPacketLength;
  UINT                    totalPacketLengthPadded;
  PVOID                   buffer;
  UINT                    bufferLength;

  ULARGE_INTEGER          transId;
  PUCHAR                  txSectionPtr;
  ULONG                   txSectionIndex;
  ULONG                   txSectionsRemaining;
  NTSTATUS                ntStatus;

  netAdapterData = (PHV_NET_ADAPTER_DATA) MiniportAdapterContext;


    netAdapterData->test = TRUE;
  //
  // Query the packet info.
  //
  NdisQueryPacket(
    Packet,
    &physicalBufferCount,
    &ndisBufferCount,
    &ndisCurrentBuffer,
    &totalPacketLength
  );

  if ((totalPacketLength == 0) || (totalPacketLength > netAdapterData->TxSectionLength)) {
    HvNetDebugPrint(netAdapterData, 0, "Invalid network packet");
    return NDIS_STATUS_FAILURE;
  }

  //
  // Get free TX section to place packet into.
  //
  txSectionsRemaining = netAdapterData->TxSectionCount;
  NdisAcquireSpinLock(&netAdapterData->TxSectionLock);

  txSectionIndex = netAdapterData->TxSectionNextIndex;
  while ((txSectionsRemaining > 0) && (netAdapterData->TxPackets[txSectionIndex] != NULL)) {
    txSectionIndex++;
    if (txSectionIndex >= netAdapterData->TxSectionCount) {
      txSectionIndex = 0;
    }
    txSectionsRemaining--;
  }

  if (txSectionsRemaining == 0) {
    NdisReleaseSpinLock(&netAdapterData->TxSectionLock);
    HvNetDebugPrint(netAdapterData, 0, "No more free TX sections");
    return NDIS_STATUS_RESOURCES;
  }

  netAdapterData->TxSectionNextIndex = txSectionIndex + 1;
  if (netAdapterData->TxSectionNextIndex >= netAdapterData->TxSectionCount) {
    netAdapterData->TxSectionNextIndex = 0;
  }
  netAdapterData->TxPackets[txSectionIndex] = Packet;
  NdisReleaseSpinLock(&netAdapterData->TxSectionLock);

  txSectionPtr = &netAdapterData->TxBuffer[netAdapterData->TxSectionLength * txSectionIndex];

  totalPacketLengthPadded = (totalPacketLength < 60) ? 60 : totalPacketLength;
  HvNetDebugPrint(netAdapterData, 3, "TX pkt: 0x%X, len: 0x%X (0x%X), flags: 0x%X, TX index: %u",
    ndisCurrentBuffer, totalPacketLength, totalPacketLengthPadded, Flags, txSectionIndex);

  //
  // Setup RNDIS message located in the TX section for sending the packet.
  //
  rndisDataMsg = (PRNDIS_MSG_DATA_PACKET) txSectionPtr;
  NdisZeroMemory(rndisDataMsg, sizeof (*rndisDataMsg));

  rndisDataMsg->Header.Type   = RndisMsgTypePacket;
  rndisDataMsg->Header.Length = sizeof (*rndisDataMsg) + totalPacketLengthPadded;
  rndisDataMsg->DataOffset    = sizeof (*rndisDataMsg) - sizeof (rndisDataMsg->Header);
  rndisDataMsg->DataLength    = totalPacketLengthPadded;

  //
  // Copy the packet data to the TX section.
  //
  txSectionPtr += sizeof (*rndisDataMsg);
  do {
    NdisQueryBuffer(
      ndisCurrentBuffer,
      &buffer,
      &bufferLength
    );
    NdisMoveMemory(txSectionPtr, buffer, bufferLength);
    txSectionPtr += bufferLength;

    NdisGetNextBuffer(ndisCurrentBuffer, &ndisCurrentBuffer);
  } while (ndisCurrentBuffer != NULL);

  NdisZeroMemory(txSectionPtr, totalPacketLengthPadded - totalPacketLength);

  //
  // Setup the network message.
  //
  //NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                           = HyperVNetMsgTypeV1SendRndisPacket;
  networkMsg.V1.SendRndisPkt.ChannelType    = HyperVNetRndisChannelTypeData;
  networkMsg.V1.SendRndisPkt.TxSectionIndex = txSectionIndex;
  networkMsg.V1.SendRndisPkt.TxSectionSize  = rndisDataMsg->Header.Length;

  //
  // Send the completed RNDIS message to Hyper-V.
  //
  transId.LowPart  = txSectionIndex;
  transId.HighPart = HV_NETWORK_TX_TRANS_ID_HIGH;
  ntStatus = HvVmbusChannelWritePacket(
    netAdapterData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &networkMsg,
    sizeof (networkMsg),
    TRUE,
    transId.QuadPart
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to send packet (0x%X)", ntStatus);
    return NDIS_STATUS_FAILURE;
  }

  //NdisMSendComplete(netAdapterData->MiniportAdapterHandle, Packet, NDIS_STATUS_SUCCESS);
  return NDIS_STATUS_SUCCESS;
}

NDIS_STATUS
HvNetNdisSetInformation(
  IN  NDIS_HANDLE MiniportAdapterContext,
  IN  NDIS_OID    Oid,
  IN  PVOID       InformationBuffer,
  IN  ULONG       InformationBufferLength,
  OUT PULONG      BytesRead,
  OUT PULONG      BytesNeeded
  )
{
  PHV_NET_ADAPTER_DATA    netAdapterData;
  PRNDIS_MSG_SET_OID      setOidMsg;
  NTSTATUS                ntStatus;

  netAdapterData = (PHV_NET_ADAPTER_DATA) MiniportAdapterContext;

  if (netAdapterData->SetRequest != NULL) {
    return NDIS_STATUS_NOT_ACCEPTED;
  }

  //
  // Allocate a new RNDIS request for setting the specified OID.
  //
  ntStatus = HvpNetAllocateRndisRequest(
    netAdapterData,
    sizeof (*setOidMsg) + InformationBufferLength,
    &netAdapterData->SetRequest
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to allocate OID set request");
    return NDIS_STATUS_RESOURCES;
  }

  //
  // Configure OID set request.
  //
  setOidMsg = &netAdapterData->SetRequest->Message->SetOid;

  setOidMsg->Header.Type      = RndisMsgTypeSet;
  setOidMsg->Header.Length    = sizeof (*setOidMsg) + InformationBufferLength;
  setOidMsg->Oid              = Oid;
  setOidMsg->BufferOffset     = sizeof (*setOidMsg) - sizeof (setOidMsg->Header);
  setOidMsg->BufferLength     = InformationBufferLength;
  setOidMsg->DeviceVcHandle   = 0;

  //
  // Copy OID data to request buffer.
  //
  NdisMoveMemory(setOidMsg + 1, InformationBuffer, InformationBufferLength);

  //
  // Store function params for completion later.
  //
  netAdapterData->InformationBuffer       = InformationBuffer;
  netAdapterData->InformationBufferLength = InformationBufferLength;
  netAdapterData->BytesReadWritten        = BytesRead;
  netAdapterData->BytesNeeded             = BytesNeeded;

  //
  // Send the OID query request to Hyper-V.
  //
  HvNetDebugPrint(netAdapterData, 2, "Set OID 0x%X started from buffer: 0x%X, length: 0x%X",
    setOidMsg->Oid, netAdapterData->InformationBuffer, netAdapterData->InformationBufferLength);
  ntStatus = HvpNetSendRndisControlRequest(netAdapterData, netAdapterData->SetRequest);
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDebugPrint(netAdapterData, 0, "Failed to send OID set request (0x%X)", ntStatus);

    HvpNetFreeRndisRequest(netAdapterData, netAdapterData->SetRequest);
    netAdapterData->SetRequest = NULL;

    *BytesRead   = 0;
    *BytesNeeded = 0;
    return NDIS_STATUS_FAILURE;
  }

  return NDIS_STATUS_PENDING;
}

NDIS_STATUS
HvNetNdisTransferData(
  OUT PNDIS_PACKET  Packet,
  OUT PUINT         BytesTransferred,
  IN  NDIS_HANDLE   MiniportAdapterContext,
  IN  NDIS_HANDLE   MiniportReceiveContext,
  IN  UINT          ByteOffset,
  IN  UINT          BytesToTransfer
  )
{
 // HvDbgPrint("start");
  return STATUS_SUCCESS;
}

/// @brief Hyper-V network driver entry point.
///        The driver entry point simply initializes the NDIS miniport driver structures, it
///        does not actually initialize any network adapters.
/// @param DriverObject A pointer to the driver object.
/// @param RegistryPath The registry path for this driver.
/// @return STATUS_SUCCESS if the driver was successfully initialized.
NTSTATUS
DriverEntry(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath
  )
{
  NDIS_MINIPORT_CHARACTERISTICS ndisCharactistics;
  NDIS_STATUS                   ndisStatus;
  NTSTATUS                      ntStatus;

#if DBG
  //
  // Get the debug level.
  //
  gHvNetDriverData.DebugLevel = HvGetDebugLevel(RegistryPath, NULL);
#endif

  HvDebugPrint(1, "Hyper-V network driver starting");

  // Ensure the driver is running on Hyper-V.
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Get VMBus device object.
  ntStatus = HvVmbusGetDeviceObject(&gHvNetDriverData.VmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Initialize the NDIS wrapper.
  NdisMInitializeWrapper(&gHvNetDriverData.NdisWrapperHandle, DriverObject, RegistryPath, NULL);
  HvDebugPrint(1, "NDIS handle 0x%X", gHvNetDriverData.NdisWrapperHandle);

  // Initialize the NDIS miniport charactistics.
  ndisCharactistics.MajorNdisVersion = 3;
  ndisCharactistics.MinorNdisVersion = 0;
  ndisCharactistics.CheckForHangHandler = NULL;
  ndisCharactistics.DisableInterruptHandler = NULL;
  ndisCharactistics.EnableInterruptHandler = NULL;
  ndisCharactistics.HaltHandler = HvNetNdisHalt;
  ndisCharactistics.HandleInterruptHandler = NULL;
  ndisCharactistics.InitializeHandler = HvNetNdisInitialize;
  ndisCharactistics.ISRHandler = NULL;
  ndisCharactistics.QueryInformationHandler = HvNetNdisQueryInformation;
  ndisCharactistics.ReconfigureHandler = NULL;
  ndisCharactistics.ResetHandler = HvNetNdisReset;
  ndisCharactistics.SendHandler = HvNetNdisSend;
  ndisCharactistics.SetInformationHandler = HvNetNdisSetInformation;
  ndisCharactistics.TransferDataHandler = HvNetNdisTransferData;

  // Register the NDIS miniport.
  ndisStatus = NdisMRegisterMiniport(
    gHvNetDriverData.NdisWrapperHandle,
    &ndisCharactistics,
    sizeof (ndisCharactistics)
  );
  if (ndisStatus != NDIS_STATUS_SUCCESS) {
    HvDebugPrint(0, "Failed to register the NDIS miniport (0x%X)", ndisStatus);
    return STATUS_UNSUCCESSFUL;
  }

  HvDebugPrint(1, "Hyper-V network driver started");
  return STATUS_SUCCESS;
}
