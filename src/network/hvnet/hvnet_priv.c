//
// hvnet_priv.c
// Hyper-V network driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvnet.h"
#include "ntcompat.h"

VOID
HvpNetChannelCallback(
  IN HV_HANDLE            ChannelHandle,
  IN PHV_NET_ADAPTER_DATA NetAdapterData
  )
{
  PVMBUS_PACKET_HEADER          pktHeader;
  ULONG                         pktHeaderLength;
  PVMBUS_TRANSFER_RANGES_PACKET pktTransferRanges;
  PHYPERV_NET_MSG               networkMsg;
  ULONG                         networkMsgLength;
  ULONG                         txSectionIndex;
  PNDIS_PACKET                  ndisPacket;
  PRNDIS_MSG                    rndisMsg;
  PRNDIS_MSG_DATA_PACKET        rndisDataMsg;
  PUCHAR                        rxDataPtr;
  BOOLEAN                       indicateReceiveComplete;
  NTSTATUS                      ntStatus;

  pktHeader  = (PVMBUS_PACKET_HEADER) NetAdapterData->PacketHeaderBuffer;
  networkMsg = (PHYPERV_NET_MSG) NetAdapterData->PacketBuffer;

  //
  // Handle pending packets.
  //
  indicateReceiveComplete = FALSE;
  while (TRUE) {
    //
    // Read the next packet into the temporary buffer.
    //
    pktHeaderLength  = NetAdapterData->PacketHeaderBufferLength;
    networkMsgLength = NetAdapterData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      ChannelHandle,
      pktHeader,
      &pktHeaderLength,
      networkMsg,
      &networkMsgLength
    );
    if (ntStatus == STATUS_NOT_FOUND) {
      break;
    } else if (!NT_SUCCESS(ntStatus)) {
      HvDbgPrint("got an error 0x%X", ntStatus);
      break;
    }

    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_VMBUS,
      "Got VMBus packet type %u, length %u, type 0x%X, trans ID: 0x%08X%08X",
      pktHeader->Type, networkMsgLength, networkMsg->Type, pktHeader->TransactionId.HighPart, pktHeader->TransactionId.LowPart);
    switch (pktHeader->Type) {
      //
      // Handle completion packets from various requests or outbound data packets.
      //
      case VmbusPacketTypeCompletion:
        switch (networkMsg->Type) {
          case HyperVNetMsgTypeInitComplete:
          case HyperVNetMsgTypeV1SendRxBufferComplete:
          case HyperVNetMsgTypeV1SendTxBufferComplete:
            RtlCopyMemory(&NetAdapterData->CompletionInitMsg, networkMsg, sizeof (NetAdapterData->CompletionInitMsg));
            HvSetEvent(&NetAdapterData->CompletionInitMsgEvent);
            break;

          case HyperVNetMsgTypeV1SendRndisPacketComplete:
            //
            // Handle outbound data packet completions.
            //
            if (pktHeader->TransactionId.HighPart == HV_NETWORK_TX_TRANS_ID_HIGH) {
              txSectionIndex = pktHeader->TransactionId.LowPart;

              //
              // Ensure packet is present at the TX section index.
              //
              NdisDprAcquireSpinLock(&NetAdapterData->TxSectionLock);
              if (NetAdapterData->TxPackets[txSectionIndex] == NULL) {
                NdisDprReleaseSpinLock(&NetAdapterData->TxSectionLock);
                break;
              }

              //
              // Get the packet and release the TX section index.
              //
              ndisPacket = NetAdapterData->TxPackets[txSectionIndex];
              NetAdapterData->TxPackets[txSectionIndex] = NULL;
              NdisDprReleaseSpinLock(&NetAdapterData->TxSectionLock);

              //
              // Notify NDIS the packet was successfully sent.
              //
              HvNetDbgPrint(NetAdapterData, HV_NET_DBG_TX_PKT, "TX pkt 0x%X completed at TX index %u",
                ndisPacket, txSectionIndex);
             // NdisMSendComplete(NetAdapterData->MiniportAdapterHandle, ndisPacket, NDIS_STATUS_SUCCESS);
            }
            break;
        }
        break;

      //
      // Handle new inbound RNDIS packets.
      //
      case VmbusPacketTypeDataUsingTransferPages:
        pktTransferRanges = (PVMBUS_TRANSFER_RANGES_PACKET) pktHeader;
        if ((networkMsg->Type != HyperVNetMsgTypeV1SendRndisPacket) || (pktTransferRanges->TransferPagesetId != HV_NETWORK_RX_BUFFER_ID)) {
          HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL, "Invalid transfer packet, type: 0x%X, RX ID: 0x%X", networkMsg->Type, pktTransferRanges->TransferPagesetId);
          break;
        }
        if (pktTransferRanges->RangeCount == 0) {
          break;
        }

        //
        // Process each RNDIS packet in the message.
        //
        HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "%u RNDIS packets, pkt[0] at 0x%X, length: 0x%X",
          pktTransferRanges->RangeCount, pktTransferRanges->Ranges[0].Offset, pktTransferRanges->Ranges[0].Length);
        for (ULONG i = 0; i < pktTransferRanges->RangeCount; i++) {
          if (pktTransferRanges->Ranges[i].Offset >= NetAdapterData->RxBufferLength) {
            continue;
          }

          rndisMsg = (PRNDIS_MSG) &NetAdapterData->RxBuffer[pktTransferRanges->Ranges[i].Offset];
          if (rndisMsg->Header.Length > pktTransferRanges->Ranges[i].Length) {
            continue;
          }

          HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RNDIS, "RNDIS packet type 0x%X at offset 0x%X, length: 0x%X",
            rndisMsg->Header.Type, pktTransferRanges->Ranges[i].Offset, rndisMsg->Header.Length);
          switch (rndisMsg->Header.Type) {
            //
            // Inbound RNDIS data.
            //
            case RndisMsgTypePacket:
              rndisDataMsg = &rndisMsg->DataPacket;
              HvNetDbgPrint(NetAdapterData, HV_NET_DBG_RX_PKT, "Received pkt offset: 0x%X, len: 0x%X",
                rndisDataMsg->DataOffset, rndisDataMsg->DataLength);
              rxDataPtr = (PUCHAR)(&rndisDataMsg->DataOffset) + rndisDataMsg->DataOffset;

              indicateReceiveComplete = TRUE;
              NdisMEthIndicateReceive(
                NetAdapterData->MiniportAdapterHandle,
                (NDIS_HANDLE) NetAdapterData,
                rxDataPtr,
                14,
                rxDataPtr + 14,
                rndisDataMsg->DataLength - 14,
                rndisDataMsg->DataLength - 14
              );
              break;

            //
            // RNDIS initialization completed.
            //
            case RndisMsgTypeInitComplete:
              RtlCopyMemory(&NetAdapterData->RndisInitMsg, rndisMsg, sizeof (NetAdapterData->RndisInitMsg));
              HvSetEvent(&NetAdapterData->RndisInitEvent);
              break;

            //
            // Query OID completed.
            //
            case RndisMsgTypeQueryComplete:
              HvpNetRndisProcessQueryCompletion(NetAdapterData, &rndisMsg->QueryOidComplete);
              break;

            //
            // Set OID completed.
            //
            case RndisMsgTypeSetComplete:
              HvpNetRndisProcessSetCompletion(NetAdapterData, &rndisMsg->SetOidComplete);
              break;

            //
            // Status change from Hyper-V.
            //
            case RndisMsgTypeIndicate:
              HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL, "got a status change");
              if (NetAdapterData->test) {
              NetAdapterData->DebugLevel |= HV_NET_DBG_TX_PKT;
              NetAdapterData->DebugLevel |= HV_NET_DBG_RX_PKT;
              }

             // HvpNetRndisProcessIndicateStatus(NetAdapterData, &rndisMsg->Indicate);
              break;
          }
        }

        //
        // Send completion packet back to Hyper-V.
        //
        //RtlZeroMemory(networkMsg, sizeof (*networkMsg));
        networkMsg->Type                           = HyperVNetMsgTypeV1SendRndisPacketComplete;
        networkMsg->V1.SendRndisPktComplete.Status = HyperVNetMsgStatusSuccess;

        HvVmbusChannelWritePacket(
          ChannelHandle,
          VmbusPacketTypeCompletion,
          networkMsg,
          sizeof (*networkMsg),
          FALSE,
          pktTransferRanges->Header.TransactionId.QuadPart
        );
        break;

      default:
        break;
    }
  }

  if (indicateReceiveComplete) {
    NdisMEthIndicateReceiveComplete(NetAdapterData->MiniportAdapterHandle);
  }
}

