//
// hvdispm.c
// Hyper-V display miniport driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvdispm.h"

#if DBG
ULONG gDisplayDebugLevel = 0;
#endif

static HV_GUID mVmbusDisplayId = VMBUS_ID_DISPLAY;

VP_STATUS
HvDispMHwFindAdapter(
  IN PVOID                    HwDeviceExtension,
  IN PVOID                    HwContext,
  IN PWSTR                    ArgumentString,
  IN PVIDEO_PORT_CONFIG_INFO  ConfigInfo,
  IN PUCHAR                   Again
  )
{
  PHV_DISPLAY_DATA    hvDispData;

  ULONG               channelId;
  VIDEO_ACCESS_RANGE  pciAccessRange;
  USHORT              pciVendorId;
  USHORT              pciDeviceId;
  ULONG               pciSlot;
  NTSTATUS            ntStatus;
  VP_STATUS           vpStatus;

  hvDispData = (PHV_DISPLAY_DATA) HwDeviceExtension;

  HvDebugPrint(2, "Start");

  //
  // Get the VMBus device object.
  //
  ntStatus = HvVmbusGetDeviceObject(&hvDispData->VmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to get the VMBus device (0x%X)", ntStatus);
    return ERROR_DEV_NOT_EXIST;
  }

  //
  // Locate the Hyper-V display device.
  //
  channelId = 0;
  ntStatus = HvVmbusGetNextChannel(
    hvDispData->VmbusDeviceObject,
    &mVmbusDisplayId,
    &channelId,
    &hvDispData->ChannelHandle
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to get the Hyper-V display device (0x%X)", ntStatus);
    return ERROR_DEV_NOT_EXIST;
  }

  //
  // Get the PCI device ranges.
  // This driver only uses the framebuffer memory range.
  //
  pciVendorId = HV_DISP_PCI_VENDOR_ID;
  pciDeviceId = HV_DISP_PCI_DEVICE_ID;
  pciSlot     = 0;

  VideoPortZeroMemory(&pciAccessRange, sizeof (pciAccessRange));
  vpStatus = VideoPortGetAccessRanges(
    HwDeviceExtension,
    0,
    NULL,
    1,
    &pciAccessRange,
    &pciVendorId,
    &pciDeviceId,
    &pciSlot
  );
  if (vpStatus != NO_ERROR) {
    HvDebugPrint(0, "Failed to get PCI device range (0x%X)", vpStatus);
    return vpStatus;
  }

  HvDebugPrint(1, "Got PCI device 0x%04X:%04X in slot %u, FB: 0x%08X-0x%08X",
    pciVendorId, pciDeviceId, pciSlot, pciAccessRange.RangeStart.LowPart,
    pciAccessRange.RangeStart.LowPart + pciAccessRange.RangeLength - 1);

  //
  // Ensure range is not taken.
  //
  vpStatus = VideoPortVerifyAccessRanges(HwDeviceExtension, 1, &pciAccessRange);
  if (vpStatus != NO_ERROR) {
    HvDebugPrint(0, "Failed to verify PCI device range (0x%X)", vpStatus);
    return vpStatus;
  }

  hvDispData->FramebufferAddress.LowPart  = pciAccessRange.RangeStart.LowPart;
  hvDispData->FramebufferAddress.HighPart = pciAccessRange.RangeStart.HighPart;
  hvDispData->FramebufferLength           = pciAccessRange.RangeLength;
  hvDispData->SlotNumber                  = pciSlot;

  //
  // Populate configuration info.
  //
  // No emulator support.
  ConfigInfo->NumEmulatorAccessEntries               = 0;
  ConfigInfo->EmulatorAccessEntries                  = NULL;
  ConfigInfo->EmulatorAccessEntriesContext           = 0;
  ConfigInfo->VdmPhysicalVideoMemoryAddress.LowPart  = 0;
  ConfigInfo->VdmPhysicalVideoMemoryAddress.HighPart = 0;
  ConfigInfo->VdmPhysicalVideoMemoryLength           = 0;
  ConfigInfo->HardwareStateSize                      = 0;

  //
  // Map the framebuffer.
  //
  hvDispData->FramebufferPtr = VideoPortGetDeviceBase(
    HwDeviceExtension,
    pciAccessRange.RangeStart,
    pciAccessRange.RangeLength,
    pciAccessRange.RangeInIoSpace
  );
  if (hvDispData->FramebufferPtr == NULL) {
    HvDebugPrint(0, "Failed to map framebuffer");
    return ERROR_DEV_NOT_EXIST;
  }

  //
  // Record hardware info in the registry.
  //
  VideoPortSetRegistryParameters(
    HwDeviceExtension,
    L"HardwareInformation.AdapterString",
    HV_DISPLAY_ADAPTER_NAME,
    sizeof (HV_DISPLAY_ADAPTER_NAME)
  );
  VideoPortSetRegistryParameters(
    HwDeviceExtension,
    L"HardwareInformation.ChipType",
    HV_DISPLAY_CHIP_TYPE,
    sizeof (HV_DISPLAY_CHIP_TYPE)
  );
  VideoPortSetRegistryParameters(
    HwDeviceExtension,
    L"HardwareInformation.DacType",
    HV_DISPLAY_DAC_TYPE,
    sizeof (HV_DISPLAY_DAC_TYPE)
  );
  VideoPortSetRegistryParameters(
    HwDeviceExtension,
    L"HardwareInformation.MemorySize",
    &hvDispData->FramebufferLength,
    sizeof (hvDispData->FramebufferLength)
  );

  //
  // Ready for initialization, set flag so this function doesn't
  //   get invoked again as there can only be one display adapter.
  //
  HvDebugPrint(2, "Done");
  *Again = 0;
  return NO_ERROR;
}

