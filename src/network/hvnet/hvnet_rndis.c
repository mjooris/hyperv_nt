//
// hvnet_rndis.c
// Hyper-V network driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvnet.h"

VOID
HvpNetRndisProcessQueryCompletion(
  IN PHV_NET_ADAPTER_DATA           NetAdapterData,
  IN PRNDIS_MSG_QUERY_OID_COMPLETE  QueryCompleteMsg
  )
{
  PVOID         informationBuffer;
  ULONG         informationBufferLength;
  PULONG        bytesWritten;
  PULONG        bytesNeeded;
  NDIS_STATUS   ndisStatus;

  //
  // Ensure an active OID query is in progress.
  //
  if (NetAdapterData->QueryRequest == NULL) {
    HvNetDbgPrint(NetAdapterData, 0, "Unexpected OID query completion message");
    return;
  }

  informationBuffer       = NetAdapterData->InformationBuffer;
  informationBufferLength = NetAdapterData->InformationBufferLength;
  bytesWritten            = NetAdapterData->BytesReadWritten;
  bytesNeeded             = NetAdapterData->BytesNeeded;

  *bytesWritten = 0;
  *bytesNeeded  = 0;

  if (QueryCompleteMsg->Status == RNDIS_STATUS_SUCCESS) {
    //
    // Ensure original buffer is large enough.
    // If not, return error with required length.
    //
    if (informationBufferLength >= QueryCompleteMsg->BufferLength) {
      HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "buffer len 0x%X, offset 0x%X", QueryCompleteMsg->BufferLength, QueryCompleteMsg->BufferOffset);
      NdisMoveMemory(
        informationBuffer,
        ((PUCHAR) QueryCompleteMsg) + sizeof (QueryCompleteMsg->Header) + QueryCompleteMsg->BufferOffset,
        QueryCompleteMsg->BufferLength
      );

      *bytesWritten = QueryCompleteMsg->BufferLength;
      ndisStatus = NDIS_STATUS_SUCCESS;
    } else {
      *bytesNeeded = QueryCompleteMsg->BufferLength;
      ndisStatus = NDIS_STATUS_INVALID_LENGTH;

      HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Buffer too small (0x%X > 0x%X)",
        informationBufferLength, *bytesNeeded);
    }
  } else {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "RNDIS error status: 0x%X", 
      QueryCompleteMsg->Status);

    switch (QueryCompleteMsg->Status) {
      case NDIS_STATUS_INVALID_OID:
      case NDIS_STATUS_INVALID_DATA:
      case NDIS_STATUS_NOT_SUPPORTED:
        ndisStatus = QueryCompleteMsg->Status;
        break;

      default:
        ndisStatus = NDIS_STATUS_NOT_ACCEPTED;
        break;
    }
  }

  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Complete OID query status: 0x%X, buf: 0x%X, written: 0x%X",
    ndisStatus, informationBuffer, *bytesWritten);

  PUSHORT ptr = (PUSHORT) informationBuffer;
  if (*bytesWritten >= 2) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Data[0]: 0x%04X", ptr[0]);
  }
  if (*bytesWritten >= 4) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Data[1]: 0x%04X", ptr[1]);
  }
  if (*bytesWritten >= 6) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Data[2]: 0x%04X", ptr[2]);
  }
  if (*bytesWritten >= 8) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Data[3]: 0x%04X", ptr[3]);
  }

  //
  // Invoke query completion function.
  //
  HvpNetFreeRndisRequest(NetAdapterData, NetAdapterData->QueryRequest);
  NetAdapterData->QueryRequest = NULL;
  NdisMQueryInformationComplete(NetAdapterData->MiniportAdapterHandle, ndisStatus);
}

VOID
HvpNetRndisProcessSetCompletion(
  IN PHV_NET_ADAPTER_DATA         NetAdapterData,
  IN PRNDIS_MSG_SET_OID_COMPLETE  SetCompleteMsg
  )
{
  PVOID         informationBuffer;
  ULONG         informationBufferLength;
  PULONG        bytesRead;
  PULONG        bytesNeeded;
  NDIS_STATUS   ndisStatus;

  //
  // Ensure an active OID query is in progress.
  //
  if (NetAdapterData->SetRequest == NULL) {
    HvNetDbgPrint(NetAdapterData, 0, "Unexpected OID set completion message");
    return;
  }

  informationBuffer       = NetAdapterData->InformationBuffer;
  informationBufferLength = NetAdapterData->InformationBufferLength;
  bytesRead               = NetAdapterData->BytesReadWritten;
  bytesNeeded             = NetAdapterData->BytesNeeded;

  *bytesRead   = 0;
  *bytesNeeded = 0;

  if (SetCompleteMsg->Status == RNDIS_STATUS_SUCCESS) {
    *bytesRead = informationBufferLength;
    ndisStatus = NDIS_STATUS_SUCCESS;
  } else {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "RNDIS error status: 0x%X", 
      SetCompleteMsg->Status);

    switch (SetCompleteMsg->Status) {
      case NDIS_STATUS_INVALID_OID:
      case NDIS_STATUS_INVALID_DATA:
      case NDIS_STATUS_NOT_SUPPORTED:
        ndisStatus = SetCompleteMsg->Status;
        break;

      default:
        ndisStatus = NDIS_STATUS_NOT_ACCEPTED;
        break;
    }
  }

  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_OID, "Complete OID set status: 0x%X, buf: 0x%X, read: 0x%X",
    ndisStatus, informationBuffer, *bytesRead);

  //
  // Invoke set completion function.
  //
  HvpNetFreeRndisRequest(NetAdapterData, NetAdapterData->SetRequest);
  NetAdapterData->SetRequest = NULL;
  NdisMSetInformationComplete(NetAdapterData->MiniportAdapterHandle, ndisStatus);
}