NTSTATUS
HvpNetNegotiateVersion(
  IN OUT PHV_NET_ADAPTER_DATA         NetAdapterData,
  IN     HYPERV_NET_PROTOCOL_VERSION  ProtocolVersion
  )
{
  HYPERV_NET_MSG        networkMsg;
  PHYPERV_NET_MSG       networkCompMsg;
  HYPERV_NET_MSG_STATUS netStatus;
  NTSTATUS              ntStatus;

  //
  // Configure initialization message with specified version.
  //
  HvNetDbgPrint(NetAdapterData, 0, "1 here");
  NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                        = HyperVNetMsgTypeInitVersion;
  networkMsg.Init.InitVersion.MaxVersion = ProtocolVersion;
  networkMsg.Init.InitVersion.MinVersion = ProtocolVersion;

  HvNetDbgPrint(NetAdapterData, 0, "in here");

  //
  // Send message to Hyper-V and wait for response.
  //
  HvResetEvent(&NetAdapterData->CompletionInitMsgEvent);
  ntStatus = HvVmbusChannelWritePacket(
    NetAdapterData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &networkMsg,
    sizeof (networkMsg),
    TRUE,
    0
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  if (!HvWaitEvent(&NetAdapterData->CompletionInitMsgEvent, HV_NETWORK_TIMEOUT)) {
    HvDbgPrint("Timed out waiting for protocol response");
    return STATUS_TIMEOUT;
  }

    HvNetDbgPrint(NetAdapterData, 0, "then here");

  networkCompMsg = &NetAdapterData->CompletionInitMsg;
  if (networkCompMsg->Type != HyperVNetMsgTypeInitComplete) {
    return STATUS_IO_DEVICE_ERROR;
  }

  //
  // Check if the specified version was accepted.
  //
  netStatus = networkCompMsg->Init.InitComplete.Status;
  HvNetDbgPrint(NetAdapterData, 0, "Version 0x%X supported status: 0x%X", ProtocolVersion, netStatus);
  if (netStatus != HyperVNetMsgStatusSuccess) {
    return STATUS_NOT_SUPPORTED;
  }
  
  return STATUS_SUCCESS;
}

NTSTATUS
HpvNetSendNDISVersion(
  IN OUT PHV_NET_ADAPTER_DATA   NetAdapterData
  )
{
  HYPERV_NET_MSG      networkMsg;
  NTSTATUS            ntStatus;

  //
  // Create network message.
  //
  NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                     = HyperVNetMsgTypeV1SendNdisVersion;
  networkMsg.V1.SendNDISVersion.Major = 6;
  networkMsg.V1.SendNDISVersion.Minor = 1;

  ntStatus = HvVmbusChannelWritePacket(
    NetAdapterData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &networkMsg,
    sizeof (networkMsg),
    FALSE,
    0
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, 0, "Failed to send the NDIS version (0x%X)", ntStatus);
  }

  return ntStatus;
}