BOOLEAN
HvDispMHwInitialize(
  IN PVOID HwDeviceExtension
  )
{
  PHV_DISPLAY_DATA    hvDispData;
  ULONG               setCursorShapeMsgLength;
  NTSTATUS            ntStatus;

  HvDebugPrint(1, "Initializating Hyper-V display device");
  hvDispData = (PHV_DISPLAY_DATA) HwDeviceExtension;

  hvDispData->DisplayReady = FALSE;

  //
  // Allocate the packet buffer.
  //
  hvDispData->PacketBufferLength = HV_DISPLAY_BUFFER_SIZE;
  ntStatus = HvAllocateBuffer(hvDispData->PacketBufferLength, &hvDispData->PacketBuffer, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to allocate packet buffer (0x%X)", ntStatus);
    return FALSE;
  }

  setCursorShapeMsgLength = sizeof (*(hvDispData->SetCursorShapeMsg)) + HV_DISP_CURSOR_BUF_MAX_LENGTH;
  ntStatus = HvAllocateBuffer(setCursorShapeMsgLength, &hvDispData->SetCursorShapeMsg, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to allocate cursor shape message (0x%X)", ntStatus);
    return FALSE;
  }

  HvInitializeEvent(&hvDispData->VersionEvent);
  HvInitializeEvent(&hvDispData->VramEvent);

  HvInitializeTimer(&hvDispData->RefreshTimer, HvpDispMRefreshTimerCallback, hvDispData);

  //
  // Open the VMBus channel.
  //
  ntStatus = HvVmbusChannelOpen(
    hvDispData->ChannelHandle,
    HV_DISPLAY_RING_SIZE,
    HV_DISPLAY_RING_SIZE,
    (PHVCHANNEL_CALLBACK) HvpDispMChannelCallback,
    hvDispData
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "Failed to open VMBus channel (0x%X)", ntStatus);
    return FALSE;
  }

  //
  // Send version and VRAM location to Hyper-V.
  //
  if (!HvpDispMSendVersion(hvDispData)) {
    HvDebugPrint(0, "Failed to send version");
    return FALSE;
  }

  if (!HvpDispMSetGraphicsMemory(hvDispData)) {
    HvDebugPrint(0, "Failed to send VRAM location");
    return FALSE;
  }

  hvDispData->DisplayReady = TRUE;
  hvDispData->CurrentMode = 0;

  HvSetTimer(&hvDispData->RefreshTimer, HV_DISPLAY_REFRESH_MS);

  HvDebugPrint(1, "Initialized Hyper-V display device");
  return TRUE;
}

