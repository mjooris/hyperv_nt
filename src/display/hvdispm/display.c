//
// hvdispm_priv.c
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispm.h"

VOID
HvpDispmChannelCallback(
  IN HV_HANDLE        ChannelHandle,
  IN PHV_DISPLAY_DATA DispData
  )
{
  VMBUS_PACKET_HEADER pktHeader;
  ULONG               pktHeaderLength;
  PHV_DISP_MSG        message;
  ULONG               messageLength;
  NTSTATUS            ntStatus;

  message = DispData->PacketBuffer;

  //
  // Handle pending packets.
  //
  while (TRUE) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);
    messageLength = DispData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      ChannelHandle,
      &pktHeader,
      &pktHeaderLength,
      message,
      &messageLength
    );
    if (ntStatus == STATUS_NOT_FOUND) {
      break;
    } else if (!NT_SUCCESS(ntStatus)) {
      break;
    }

    //
    // Validate new message.
    //
    if (message->Header.Pipe.Type != HvDispPipeMsgTypeData) {
      HvDebugPrint(0, "Invalid pipe message type %u received", message->Header.Pipe.Type);
      continue;
    }
    if (message->Header.Pipe.Length < message->Header.Length) {
      HvDebugPrint(0, "Invalid pipe message length 0x%X received", message->Header.Pipe.Length);
      continue;
    }

    HvDebugPrint(1, "Received new message type: %u, length: 0x%X", message->Header.Type, message->Header.Length);
    switch (message->Header.Type) {
      case HvDispMsgTypeVersionResponse:
        HvDebugPrint(1, "Host version: %u.%u, outputs: %u, accepted: %u",
          GET_VMBUS_VERSION_MAJOR(message->VersionResponse.Version),
          GET_VMBUS_VERSION_MINOR(message->VersionResponse.Version),
          message->VersionResponse.MaxDisplayOutputs, message->VersionResponse.Accepted);

        DispData->VersionAccepted = message->VersionResponse.Accepted != 0;
        HvSetEvent(&DispData->VersionEvent);
        break;

      case HvDispMsgTypeSetVramLocationResponse:
        DispData->VramAccepted = (
          (message->SetVramLocationResponse.Context.LowPart == DispData->FramebufferAddress.LowPart) &&
          (message->SetVramLocationResponse.Context.HighPart == DispData->FramebufferAddress.HighPart)
        );
        HvSetEvent(&DispData->VramEvent);
        break;

      case HvDispMsgTypeSetResolutionResponse:
        break;

      case HvDispMsgTypeFeatureChange:
        HvDebugPrint(1, "Feature change (data: %u curPos: %u curShp: %u res: %u)",
          message->FeatureChange.ScreenUpdateRequested, message->FeatureChange.CursorPositionRequested,
          message->FeatureChange.CursorShapeRequested, message->FeatureChange.ScreenResolutionRequested);

        if (DispData->DisplayReady) {
          if (message->FeatureChange.ScreenUpdateRequested) {
           // hvpdispscre
          }
          if (message->FeatureChange.CursorPositionRequested) {
            HvpDispmSetCursorPosition(DispData, &DispData->LastPointerPos, DispData->LastPointerVisible);
          }
          if (message->FeatureChange.CursorShapeRequested) {
            HvpDispmSetCursorShape(DispData, NULL);
          }
          if (message->FeatureChange.ScreenResolutionRequested) {
            HvpDispmSetScreenResolution(DispData, DispData->CurrentMode);
          }
        }
        break;

      default:
        HvDebugPrint(0, "Invalid message type %u received", message->Header.Type);
        break;
    }
  }
}

VOID
HvpDispmRefreshTimerCallback(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HvpDispmUpdateImageData(HvDispData);
  HvSetTimer(&HvDispData->RefreshTimer, HV_DISPLAY_REFRESH_MS);
}

