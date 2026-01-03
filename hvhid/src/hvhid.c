//
// hvhid.c
// Hyper-V HID mouse driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvhid.h"

VOID
HvpHidEventCallback(
  IN  PHV_HID_DATA  HidData,
  IN  PVOID         Context2
  )
{
  PHV_HID_PIPE_IN_MESSAGE   pipeMessage;
  ULONG                     pipeMessageLength;
  PHID_ABS_INPUT_REPORT     inputReport;
  PSERVICE_CALLBACK_ROUTINE mouseClassCallback;
  PMOUSE_INPUT_DATA         mouseData;
  PMOUSE_INPUT_DATA         mouseDataEnd;
  UCHAR                     buttonsDelta;
  ULONG                     elementsRead;

  VMBUS_PACKET_HEADER       pktHeader;
  ULONG                     pktHeaderLength;
  NTSTATUS                  ntStatus;

  pipeMessage = HidData->PacketBuffer;

  //
  // Handle pending packets.
  //
  while (NT_SUCCESS(HvVmbusChannelGetAvailablePacket(HidData->VmbusChannelDeviceObject, NULL, NULL, NULL))) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);

    pipeMessageLength = HidData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      HidData->VmbusChannelDeviceObject,
      NULL,
      NULL,
      pipeMessage,
      &pipeMessageLength
    );
    if (!NT_SUCCESS(ntStatus)) {
      HvKdPrint("Error reading packet 0x%X", ntStatus);
      return;
    }

    // Handle HID message.
    if (pipeMessage->PipeHeader.Type != HvHidPipeMessageTypeData) {
      HvKdPrint("Invalid pipe message type %u received", pipeMessage->PipeHeader.Type);
      continue;
    }
    
    switch (pipeMessage->Header.Type) {
      case HvHidMessageTypeProtocolResponse:
        // Store protocol response and signal event.
        RtlCopyMemory(&HidData->ProtocolResponse, &pipeMessage->ProtocolResponse, sizeof (HidData->ProtocolResponse));
        KeSetEvent(&HidData->ProtocolResponseEvent, 0, FALSE);
        break;

      case HvHidMessageTypeInitialDeviceInfo:
        // Store device info and signal event.
        HidData->InitialDeviceInfo = ExAllocatePool(NonPagedPool, pipeMessage->Header.Length);
        if (HidData->InitialDeviceInfo != NULL) {
          RtlCopyMemory(HidData->InitialDeviceInfo, &pipeMessage->DeviceInfo, pipeMessage->Header.Length);
        }
        KeSetEvent(&HidData->InitialDeviceInfoEvent, 0, FALSE);
        break;

      case HvHidMessageTypeInputReport:
        // Ensure the class driver has connected.
        if ((HidData->MouseEnableCount == 0) || HidData->MouseClassConnection.ClassService == NULL) {
          break;
        }

        // Handle new HID input report.
        if (pipeMessage->InputReport.Header.Length < sizeof (HID_ABS_INPUT_REPORT)) {
          break;
        }
        inputReport = (PHID_ABS_INPUT_REPORT) pipeMessage->InputReport.Data;

        // Build new mouse data.
        mouseData    = &HidData->MouseData;
        mouseDataEnd = mouseData;
        mouseDataEnd++;

        // Process mouse button states.
        mouseData->Buttons = 0;
        if (HidData->LastButtons ^ inputReport->Buttons) {
          buttonsDelta = inputReport->Buttons ^ HidData->LastButtons;

          // Button 1.
          if (buttonsDelta & BIT0) {
            mouseData->ButtonFlags |= (inputReport->Buttons & BIT0) ? MOUSE_BUTTON_1_DOWN : MOUSE_BUTTON_1_UP;
          }
          // Button 2.
          if (buttonsDelta & BIT1) {
            mouseData->ButtonFlags |= (inputReport->Buttons & BIT1) ? MOUSE_BUTTON_2_DOWN : MOUSE_BUTTON_2_UP;
          }
          // Button 3.
          if (buttonsDelta & BIT2) {
            mouseData->ButtonFlags |= (inputReport->Buttons & BIT2) ? MOUSE_BUTTON_3_DOWN : MOUSE_BUTTON_3_UP;
          }

          HidData->LastButtons = inputReport->Buttons;
        }

        // Get the X and Y absolute movements.
        // TODO: Can a 2 multipler always be used regardless of screen res? Tested at default 640x480.
        mouseData->Flags = MOUSE_MOVE_ABSOLUTE;
        mouseData->LastX = inputReport->X * 2;
        mouseData->LastY = inputReport->Y * 2;

        mouseData->ButtonData = inputReport->Wheel;
        if (inputReport->Wheel != 0) {
          mouseData->ButtonFlags |= MOUSE_WHEEL; // TODO need to actually verify wheel functions.
          HvKdPrint("Wheel change: %d", inputReport->Wheel);
        }

        // Get the callback.
        mouseClassCallback = (PSERVICE_CALLBACK_ROUTINE) HidData->MouseClassConnection.ClassService;
        mouseClassCallback(HidData->MouseClassConnection.ClassDeviceObject, mouseData, mouseDataEnd, &elementsRead);
        break;

      default:
        HvKdPrint("Unknown HID message type %u, length: 0x%X", pipeMessage->Header.Type, pipeMessage->Header.Length);
        break;
    }
  }
}