BOOLEAN
HvDispMHwStartIO(
  IN PVOID                  HwDeviceExtension,
  IN PVIDEO_REQUEST_PACKET  RequestPacket
  )
{
  PHV_DISPLAY_DATA              hvDispData;
  ULONG                         length;
  PVIDEO_NUM_MODES              numModes;
  PVIDEO_MODE_INFORMATION       modeInfo;
  PVIDEO_MODE                   videoMode;
  PVIDEO_POINTER_ATTRIBUTES     pointerAttr;
  PVIDEO_POINTER_POSITION       pointerPos;
  PVIDEO_POINTER_CAPABILITIES   pointerCaps;
  PVIDEO_MEMORY                 videoMem;
  PVIDEO_MEMORY_INFORMATION     memInfo;
  ULONG                         inIoSpace;
  VP_STATUS                     vpStatus;

  hvDispData = (PHV_DISPLAY_DATA) HwDeviceExtension;

  //
  // Handle I/O control function.
  //
  vpStatus = NO_ERROR;
  switch (RequestPacket->IoControlCode) {
    case IOCTL_VIDEO_QUERY_AVAIL_MODES:
      //
      // Query the supported display modes.
      //
      length = gHvDisplayModeCount * sizeof (*modeInfo);
      if (RequestPacket->OutputBufferLength < length) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        HvDebugPrint(1, "Query available modes: %u, buffer length: 0x%X", gHvDisplayModeCount, length);
        RequestPacket->StatusBlock->Information = length;

        modeInfo = (PVIDEO_MODE_INFORMATION) RequestPacket->OutputBuffer;
        for (ULONG i = 0; i < gHvDisplayModeCount; i++) {
          HvpDispMFillModeInformation(&modeInfo[i], &gHvDisplayModes[i], i);
        }
      }
      break;

    case IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES:
      //
      // Query the number of supported display modes.
      //
      if (RequestPacket->OutputBufferLength < sizeof (*numModes)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        HvDebugPrint(1, "Query available modes count: %u", gHvDisplayModeCount);
        RequestPacket->StatusBlock->Information = sizeof (*numModes);

        numModes = (PVIDEO_NUM_MODES) RequestPacket->OutputBuffer;
        numModes->ModeInformationLength = sizeof (VIDEO_MODE_INFORMATION);
        numModes->NumModes              = gHvDisplayModeCount;
      }
      break;

    case IOCTL_VIDEO_QUERY_CURRENT_MODE:
      //
      // Query the current display mode.
      //
      if (RequestPacket->OutputBufferLength < sizeof (*modeInfo)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        HvDebugPrint(1, "Query current mode: %u", hvDispData->CurrentMode);
        RequestPacket->StatusBlock->Information = sizeof (*modeInfo);

        modeInfo = (PVIDEO_MODE_INFORMATION) RequestPacket->OutputBuffer;
        HvpDispMFillModeInformation(modeInfo, &gHvDisplayModes[hvDispData->CurrentMode], hvDispData->CurrentMode);
      }
      break;

    case IOCTL_VIDEO_SET_CURRENT_MODE:
      //
      // Set new display mode.
      //
      if (RequestPacket->InputBufferLength < sizeof (*videoMode)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        videoMode = (PVIDEO_MODE) RequestPacket->InputBuffer;

        HvDebugPrint(1, "Set new mode: %u, current mode: %u", videoMode->RequestedMode, hvDispData->CurrentMode);
        if (videoMode->RequestedMode >= gHvDisplayModeCount) {
          vpStatus = ERROR_INVALID_PARAMETER;
        } else {
          hvDispData->CurrentMode = videoMode->RequestedMode;
          HvpDispMSetScreenResolution(hvDispData, hvDispData->CurrentMode);
        }
      }
      break;

    case IOCTL_VIDEO_RESET_DEVICE:
      HvDebugPrint(1, "Reset device");
      break;

    case IOCTL_VIDEO_ENABLE_POINTER:
      //
      // Enable hardware mouse cursor.
      //
      HvDebugPrint(1, "Enable pointer");
      hvDispData->LastPointerVisible = TRUE;
      vpStatus = HvpDispMSetCursorPosition(hvDispData, &hvDispData->LastPointerPos, TRUE) ?
        NO_ERROR : ERROR_INVALID_PARAMETER;
      break;

    case IOCTL_VIDEO_DISABLE_POINTER:
      //
      // Disable hardware mouse cursor.
      //
      HvDebugPrint(1, "Disable pointer");
      hvDispData->LastPointerVisible = FALSE;
      vpStatus = HvpDispMSetCursorPosition(hvDispData, &hvDispData->LastPointerPos, FALSE) ?
        NO_ERROR : ERROR_INVALID_PARAMETER;
      break;

    case IOCTL_VIDEO_SET_POINTER_ATTR:
      //
      // Set hardware mouse cursor attributes.
      //
      if (RequestPacket->InputBufferLength < sizeof (*pointerAttr)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        pointerAttr = (PVIDEO_POINTER_ATTRIBUTES) RequestPacket->InputBuffer;
        HvDebugPrint(2, "Set pointer attributes (f: 0x%X, w: %u, h: %u, s: 0x%X, e: 0x%X, c: %u, r: %u)",
          pointerAttr->Flags, pointerAttr->Width, pointerAttr->Height, pointerAttr->WidthInBytes,
          pointerAttr->Enable, pointerAttr->Column, pointerAttr->Row);

        vpStatus = HvpDispMSetCursorShape(hvDispData, pointerAttr) ? NO_ERROR : ERROR_INVALID_PARAMETER;
        if (vpStatus == NO_ERROR) {
          hvDispData->LastPointerPos.Column = pointerAttr->Column;
          hvDispData->LastPointerPos.Row    = pointerAttr->Row;
          hvDispData->LastPointerVisible    = pointerAttr->Enable != 0;
          vpStatus = HvpDispMSetCursorPosition(hvDispData, &hvDispData->LastPointerPos, pointerAttr->Enable != 0) ?
            NO_ERROR : ERROR_INVALID_PARAMETER;
        }
      }
      break;

    case IOCTL_VIDEO_SET_POINTER_POSITION:
      //
      // Set hardware mouse cursor position.
      //
      if (RequestPacket->InputBufferLength < sizeof (*pointerPos)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        pointerPos = (PVIDEO_POINTER_POSITION) RequestPacket->InputBuffer;
        HvDebugPrint(2, "Set pointer position (%u, %u)", pointerPos->Column, pointerPos->Row);

        hvDispData->LastPointerPos.Column = pointerPos->Column;
        hvDispData->LastPointerPos.Row    = pointerPos->Row;
        hvDispData->LastPointerVisible    = TRUE;

        vpStatus = HvpDispMSetCursorPosition(hvDispData, &hvDispData->LastPointerPos, TRUE) ?
          NO_ERROR : ERROR_INVALID_PARAMETER;
      }
      break;

    case IOCTL_VIDEO_QUERY_POINTER_POSITION:
      //
      // Query hardware mouse cursor position.
      //
      if (RequestPacket->OutputBufferLength < sizeof (*pointerPos)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        RequestPacket->StatusBlock->Information = sizeof (*pointerPos);

        pointerPos = (PVIDEO_POINTER_POSITION) RequestPacket->OutputBuffer;
        pointerPos->Column = hvDispData->LastPointerPos.Column;
        pointerPos->Row    = hvDispData->LastPointerPos.Row;
        HvDebugPrint(1, "Query pointer position (%u, %u)", pointerPos->Column, pointerPos->Row);
      }
      break;

    case IOCTL_VIDEO_QUERY_POINTER_CAPABILITIES:
      //
      // Query hardware mouse cursor capabilities.
      //
      if (RequestPacket->OutputBufferLength < sizeof (*pointerCaps)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        RequestPacket->StatusBlock->Information = sizeof (*pointerCaps);

        pointerCaps = (PVIDEO_POINTER_CAPABILITIES) RequestPacket->OutputBuffer;
        pointerCaps->Flags            = VIDEO_MODE_ASYNC_POINTER | VIDEO_MODE_MONO_POINTER | VIDEO_MODE_COLOR_POINTER;
        pointerCaps->MaxWidth         = HV_DISP_CURSOR_MAX_WIDTH;
        pointerCaps->MaxHeight        = HV_DISP_CURSOR_MAX_HEIGHT;
        pointerCaps->HWPtrBitmapStart = 0;
        pointerCaps->HWPtrBitmapEnd   = 0;
        HvDebugPrint(1, "Query pointer capabilities (flags: 0x%X, max width: %u, max height: %u)",
          pointerCaps->Flags, pointerCaps->MaxWidth, pointerCaps->MaxHeight);
      }
      break;

    case IOCTL_VIDEO_MAP_VIDEO_MEMORY:
      //
      // Map the framebuffer memory into virtual space.
      //
      if ((RequestPacket->InputBufferLength < sizeof (*videoMem)) ||
        (RequestPacket->OutputBufferLength < sizeof (*memInfo))) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        HvDebugPrint(1, "Map video memory");
        RequestPacket->StatusBlock->Information = sizeof (*memInfo);

        videoMem  = (PVIDEO_MEMORY) RequestPacket->InputBuffer;
        memInfo   = (PVIDEO_MEMORY_INFORMATION) RequestPacket->OutputBuffer;
        inIoSpace = 0;

        memInfo->VideoRamBase   = videoMem->RequestedVirtualAddress;
        memInfo->VideoRamLength = hvDispData->FramebufferLength;

        vpStatus = VideoPortMapMemory(
          HwDeviceExtension,
          hvDispData->FramebufferAddress,
          &memInfo->VideoRamLength,
          &inIoSpace,
          &memInfo->VideoRamBase
        );
        HvDebugPrint(1, "Mapped 0x%08X-0x%08X, status: 0x%X", (ULONG) memInfo->VideoRamBase,
          (ULONG) (memInfo->VideoRamBase) + memInfo->VideoRamLength - 1, vpStatus);

        memInfo->FrameBufferBase   = memInfo->VideoRamBase;
        memInfo->FrameBufferLength = memInfo->VideoRamLength;
      }
      break;

    case IOCTL_VIDEO_UNMAP_VIDEO_MEMORY:
      //
      // Unmap previously mapped framebuffer memory.
      //
      HvDebugPrint(1, "Unmap video memory");
      if (RequestPacket->InputBufferLength < sizeof (*videoMem)) {
        vpStatus = ERROR_INSUFFICIENT_BUFFER;
      } else {
        videoMem = (PVIDEO_MEMORY) RequestPacket->InputBuffer;
        vpStatus = VideoPortUnmapMemory(HwDeviceExtension, videoMem->RequestedVirtualAddress, 0);
        HvDebugPrint(1, "Unmapped: 0x%08X, status: 0x%X", videoMem->RequestedVirtualAddress, vpStatus);
      }
      break;

    default:
      HvDebugPrint(1, "I/O code unsupported: 0x%X", RequestPacket->IoControlCode);
      RequestPacket->StatusBlock->Information = 0;
      vpStatus = ERROR_INVALID_FUNCTION;
      break;
  }

  if (vpStatus != NO_ERROR) {
    HvDebugPrint(1, "I/O code: 0x%X failed (0x%X)", RequestPacket->IoControlCode, vpStatus);
  }
  RequestPacket->StatusBlock->Status = vpStatus;
  return TRUE;
}