NTSTATUS
HvpNetSetupBuffers(
  IN OUT PHV_NET_ADAPTER_DATA   NetAdapterData
  )
{
  HYPERV_NET_MSG        networkMsg;
  PHYPERV_NET_MSG       networkCompMsg;
  HYPERV_NET_MSG_STATUS netStatus;
  NTSTATUS              ntStatus;

  //
  // Calculate receive and transmit buffer sizes.
  //
  NetAdapterData->RxBufferLength =
    (NetAdapterData->ProtocolVersion > HyperVNetProtocolVersion2) ?
    HV_NETWORK_RX_BUFFER_SIZE : HV_NETWORK_RX_BUFFER_LEGACY_SIZE;
  NetAdapterData->TxBufferLength = HV_NETWORK_TX_BUFFER_SIZE;

  //
  // Allocate and configure GPADL for receive and transmit buffers.
  //
  ntStatus = HvVmbusChannelCreateGpadl(
    NetAdapterData->ChannelHandle,
    NetAdapterData->RxBufferLength,
    &NetAdapterData->RxBuffer,
    &NetAdapterData->RxBufferGpadlId
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to create RX GPADL (0x%X)", ntStatus);
    return ntStatus;
  }

  ntStatus = HvVmbusChannelCreateGpadl(
    NetAdapterData->ChannelHandle,
    NetAdapterData->TxBufferLength,
    &NetAdapterData->TxBuffer,
    &NetAdapterData->TxBufferGpadlId
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to create TX GPADL (0x%X)", ntStatus);
    return ntStatus;
  }

  //
  // Configure send RX buffer message.
  //
  NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                     = HyperVNetMsgTypeV1SendRxBuffer;
  networkMsg.V1.SendRxBuffer.GpadlId  = NetAdapterData->RxBufferGpadlId;
  networkMsg.V1.SendRxBuffer.Id       = HV_NETWORK_RX_BUFFER_ID;

  //
  // Send message to Hyper-V and wait for response.
  //
  HvResetEvent(&NetAdapterData->CompletionInitMsgEvent);
  ntStatus = HvVmbusChannelWritePacket(
    NetAdapterData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &networkMsg,
    sizeof (networkMsg),
    TRUE,
    0
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to send RX buffer message (0x%X)", ntStatus);
    return ntStatus;
  }

  if (!HvWaitEvent(&NetAdapterData->CompletionInitMsgEvent, HV_NETWORK_TIMEOUT)) {
    HvNetDbgPrint(NetAdapterData, 0, "Timed out waiting for RX buffer acknowledgment");
    return STATUS_TIMEOUT;
  }

  networkCompMsg = &NetAdapterData->CompletionInitMsg;
  if (networkCompMsg->Type != HyperVNetMsgTypeV1SendRxBufferComplete) {
    return STATUS_IO_DEVICE_ERROR;
  }

  netStatus = networkCompMsg->V1.SendRxBufferComplete.Status;
  if (netStatus != HyperVNetMsgStatusSuccess) {
    HvNetDbgPrint(NetAdapterData, 0, "RX buffer configuration failed (0x%X)", netStatus);
    return STATUS_NOT_SUPPORTED;
  }
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_INIT, "RX buffer at 0x%X, GPADL: %u",
    NetAdapterData->RxBuffer, NetAdapterData->RxBufferGpadlId);

  //
  // Ensure only one 1 receive section is present.
  //
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_INIT, "RX buffer sections: %u, offset: %u",
    networkCompMsg->V1.SendRxBufferComplete.NumSections, networkCompMsg->V1.SendRxBufferComplete.Sections[0]);
  if ((networkCompMsg->V1.SendRxBufferComplete.NumSections != 1) || (networkCompMsg->V1.SendRxBufferComplete.Sections[0].StartOffset != 0)) {
    return STATUS_NOT_SUPPORTED;
  }

  //
  // Configure send TX buffer message.
  //
  NdisZeroMemory(&networkMsg, sizeof (networkMsg));
  networkMsg.Type                     = HyperVNetMsgTypeV1SendTxBuffer;
  networkMsg.V1.SendTxBuffer.GpadlId  = NetAdapterData->TxBufferGpadlId;
  networkMsg.V1.SendTxBuffer.Id       = HV_NETWORK_TX_BUFFER_ID;

  //
  // Send message to Hyper-V and wait for response.
  //
  HvResetEvent(&NetAdapterData->CompletionInitMsgEvent);
  ntStatus = HvVmbusChannelWritePacket(
    NetAdapterData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &networkMsg,
    sizeof (networkMsg),
    TRUE,
    0
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to send TX buffer message (0x%X)", ntStatus);
    return ntStatus;
  }

  if (!HvWaitEvent(&NetAdapterData->CompletionInitMsgEvent, HV_NETWORK_TIMEOUT)) {
    HvNetDbgPrint(NetAdapterData, 0, "Timed out waiting for TX buffer acknowledgment");
    return STATUS_TIMEOUT;
  }

  if (networkCompMsg->Type != HyperVNetMsgTypeV1SendTxBufferComplete) {
    return STATUS_IO_DEVICE_ERROR;
  }

  netStatus = networkCompMsg->V1.SendTxBufferComplete.Status;
  if (netStatus != HyperVNetMsgStatusSuccess) {
    HvNetDbgPrint(NetAdapterData, 0, "TX buffer configuration failed (0x%X)", netStatus);
    return STATUS_NOT_SUPPORTED;
  }
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_INIT, "TX buffer at 0x%X, GPADL: %u",
    NetAdapterData->TxBuffer, NetAdapterData->TxBufferGpadlId);
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_INIT, "TX buffer section length: 0x%X",
    networkCompMsg->V1.SendTxBufferComplete.SectionLength);

  //
  // Create bitmap for TX section tracking.
  //
  NetAdapterData->TxSectionLength = networkCompMsg->V1.SendTxBufferComplete.SectionLength;
  NetAdapterData->TxSectionCount = NetAdapterData->TxBufferLength / NetAdapterData->TxSectionLength;
  NetAdapterData->TxIndexMapLength = ((NetAdapterData->TxSectionCount * sizeof (ULONG)) / 32) + sizeof (ULONG);

  ntStatus = HvAllocateBuffer(NetAdapterData->TxIndexMapLength, &NetAdapterData->TxIndexMap, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to allocate TX index map (0x%X)", ntStatus);
    return ntStatus;
  }
  HvNetDbgPrint(NetAdapterData, HV_NET_DBG_INIT, "TX buffer map at 0x%X with %u sections",
    NetAdapterData->TxIndexMap, NetAdapterData->TxSectionCount);

  ntStatus = HvAllocateBuffer(
    sizeof (NetAdapterData->TxPackets[0]) * NetAdapterData->TxSectionCount,
    (PVOID *) &NetAdapterData->TxPackets, 
    NULL
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, HV_NET_DBG_ALL,
      "Failed to allocate TX packet array (0x%X)", ntStatus);
    return ntStatus;
  }

  RtlZeroMemory(NetAdapterData->TxIndexMap, NetAdapterData->TxIndexMapLength);
  RtlZeroMemory(NetAdapterData->TxPackets, sizeof (NetAdapterData->TxPackets[0]) * NetAdapterData->TxSectionCount);

  return STATUS_SUCCESS;
}

NTSTATUS
HvpNetSetupAdapter(
  IN OUT PHV_NET_ADAPTER_DATA      NetAdapterData
  )
{
  NTSTATUS          ntStatus;

  HvNetDbgPrint(NetAdapterData, 0, "got here 1");

  //
  // Setup with protocol version.
  //
  ntStatus = HvpNetNegotiateVersion(NetAdapterData, HyperVNetProtocolVersion1);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }
  NetAdapterData->ProtocolVersion = HyperVNetProtocolVersion1;

  ntStatus = HpvNetSendNDISVersion(NetAdapterData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Configure transmit and receive buffers.
  //
  ntStatus = HvpNetSetupBuffers(NetAdapterData);
  if (!NT_SUCCESS(ntStatus)) {
    HvNetDbgPrint(NetAdapterData, 0, "Failed to configure buffers (0x%X)", ntStatus);
    return ntStatus;
  }

  return STATUS_SUCCESS;
}