NTSTATUS
HvpHidConnect(
  IN OUT  PHV_HID_DATA  HidData
  )
{
  HV_HID_PIPE_OUT_MESSAGE pipeMessage;
  NTSTATUS                ntStatus;

  HV_HID_VERSION mouseVersion = HV_HID_VERSION_V2_0;

  // Register the event callback.
  ntStatus = HvVmbusChannelRegisterEventCallback(
    HidData->VmbusChannelDeviceObject,
    (PHVCHANNEL_EVENT_CALLBACK) HvpHidEventCallback,
    HidData,
    NULL
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to register channel callback (0x%X)", ntStatus);
    return ntStatus;
  }

  // Open the channel.
  ntStatus = HvVmbusChannelOpen(HidData->VmbusChannelDeviceObject, HV_HID_RING_SIZE, HV_HID_RING_SIZE);
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to open channel (0x%X)", ntStatus);
    return ntStatus;
  }

  pipeMessage.PipeHeader.Type         = HvHidPipeMessageTypeData;
  pipeMessage.PipeHeader.Length       = sizeof (pipeMessage.ProtocolRequest);
  pipeMessage.Header.Type             = HvHidMessageTypeProtocolRequest;
  pipeMessage.Header.Length           = pipeMessage.PipeHeader.Length - sizeof (pipeMessage.Header);
  pipeMessage.ProtocolRequest.Version = mouseVersion;

  // Initial device info will be received unsolicated after the protocol response comes back.
  HidData->InitialDeviceInfo = NULL;
  
  ntStatus = HvVmbusChannelWritePacket(
    HidData->VmbusChannelDeviceObject,
    VmbusPacketTypeDataInband,
    TRUE,
    HV_HID_PROTO_REQUEST_TRANS_ID,
    &pipeMessage,
    sizeof (pipeMessage.PipeHeader) + pipeMessage.PipeHeader.Length
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }
  
  // Wait for protocol response to be received.
  ntStatus = KeWaitForSingleObject(
    &HidData->ProtocolResponseEvent,
    Executive,
    KernelMode,
    FALSE,
    &HidData->ProtocolResponseEventTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvKdPrint("Timed out waiting for protocol response");
    return ntStatus;
  }

  HvKdPrint("Got HID protocol version %u.%u response status: 0x%X",
    HidData->ProtocolResponse.Version.Major,
    HidData->ProtocolResponse.Version.Minor,
    HidData->ProtocolResponse.Status
  );
  if (HidData->ProtocolResponse.Status == 0) {
    return STATUS_IO_DEVICE_ERROR;
  }

  // Wait for initial device info to be received.
  ntStatus = KeWaitForSingleObject(
    &HidData->InitialDeviceInfoEvent,
    Executive,
    KernelMode,
    FALSE,
    &HidData->InitialDeviceInfoEventTimeout
  );
  if (ntStatus == STATUS_TIMEOUT) {
    HvKdPrint("Timed out waiting for device info");
    return ntStatus;
  }

  // Send device info acknowledgment.
  pipeMessage.PipeHeader.Type   = HvHidPipeMessageTypeData;
  pipeMessage.PipeHeader.Length = sizeof (pipeMessage.DeviceInfoAck);
  pipeMessage.Header.Type       = HvHidMessageTypeInitialDeviceInfoAck;
  pipeMessage.Header.Length     = pipeMessage.PipeHeader.Length - sizeof (pipeMessage.Header);
  
  ntStatus = HvVmbusChannelWritePacket(
    HidData->VmbusChannelDeviceObject,
    VmbusPacketTypeDataInband,
    TRUE,
    HV_HID_PROTO_REQUEST_TRANS_ID,
    &pipeMessage,
    sizeof (pipeMessage.PipeHeader) + pipeMessage.PipeHeader.Length
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  HvKdPrint("Hyper-V Mouse VenID: 0x%04X ProdID: 0x%04X, version 0x%X",
    HidData->InitialDeviceInfo->Info.VendorId,
    HidData->InitialDeviceInfo->Info.ProductId,
    HidData->InitialDeviceInfo->Info.Version
  );

  HvKdPrint("Connected to Hyper-V HID device");
  return STATUS_SUCCESS;
}