VOID
HvpNetRndisProcessIndicateStatus(
  IN PHV_NET_ADAPTER_DATA   NetAdapterData,
  IN PRNDIS_MSG_INDICATE    IndicateMsg
  )
{
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "Indicate status: 0x%X, length: 0x%X",
    IndicateMsg->Status, IndicateMsg->BufferLength);

  //
  // Forward status indication to NDIS.
  //
 /* NdisMIndicateStatus(
    NetAdapterData->MiniportAdapterHandle,
    IndicateMsg->Status,
    ((PUCHAR) IndicateMsg) + IndicateMsg->BufferOffset,
    IndicateMsg->BufferLength
  );*/
}

NTSTATUS
HvpNetAllocateRndisRequest(
  IN  PHV_NET_ADAPTER_DATA    NetAdapterData,
  IN  ULONG                   MessageLength,
  OUT PHV_NET_RNDIS_REQUEST   *Request
  )
{
  PHV_NET_RNDIS_REQUEST   rndisRequest;
  NTSTATUS                ntStatus;

  ntStatus = HvAllocateBuffer(MessageLength, &rndisRequest, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }
  rndisRequest->MessageLength = MessageLength;

  ntStatus = HvAllocateBuffer(
    rndisRequest->MessageLength,
    &rndisRequest->Message,
    &rndisRequest->Mdl
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvFreeBuffer(rndisRequest, NULL);
    return ntStatus;
  }

  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "Allocated request for message of %u bytes",
    rndisRequest->MessageLength);
  *Request = rndisRequest;

  return STATUS_SUCCESS;
}

VOID
HvpNetFreeRndisRequest(
  IN PHV_NET_ADAPTER_DATA   NetAdapterData,
  IN PHV_NET_RNDIS_REQUEST  Request
  )
{
  HvFreeBuffer(Request->Message, Request->Mdl);
  HvFreeBuffer(Request, NULL);
}

NTSTATUS
HvpNetSendRndisControlRequest(
  IN PHV_NET_ADAPTER_DATA   NetAdapterData,
  IN PHV_NET_RNDIS_REQUEST  Request
  )
{
  HYPERV_NET_MSG  networkMsg;

  //
  // Configure RNDIS control message packet.
  //
  NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                           = HyperVNetMsgTypeV1SendRndisPacket;
  networkMsg.V1.SendRndisPkt.ChannelType    = HyperVNetRndisChannelTypeControl;
  networkMsg.V1.SendRndisPkt.TxSectionIndex = HYPERV_NET_RNDIS_TX_SECTION_INVALID;
  networkMsg.V1.SendRndisPkt.TxSectionSize  = 0;

  //
  // Send the RNDIS control message.
  //
  return HvVmbusChannelWriteGpaPacket(
    NetAdapterData->ChannelHandle,
    Request->Mdl,
    &networkMsg,
    sizeof (networkMsg),
    TRUE,
    (ULONGLONG) Request
  );
}

NTSTATUS
HvpNetInitializeRndis(
  IN PHV_NET_ADAPTER_DATA NetAdapterData
  )
{
  PHV_NET_RNDIS_REQUEST   request;
  NTSTATUS                ntStatus;

  ntStatus = HvpNetAllocateRndisRequest(
    NetAdapterData, 
    sizeof (request->Message->Init), 
    &request
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  request->Message->Init.Header.Type      = RndisMsgTypeInit;
  request->Message->Init.Header.Length    = sizeof (request->Message->Init);
  request->Message->Init.MajorVersion     = 1;
  request->Message->Init.MinorVersion     = 0;
  request->Message->Init.MaxTransferSize  = 0x4000;

  //
  // Send the RNDIS initialization request and wait for acknowledgement.
  //
  HvResetEvent(&NetAdapterData->RndisInitEvent);
  ntStatus = HvpNetSendRndisControlRequest(NetAdapterData, request);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  if (!HvWaitEvent(&NetAdapterData->RndisInitEvent, HV_NETWORK_TIMEOUT)) {
    return STATUS_TIMEOUT;
  }

  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "RNDIS initialization completed, status: 0x%X",
    NetAdapterData->RndisInitMsg.Status);


  return STATUS_SUCCESS;
}