BOOLEAN
HvpDispmSendVersion(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HV_DISP_MSG_VERSION_REQUEST versionMsg;
  VMBUS_VERSION               vmbusVersion;
  NTSTATUS                    ntStatus;

  //
  // Get the current VMBus version.
  //
  ntStatus = HvVmbusGetVersion(HvDispData->VmbusDeviceObject, &vmbusVersion);
  if (!NT_SUCCESS(ntStatus)) {
    return FALSE;
  }
  HvDebugPrint(1, "VMBus version: %u.%u", 
    GET_VMBUS_VERSION_MAJOR(vmbusVersion), GET_VMBUS_VERSION_MINOR(vmbusVersion));

  //
  // Create version request message.
  //
  versionMsg.Header.Type   = HvDispMsgTypeVersionRequest;
  versionMsg.Header.Length = sizeof (versionMsg) - sizeof (versionMsg.Header.Pipe);

  if (vmbusVersion >= VMBUS_VERSION_WIN10_V5) {
    versionMsg.Version = HV_DISP_VERSION_V3_5;
  } else if (vmbusVersion >= VMBUS_VERSION_WIN8_WS2012) {
    versionMsg.Version = HV_DISP_VERSION_V3_2; // TODO: Need to verify the versions.
  } else {
    versionMsg.Version = HV_DISP_VERSION_V3_0;

    //
    // Limit resolutions to only 16-bit.
    //
    for (ULONG i = 0; i < gHvDisplayModeCount; i++) {
      if (gHvDisplayModes[i].BitsPerPixel != 16) {
        gHvDisplayModeCount = (i + 1);
        break;
      }
    }
  }

  versionMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  versionMsg.Header.Pipe.Length = versionMsg.Header.Length;

  HvDebugPrint(1, "Sending display version: %u.%u", 
    GET_HV_DISP_VERSION_MAJOR(versionMsg.Version), GET_HV_DISP_VERSION_MINOR(versionMsg.Version));

  //
  // Send version to Hyper-V.
  //
  HvResetEvent(&HvDispData->VersionEvent);
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &versionMsg,
    sizeof (versionMsg),
    TRUE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to send display version (0x%X)", ntStatus);
    return FALSE;
  }

  //
  // Wait for response.
  //
  if (!HvWaitEvent(&HvDispData->VersionEvent, HV_DISPLAY_TIMEOUT)) {
    HvDebugPrint(0, "Timed out waiting for version response");
    return FALSE;
  }

  HvDebugPrint(1, "Send display version result: %u", HvDispData->VersionAccepted);
  return HvDispData->VersionAccepted;
}

BOOLEAN
HvpDispmSetGraphicsMemory(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HV_DISP_MSG_SET_VRAM_LOCATION vramMsg;
  NTSTATUS                      ntStatus;

  //
  // Create VRAM location message.
  //
  vramMsg.Header.Type        = HvDispMsgTypeSetVramLocation;
  vramMsg.Header.Length      = sizeof (vramMsg) - sizeof (vramMsg.Header.Pipe);
  vramMsg.Context.LowPart    = HvDispData->FramebufferAddress.LowPart;
  vramMsg.Context.HighPart   = HvDispData->FramebufferAddress.HighPart;
  vramMsg.VramGpa.LowPart    = HvDispData->FramebufferAddress.LowPart;
  vramMsg.VramGpa.HighPart   = 0;
  vramMsg.IsVramGpaSpecified = 1;

  vramMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  vramMsg.Header.Pipe.Length = vramMsg.Header.Length;

  HvDebugPrint(1, "Sending VRAM location: 0x%08X", vramMsg.VramGpa.LowPart);

  //
  // Send VRAM location to Hyper-V.
  //
  HvResetEvent(&HvDispData->VramEvent);
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &vramMsg,
    sizeof (vramMsg),
    TRUE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to send VRAM location (0x%X)", ntStatus);
    return FALSE;
  }

  //
  // Wait for response.
  //
  if (!HvWaitEvent(&HvDispData->VramEvent, HV_DISPLAY_TIMEOUT)) {
    HvDebugPrint(0, "Timed out waiting for VRAM response");
    return FALSE;
  }

  HvDebugPrint(1, "Send VRAM location result: %u", HvDispData->VramAccepted);
  return HvDispData->VramAccepted;
}

BOOLEAN
HvpDispmSetScreenResolution(
  IN PHV_DISPLAY_DATA HvDispData,
  IN ULONG            Index
  )
{
  HV_DISP_MSG_SET_RESOLUTION  resMsg;
  NTSTATUS                    ntStatus;

  //
  // Create screen resolution message.
  //
  resMsg.Header.Type      = HvDispMsgTypeSetResolution;
  resMsg.Header.Length    = sizeof (resMsg) - sizeof (resMsg.Header.Pipe);
  resMsg.Context.LowPart  = 0;
  resMsg.Context.HighPart = 0;
  resMsg.NumOutputs       = 1;

  resMsg.Resolution.Active       = 1;
  resMsg.Resolution.MemoryOffset = 0;
  resMsg.Resolution.BitsPerPixel = gHvDisplayModes[Index].BitsPerPixel;
  resMsg.Resolution.Width        = gHvDisplayModes[Index].Width;
  resMsg.Resolution.Height       = gHvDisplayModes[Index].Height;
  resMsg.Resolution.Pitch        = gHvDisplayModes[Index].Width * (gHvDisplayModes[Index].BitsPerPixel / HV_DISP_BITS_PER_BYTE);

  resMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  resMsg.Header.Pipe.Length = resMsg.Header.Length;

  HvDebugPrint(1, "Set resolution to %ux%ux%u",
    resMsg.Resolution.Width, resMsg.Resolution.Height, resMsg.Resolution.BitsPerPixel);

  //
  // Send screen resolution to Hyper-V.
  //
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &resMsg,
    sizeof (resMsg),
    TRUE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to set screen resolution (0x%X)", ntStatus);
    return FALSE;
  }

  return TRUE;
}