BOOLEAN
HvDispMHwResetHw(
  IN PVOID HwDeviceExtension,
  IN ULONG Columns,
  IN ULONG Rows
  )
{
  return FALSE;
}

ULONG
DriverEntry(
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath
  )
{
  VIDEO_HW_INITIALIZATION_DATA  hwInitData;
  ULONG                         initStatus;
  NTSTATUS                      ntStatus;

#if DBG
  //
  // Get the debug level.
  //
  gDisplayDebugLevel = HvGetDebugLevel(RegistryPath, NULL);
#endif

  //
  // Ensure the driver is running on Hyper-V.
  //
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    HvDebugPrint(0, "System is not Hyper-V (0x%X)", ntStatus);
    return ERROR_INVALID_PARAMETER;
  }

  HvDebugPrint(0, "Starting display driver");

  //
  // Create the initialization data.
  //
  VideoPortZeroMemory(&hwInitData, sizeof (hwInitData));
  hwInitData.HwInitDataSize = sizeof (hwInitData);

  hwInitData.HwFindAdapter  = HvDispMHwFindAdapter;
  hwInitData.HwInitialize   = HvDispMHwInitialize;
  hwInitData.HwInterrupt    = NULL;
  hwInitData.HwStartIO      = HvDispMHwStartIO;
  hwInitData.HwResetHw      = HvDispMHwResetHw;
  hwInitData.HwTimer        = NULL;

  hwInitData.AdapterInterfaceType  = PCIBus;
  hwInitData.StartingDeviceNumber  = 0;
  hwInitData.HwDeviceExtensionSize = sizeof (HV_DISPLAY_DATA);

  initStatus = VideoPortInitialize(DriverObject, RegistryPath, &hwInitData, NULL);
  if (initStatus != NO_ERROR) {
    HvDebugPrint(0, "Video miniport initialization failed (0x%X)", initStatus);
    return initStatus;
  }

  return NO_ERROR;
}