NTSTATUS
HvpHidInitialize(
  IN OUT  PHV_HID_DATA    HidData,
  IN      PUNICODE_STRING RegistryPath
  )
{
  UNICODE_STRING    deviceName;
  UNICODE_STRING    deviceNameSuffix;
  NTSTATUS                ntStatus;

  // Initialize synchronous events.
  HidData->ProtocolResponseEventTimeout.QuadPart = HV_HID_TIMEOUT;
  HidData->InitialDeviceInfoEventTimeout.QuadPart = HV_HID_TIMEOUT;
  KeInitializeEvent(&HidData->ProtocolResponseEvent, SynchronizationEvent, FALSE);
  KeInitializeEvent(&HidData->InitialDeviceInfoEvent, SynchronizationEvent, FALSE);

  HidData->PacketBufferLength = HV_HID_BUFFER_SIZE;
  HidData->PacketBuffer       = ExAllocatePool(NonPagedPool, HidData->PacketBufferLength);
  if (HidData->PacketBuffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  // Connect to Hyper-V HID device.
  ntStatus = HvpHidConnect(HidData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Create device name suffix buffer.
  RtlInitUnicodeString(&deviceNameSuffix, NULL);
  deviceNameSuffix.MaximumLength = POINTER_PORTS_MAXIMUM * sizeof(WCHAR);
  deviceNameSuffix.MaximumLength += sizeof(UNICODE_NULL);
  deviceNameSuffix.Buffer = ExAllocatePool(NonPagedPool, deviceNameSuffix.MaximumLength);
  if (deviceNameSuffix.Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  RtlZeroMemory(deviceNameSuffix.Buffer, deviceNameSuffix.MaximumLength);

  // Create device name buffer.
  RtlInitUnicodeString(&deviceName, NULL);
  deviceName.MaximumLength = sizeof (DD_POINTER_PORT_DEVICE_NAME_U) + deviceNameSuffix.MaximumLength;
  deviceName.MaximumLength += sizeof(UNICODE_NULL);
  deviceName.Buffer = ExAllocatePool(NonPagedPool, deviceName.MaximumLength);
  if (deviceName.Buffer == NULL) {
    ExFreePool(deviceNameSuffix.Buffer);
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  RtlZeroMemory(deviceName.Buffer, deviceName.MaximumLength);

  ntStatus = RtlAppendUnicodeToString(&deviceName, DD_POINTER_PORT_DEVICE_NAME_U);
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(deviceName.Buffer);
    ExFreePool(deviceNameSuffix.Buffer);
    return ntStatus;
  }

  // Loop through all possible pointer device names while creating device object.
  for (ULONG i = 0; i < POINTER_PORTS_MAXIMUM; i++) {
    // Build out device name.
    ntStatus = RtlIntegerToUnicodeString(i, 10, &deviceNameSuffix);
    if (!NT_SUCCESS(ntStatus)) {
      break;
    }
    ntStatus = RtlAppendUnicodeStringToString(&deviceName, &deviceNameSuffix);
    if (!NT_SUCCESS(ntStatus)) {
      break;
    }

    ntStatus = IoCreateDevice(
      HidData->DriverObject,
      sizeof (HV_HID_DATA),
      &deviceName,
      FILE_DEVICE_8042_PORT,
      0,
      FALSE,
      &HidData->DeviceObject
    );
    if (NT_SUCCESS(ntStatus)) {
      HvKdPrint("Created Hyper-V HID device at %ws", deviceName.Buffer);
      HidData->DeviceObject->DeviceExtension = HidData;
      break;
    }

    // Decrement the device name length and try the next name.
    deviceName.Length -= deviceNameSuffix.Length;
  }

  ExFreePool(deviceNameSuffix.Buffer);
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(deviceName.Buffer);
    return ntStatus;
  }

  // Set registry device map.
  ntStatus = RtlWriteRegistryValue(
    RTL_REGISTRY_DEVICEMAP,
    DD_POINTER_PORT_BASE_NAME_U,
    deviceName.Buffer,
    REG_SZ,
    RegistryPath->Buffer,
    RegistryPath->Length
  );

  ExFreePool(deviceName.Buffer);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  return STATUS_SUCCESS;
}

NTSTATUS
HvHidDispatchCreateClose(
  IN  PDEVICE_OBJECT  DeviceObject,
  IN  PIRP            Irp
  )
{
  // Complete request right away.
  Irp->IoStatus.Information = 0;
  Irp->IoStatus.Status = STATUS_SUCCESS;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return STATUS_SUCCESS;
}

NTSTATUS
HvHidDispatchInternalDeviceControl(
  IN  PDEVICE_OBJECT  DeviceObject,
  IN  PIRP            Irp
  )
{
  PHV_HID_DATA        hidData;
  PIO_STACK_LOCATION  irpSp;
  PMOUSE_ATTRIBUTES   mouseAttributes;
  NTSTATUS            ntStatus;

  hidData = (PHV_HID_DATA) DeviceObject->DeviceExtension;
  Irp->IoStatus.Information = 0;
  irpSp = IoGetCurrentIrpStackLocation(Irp);

  ntStatus = STATUS_SUCCESS;

  HvKdPrint("I/O control code: 0x%X", irpSp->Parameters.DeviceIoControl.IoControlCode);
  switch (irpSp->Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_INTERNAL_MOUSE_CONNECT:
      // Ensure class driver has not already connected previously.
      // Ensure buffer is large enough.
      if (hidData->MouseClassConnection.ClassService != NULL) {
        ntStatus = STATUS_SHARING_VIOLATION;
        break;
      }
      if (irpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof (hidData->MouseClassConnection)) {
        ntStatus = STATUS_INVALID_PARAMETER;
        break;
      }

      // Store the class connection data.
      RtlCopyMemory(
        &hidData->MouseClassConnection,
        irpSp->Parameters.DeviceIoControl.Type3InputBuffer,
        sizeof (hidData->MouseClassConnection)
      );
      break;

    case IOCTL_INTERNAL_MOUSE_DISCONNECT:
      ntStatus = STATUS_NOT_IMPLEMENTED;
      break;

    case IOCTL_INTERNAL_MOUSE_ENABLE:
      if (hidData->MouseEnableCount == 0xFFFFFFFF) {
        ntStatus = STATUS_DEVICE_DATA_ERROR;
        break;
      }

      InterlockedIncrement(&hidData->MouseEnableCount);
      break;

    case IOCTL_INTERNAL_MOUSE_DISABLE:
      if (hidData->MouseEnableCount == 0) {
        ntStatus = STATUS_DEVICE_DATA_ERROR;
        break;
      }

      InterlockedDecrement(&hidData->MouseEnableCount);
      break;

    case IOCTL_MOUSE_QUERY_ATTRIBUTES:
      if (irpSp->Parameters.DeviceIoControl.OutputBufferLength < sizeof (MOUSE_ATTRIBUTES)) {
        ntStatus = STATUS_BUFFER_TOO_SMALL;
        break;
      }

      // Fill out mouse attributes.
      mouseAttributes = (PMOUSE_ATTRIBUTES) Irp->AssociatedIrp.SystemBuffer;
      RtlZeroMemory(mouseAttributes, sizeof (MOUSE_ATTRIBUTES));

      // Appear as a 3 button mouse with wheel.
      mouseAttributes->InputDataQueueLength = 2;
      mouseAttributes->MouseIdentifier      = WHEELMOUSE_I8042_HARDWARE;
      mouseAttributes->NumberOfButtons      = 3;
      mouseAttributes->SampleRate           = 0;
      break;

    default:
      ntStatus = STATUS_INVALID_DEVICE_REQUEST;
      break;
  }

  Irp->IoStatus.Status = ntStatus;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return ntStatus;
}

NTSTATUS
DriverEntry(
  IN  PDRIVER_OBJECT  DriverObject,
  IN  PUNICODE_STRING RegistryPath
  )
{
  PDEVICE_OBJECT  vmbusDeviceObject;
  PDEVICE_OBJECT  vmbusChannelDeviceObject;
  PDEVICE_OBJECT  deviceObject;
  ULONG           channelId;
  PHV_HID_DATA    hidData;
  NTSTATUS        ntStatus;

  GUID vmbusMouseId = VMBUS_ID_MOUSE;

  HvKdPrint("Hyper-V HID driver starting");

  // Ensure the driver is running on Hyper-V.
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Get VMBus device object.
  ntStatus = HvVmbusGetDeviceObject(&vmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  // Locate HID device object.
  channelId = 0;
  ntStatus = HvVmbusGetNextChannelDeviceObject(
    vmbusDeviceObject,
    vmbusMouseId,
    &channelId,
    &vmbusChannelDeviceObject
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to get HID VMBus channel device object (0x%X)", ntStatus);
    return ntStatus;
  }

  // Create HID data.
  hidData = ExAllocatePool(NonPagedPool, sizeof (HV_HID_DATA));
  if (hidData == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  hidData->DriverObject             = DriverObject;
  hidData->VmbusDeviceObject        = vmbusDeviceObject;
  hidData->VmbusChannelDeviceObject = vmbusChannelDeviceObject;

  hidData->MouseEnableCount = 0;
  RtlZeroMemory(&hidData->MouseClassConnection, sizeof (hidData->MouseClassConnection));
  RtlZeroMemory(&hidData->MouseData, sizeof (hidData->MouseData));

  // Configure dispatch table.
  DriverObject->MajorFunction[IRP_MJ_CREATE]                  = HvHidDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_CLOSE]                   = HvHidDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = HvHidDispatchInternalDeviceControl;

  ntStatus = HvpHidInitialize(hidData, RegistryPath);
  if (!NT_SUCCESS(ntStatus)) {
    HvKdPrint("Failed to init (0x%X)", ntStatus);
    return ntStatus;
  }

  HvKdPrint("Hyper-V HID driver started");
  return STATUS_SUCCESS;
}
