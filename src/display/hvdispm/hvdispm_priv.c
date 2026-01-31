//
// hvdispm_priv.c
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispm.h"

VOID
HvpDispChannelCallback(
  IN HV_HANDLE        ChannelHandle,
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  VMBUS_PACKET_HEADER pktHeader;
  ULONG               pktHeaderLength;
  PHV_DISP_MSG        message;
  ULONG               messageLength;
  NTSTATUS            ntStatus;

  message = HvDispData->PacketBuffer;

  //
  // Handle pending packets.
  //
  while (TRUE) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);
    messageLength = HvDispData->PacketBufferLength;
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
      HvDispDbgPrint(0, "Invalid pipe message type %u received", message->Header.Pipe.Type);
      continue;
    }
    if (message->Header.Pipe.Length < message->Header.Length) {
      HvDispDbgPrint(0, "Invalid pipe message length 0x%X received", message->Header.Pipe.Length);
      continue;
    }

    HvDispDbgPrint(2, "Received new message type: %u, length: 0x%X", message->Header.Type, message->Header.Length);
    switch (message->Header.Type) {
      case HvDispMsgTypeVersionResponse:
        HvDispDbgPrint(1, "Host version: %u.%u, outputs: %u, accepted: %u",
          message->VersionResponse.Version.Major, message->VersionResponse.Version.Minor,
          message->VersionResponse.MaxDisplayOutputs, message->VersionResponse.Accepted);

        HvDispData->VersionAccepted = message->VersionResponse.Accepted != 0;
        HvSetEvent(&HvDispData->VersionEvent);
        break;

      case HvDispMsgTypeSetVramLocationResponse:
        HvDispData->VramAccepted = (
          (message->SetVramLocationResponse.Context.LowPart == HvDispData->FramebufferAddress.LowPart) &&
          (message->SetVramLocationResponse.Context.HighPart == HvDispData->FramebufferAddress.HighPart)
        );
        HvSetEvent(&HvDispData->VramEvent);
        break;

      case HvDispMsgTypeSetResolutionResponse:
        break;

      case HvDispMsgTypeFeatureChange:
        HvDispDbgPrint(1, "Feature change (data: %u curPos: %u curShp: %u res: %u)",
          message->FeatureChange.ScreenUpdateRequested, message->FeatureChange.CursorPositionRequested,
          message->FeatureChange.CursorShapeRequested, message->FeatureChange.ScreenResolutionRequested);

        if (HvDispData->DisplayReady) {
          if (message->FeatureChange.ScreenResolutionRequested) {
            HvpDispSetScreenResolution(HvDispData, 2);
          }
        }
        break;

      default:
        HvDispDbgPrint(0, "Invalid message type %u received", message->Header.Type);
        break;
    }
  }
}

VOID
HvpDispRefreshTimerCallback(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HvpDispUpdateImageData(HvDispData);
  HvSetTimer(&HvDispData->RefreshTimer, HV_DISPLAY_REFRESH_MS);
}

BOOLEAN
HvpDispSendVersion(
  IN PHV_DISPLAY_DATA HvDispData
  )
{
  HV_DISP_MSG_VERSION_REQUEST versionMsg;
  NTSTATUS                    ntStatus;

  VMBUS_VERSION Version = HV_DISP_VERSION_V3_5;

  //
  // Create version request message.
  //
  versionMsg.Header.Type   = HvDispMsgTypeVersionRequest;
  versionMsg.Header.Length = sizeof (versionMsg) - sizeof (versionMsg.Header.Pipe);
  versionMsg.Version       = Version;

  versionMsg.Header.Pipe.Type   = HvDispPipeMsgTypeData;
  versionMsg.Header.Pipe.Length = versionMsg.Header.Length;

  HvDispDbgPrint(1, "Sending version: %u.%u", versionMsg.Version.Major, versionMsg.Version.Minor);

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
    HvDispDbgPrint(0, "Failed to send version (0x%X)", ntStatus);
    return FALSE;
  }

  //
  // Wait for response.
  //
  if (!HvWaitEvent(&HvDispData->VersionEvent, HV_DISPLAY_TIMEOUT)) {
    HvDispDbgPrint(0, "Timed out waiting for version response");
    return FALSE;
  }

  HvDispDbgPrint(2, "Send version result: %u", HvDispData->VersionAccepted);
  return HvDispData->VersionAccepted;
}