BOOLEAN
HvpDispmSetCursorPosition(
  IN PHV_DISPLAY_DATA         HvDispData,
  IN PVIDEO_POINTER_POSITION  PointerPosition,
  IN BOOLEAN                  ShowPointer
  )
{
  HV_DISP_MSG_SET_CURSOR_POSITION posMsg;
  NTSTATUS                        ntStatus;

  //
  // Create new cursor position message.
  //
  posMsg.Header.Type   = HvDispMsgTypeSetCursorPosition;
  posMsg.Header.Length = sizeof (posMsg) - sizeof (posMsg.Header.Pipe);
  posMsg.Visible       = ShowPointer ? 1 : 0;
  posMsg.OutputIndex   = 0;
  posMsg.X             = PointerPosition->Column;
  posMsg.Y             = PointerPosition->Row;

  posMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  posMsg.Header.Pipe.Length = posMsg.Header.Length;

  //
  // Send cursor position message to Hyper-V.
  //
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &posMsg,
    sizeof (posMsg),
    FALSE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(1, "Failed to send cursor position (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}

BOOLEAN
HvpDispmSetCursorShape(
  IN PHV_DISPLAY_DATA           HvDispData,
  IN PVIDEO_POINTER_ATTRIBUTES  PointerAttributes
  )
{
  PHV_DISP_MSG_SET_CURSOR_SHAPE shapeMsg;
  ULONG                         cursorLength;
  NTSTATUS                      ntStatus;

  shapeMsg = HvDispData->SetCursorShapeMsg;

  //
  // Send new cursor shape if attributes were provided.
  //
  if (PointerAttributes != NULL) {
    //
    // Ensure cursor is within bounds.
    //
    if ((PointerAttributes->Width > HV_DISP_CURSOR_MAX_WIDTH) || (PointerAttributes->Height > HV_DISP_CURSOR_MAX_HEIGHT)) {
      return FALSE;
    }

    //
    // Set data format in message.
    //
    // Color cursors will be 32-bit ARGB.
    // Monochrome cursors will be two 1-bit masks stacked, so double height to account for this.
    //
    cursorLength = PointerAttributes->WidthInBytes * PointerAttributes->Height;
    if (PointerAttributes->Flags & VIDEO_MODE_COLOR_POINTER) {
      shapeMsg->Format = HV_CURSOR_FORMAT_ARGB;
    } else if (PointerAttributes->Flags & VIDEO_MODE_MONO_POINTER) {
      shapeMsg->Format = HV_CURSOR_FORMAT_MONOCHROME;
      cursorLength    *= 2;
    } else {
      return FALSE;
    }

    if (cursorLength > HV_DISP_CURSOR_BUF_MAX_LENGTH) {
      return FALSE;
    }

    //
    // Create new cursor shape message.
    //
    shapeMsg->Header.Type   = HvDispMsgTypeSetCursorShape;
    shapeMsg->Header.Length = sizeof (*shapeMsg) - sizeof (shapeMsg->Header.Pipe) + cursorLength;
    shapeMsg->PartIndex     = -1;
    shapeMsg->Width         = PointerAttributes->Width;
    shapeMsg->Height        = PointerAttributes->Height;
    shapeMsg->HotX          = (PointerAttributes->Enable >> 16) & 0xFF;
    shapeMsg->HotY          = (PointerAttributes->Enable >> 24) & 0xFF;

    //
    // Copy the cursor data.
    //
    VideoPortMoveMemory(shapeMsg->Data, PointerAttributes->Pixels, cursorLength);

    shapeMsg->Header.Pipe.Type   = HvDispPipeMsgTypeData;
    shapeMsg->Header.Pipe.Length = shapeMsg->Header.Length;
  }

  //
  // Send cursor shape message to Hyper-V.
  //
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    shapeMsg,
    shapeMsg->Header.Pipe.Length + sizeof (shapeMsg->Header.Pipe),
    FALSE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(1, "Failed to send cursor shape (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}

BOOLEAN
HvpDispmUpdateImageData(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HV_DISP_MSG_UPDATE_SCREEN_IMAGE screenMsg;
  NTSTATUS                        ntStatus;

  //
  // Create screen update message.
  //
  screenMsg.Header.Type   = HvDispMsgTypeUpdateScreenImage;
  screenMsg.Header.Length = sizeof (screenMsg) - sizeof (screenMsg.Header.Pipe);
  screenMsg.OutputIndex   = 0;
  screenMsg.RectCount     = 1;
  screenMsg.Rects[0].X1   = 0;
  screenMsg.Rects[0].Y1   = 0;
  screenMsg.Rects[0].X2   = gHvDisplayModes[HvDispData->CurrentMode].Width;
  screenMsg.Rects[0].Y2   = gHvDisplayModes[HvDispData->CurrentMode].Height;

  screenMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  screenMsg.Header.Pipe.Length = screenMsg.Header.Length;

  //
  // Send screen update message to Hyper-V.
  //
  ntStatus = HvVmbusChannelWritePacket(
    HvDispData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &screenMsg,
    sizeof (screenMsg),
    FALSE,
    HV_DISPLAY_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(1, "Failed to update image data (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}