BOOLEAN
HvpDispSetGraphicsMemory(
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

  HvDispDbgPrint(1, "Sending VRAM location: 0x%08X", vramMsg.VramGpa.LowPart);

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
    HvDispDbgPrint(0, "Failed to send VRAM location (0x%X)", ntStatus);
    return FALSE;
  }

  //
  // Wait for response.
  //
  if (!HvWaitEvent(&HvDispData->VramEvent, HV_DISPLAY_TIMEOUT)) {
    HvDispDbgPrint(0, "Timed out waiting for VRAM response");
    return FALSE;
  }

  HvDispDbgPrint(2, "Send VRAM location result: %u", HvDispData->VramAccepted);
  return HvDispData->VramAccepted;
}

BOOLEAN
HvpDispSetScreenResolution(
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

  HvDispDbgPrint(1, "Set resolution to %ux%ux%u",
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
    HvDispDbgPrint(0, "Failed to set screen resolution (0x%X)", ntStatus);
    return FALSE;
  }

  return TRUE;
}

BOOLEAN
HvpDispSetCursorPosition(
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
    HvDispDbgPrint(1, "Failed to send cursor position (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}

BOOLEAN
HvpDispSetCursorShape(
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
    HvDispDbgPrint(1, "Failed to send cursor shape (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}

BOOLEAN
HvpDispUpdateImageData(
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
    HvDispDbgPrint(1, "Failed to update image data (0x%X)", ntStatus);
  }
  return NT_SUCCESS(ntStatus);
}

VOID
HvpDispFillModeInformation(
  IN PVIDEO_MODE_INFORMATION  ModeInfo,
  IN PHV_DISPLAY_MODE         DisplayMode,
  IN ULONG                    Index
  )
{
  //
  // Fill out the mode information.
  //

  // Basic mode info.

  ModeInfo->Length          = sizeof (*ModeInfo);
  ModeInfo->ModeIndex       = Index;
  ModeInfo->VisScreenWidth  = DisplayMode->Width;
  ModeInfo->VisScreenHeight = DisplayMode->Height;

  ModeInfo->ScreenStride =  DisplayMode->Width * 4;

  ModeInfo->NumberOfPlanes  = 1;
  ModeInfo->BitsPerPlane    = DisplayMode->BitsPerPixel;
  // Lock to 60hz, refresh rate is irrelevant.
  ModeInfo->Frequency       = 60;

  ModeInfo->XMillimeter     = 320;
  ModeInfo->YMillimeter     = ModeInfo->XMillimeter * DisplayMode->Height / DisplayMode->Width;

  ModeInfo->NumberRedBits   = 8;
  ModeInfo->NumberGreenBits = 8;
  ModeInfo->NumberBlueBits  = 8;

  ModeInfo->RedMask         = 0x00FF0000;
  ModeInfo->GreenMask       = 0x0000FF00;
  ModeInfo->BlueMask        = 0x000000FF;

  ModeInfo->AttributeFlags  = VIDEO_MODE_GRAPHICS | VIDEO_MODE_COLOR;
  if (DisplayMode->BitsPerPixel <= 8) {
    ModeInfo->AttributeFlags |= VIDEO_MODE_PALETTE_DRIVEN | VIDEO_MODE_MANAGED_PALETTE;
  }

  ModeInfo->VideoMemoryBitmapWidth       = 0;
  ModeInfo->VideoMemoryBitmapHeight      = 0;
  ModeInfo->DriverSpecificAttributeFlags = 0;
}
