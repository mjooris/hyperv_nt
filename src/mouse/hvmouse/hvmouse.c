//
// hvmouse.c
// Hyper-V mouse driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvmouse.h"

static HV_GUID mVmbusMouseId = VMBUS_ID_MOUSE;

VOID
HvpMouseChannelCallback(
  IN HV_HANDLE      ChannelHandle,
  IN PHV_MOUSE_DATA MouseData
  )
{
  PHV_HID_PIPE_IN_MESSAGE   pipeMessage;
  ULONG                     pipeMessageLength;
  PHID_ABS_INPUT_REPORT     inputReport;
  PSERVICE_CALLBACK_ROUTINE mouseClassCallback;
  PMOUSE_INPUT_DATA         inputData;
  PMOUSE_INPUT_DATA         inputDataEnd;
  UCHAR                     buttonsDelta;
  ULONG                     elementsRead;

  VMBUS_PACKET_HEADER       pktHeader;
  ULONG                     pktHeaderLength;
  NTSTATUS                  ntStatus;

  pipeMessage = MouseData->PacketBuffer;

  //
  // Handle pending packets.
  //
  while (TRUE) {
    //
    // Read the packet.
    //
    pktHeaderLength = sizeof (pktHeader);
    pipeMessageLength = MouseData->PacketBufferLength;
    ntStatus = HvVmbusChannelReadPacket(
      ChannelHandle,
      &pktHeader,
      &pktHeaderLength,
      pipeMessage,
      &pipeMessageLength
    );
    if (ntStatus == STATUS_NOT_FOUND) {
      break;
    } else if (!NT_SUCCESS(ntStatus)) {
      HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Failed to read packet (0x%X)", ntStatus);
      break;
    }

    //
    // Handle only HID messages.
    //
    if (pipeMessage->PipeHeader.Type != HvHidPipeMessageTypeData) {
      HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Invalid pipe message type %u received",
        pipeMessage->PipeHeader.Type);
      continue;
    }
    
    switch (pipeMessage->Header.Type) {
      case HvHidMessageTypeProtocolResponse:
        //
        // Store protocol response and signal event.
        //
        RtlCopyMemory(&MouseData->ProtocolResponse, &pipeMessage->ProtocolResponse, sizeof (MouseData->ProtocolResponse));
        HvSetEvent(&MouseData->ProtocolResponseEvent);
        break;

      case HvHidMessageTypeInitialDeviceInfo:
        //
        // Store device info and signal event.
        //
        MouseData->InitialDeviceInfo = ExAllocatePool(NonPagedPool, pipeMessage->Header.Length);
        if (MouseData->InitialDeviceInfo != NULL) {
          RtlCopyMemory(MouseData->InitialDeviceInfo, &pipeMessage->DeviceInfo, pipeMessage->Header.Length);
        }
        HvSetEvent(&MouseData->InitialDeviceInfoEvent);
        break;

      case HvHidMessageTypeInputReport:
        //
        // Ensure the class driver has connected and validate the input report.
        //
        if ((MouseData->MouseEnableCount == 0) || MouseData->MouseClassConnection.ClassService == NULL) {
          break;
        }

        if (pipeMessage->InputReport.Header.Length < sizeof (*inputReport)) {
          break;
        }
        inputReport = (PHID_ABS_INPUT_REPORT) pipeMessage->InputReport.Data;

        //
        // Build new mouse data.
        //
        inputData    = &MouseData->InputData;
        inputDataEnd = inputData;
        inputDataEnd++;

        //
        // Process mouse button states.
        //
        inputData->Buttons = 0;
        if (MouseData->LastButtons ^ inputReport->Buttons) {
          buttonsDelta = inputReport->Buttons ^ MouseData->LastButtons;

          // Button 1.
          if (buttonsDelta & BIT0) {
            inputData->ButtonFlags |= (inputReport->Buttons & BIT0) ? MOUSE_BUTTON_1_DOWN : MOUSE_BUTTON_1_UP;
          }
          // Button 2.
          if (buttonsDelta & BIT1) {
            inputData->ButtonFlags |= (inputReport->Buttons & BIT1) ? MOUSE_BUTTON_2_DOWN : MOUSE_BUTTON_2_UP;
          }
          // Button 3.
          if (buttonsDelta & BIT2) {
            inputData->ButtonFlags |= (inputReport->Buttons & BIT2) ? MOUSE_BUTTON_3_DOWN : MOUSE_BUTTON_3_UP;
          }

          MouseData->LastButtons = inputReport->Buttons;
          HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_BTNS, "Buttons: 0x%X, delta: 0x%X", inputReport->Buttons, buttonsDelta);
        }

        //
        // Get the X and Y absolute movements.
        // TODO: Can a 2 multipler always be used regardless of screen res? Tested at default 640x480.
        //
        inputData->Flags = MOUSE_MOVE_ABSOLUTE;
        inputData->LastX = inputReport->X * 2;
        inputData->LastY = inputReport->Y * 2;
        HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_XY, "X: %u, Y: %u", inputReport->X, inputReport->Y);
 
        if (inputReport->Wheel != 0) {
          if (inputReport->Wheel & 0x80) {
            inputData->ButtonData = 0xFF88;
          } else {
            inputData->ButtonData = 0x0078;
          }
          inputData->ButtonFlags |= MOUSE_WHEEL;
          HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_BTNS, "Wheel: 0x%X", inputReport->Wheel);
        }

        //
        // Invoke the mouse class callback.
        //
        mouseClassCallback = (PSERVICE_CALLBACK_ROUTINE) MouseData->MouseClassConnection.ClassService;
        mouseClassCallback(MouseData->MouseClassConnection.ClassDeviceObject, inputData, inputDataEnd, &elementsRead);
        break;

      default:
        HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Unknown HID message type %u, length: 0x%X",
          pipeMessage->Header.Type, pipeMessage->Header.Length);
        break;
    }
  }
}

NTSTATUS
HvpMouseConnect(
  IN OUT PHV_MOUSE_DATA MouseData
  )
{
  HV_HID_PIPE_OUT_MESSAGE pipeMessage;
  NTSTATUS                ntStatus;

  HV_HID_VERSION mouseVersion = HV_HID_VERSION_V2_0;

  //
  // Open the channel.
  //
  ntStatus = HvVmbusChannelOpen(
    MouseData->ChannelHandle,
    HV_MOUSE_RING_SIZE,
    HV_MOUSE_RING_SIZE,
    (PHVCHANNEL_CALLBACK) HvpMouseChannelCallback,
    MouseData
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Failed to open channel (0x%X)", ntStatus);
    return ntStatus;
  }

  pipeMessage.PipeHeader.Type         = HvHidPipeMessageTypeData;
  pipeMessage.PipeHeader.Length       = sizeof (pipeMessage.ProtocolRequest);
  pipeMessage.Header.Type             = HvHidMessageTypeProtocolRequest;
  pipeMessage.Header.Length           = pipeMessage.PipeHeader.Length - sizeof (pipeMessage.Header);
  pipeMessage.ProtocolRequest.Version = mouseVersion;

  //
  // Initial device info will be received unsolicated after the protocol response comes back.
  //
  MouseData->InitialDeviceInfo = NULL;
  
  HvResetEvent(&MouseData->ProtocolResponseEvent);
  HvResetEvent(&MouseData->InitialDeviceInfoEvent);
  ntStatus = HvVmbusChannelWritePacket(
    MouseData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &pipeMessage,
    sizeof (pipeMessage.PipeHeader) + pipeMessage.PipeHeader.Length,
    TRUE,
    HV_MOUSE_PROTO_REQUEST_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Wait for protocol response to be received.
  //
  if (!HvWaitEvent(&MouseData->ProtocolResponseEvent, HV_MOUSE_TIMEOUT)) {
    HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Timed out waiting for protocol response");
    return STATUS_TIMEOUT;
  }

  HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_INIT, "Got HID protocol version %u.%u response status: 0x%X",
    MouseData->ProtocolResponse.Version.Major,
    MouseData->ProtocolResponse.Version.Minor,
    MouseData->ProtocolResponse.Status
  );
  if (MouseData->ProtocolResponse.Status == 0) {
    return STATUS_IO_DEVICE_ERROR;
  }

  //
  // Wait for initial device info to be received.
  //
  if (!HvWaitEvent(&MouseData->InitialDeviceInfoEvent, HV_MOUSE_TIMEOUT)) {
    HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_ALL, "Timed out waiting for device info response");
    return STATUS_TIMEOUT;
  }

  //
  // Send device info acknowledgment to Hyper-V.
  //
  pipeMessage.PipeHeader.Type   = HvHidPipeMessageTypeData;
  pipeMessage.PipeHeader.Length = sizeof (pipeMessage.DeviceInfoAck);
  pipeMessage.Header.Type       = HvHidMessageTypeInitialDeviceInfoAck;
  pipeMessage.Header.Length     = pipeMessage.PipeHeader.Length - sizeof (pipeMessage.Header);
  
  ntStatus = HvVmbusChannelWritePacket(
    MouseData->ChannelHandle,
    VmbusPacketTypeDataInband,
    &pipeMessage,
    sizeof (pipeMessage.PipeHeader) + pipeMessage.PipeHeader.Length,
    TRUE,
    HV_MOUSE_PROTO_REQUEST_TRANS_ID
  );
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_INIT, "Hyper-V Mouse VenID: 0x%04X ProdID: 0x%04X, version 0x%X",
    MouseData->InitialDeviceInfo->Info.VendorId,
    MouseData->InitialDeviceInfo->Info.ProductId,
    MouseData->InitialDeviceInfo->Info.Version
  );

  return STATUS_SUCCESS;
}

NTSTATUS
HvpMouseInitialize(
  IN OUT PHV_MOUSE_DATA   MouseData,
  IN     PUNICODE_STRING  RegistryPath
  )
{
  UNICODE_STRING    deviceName;
  UNICODE_STRING    deviceNameSuffix;
  NTSTATUS          ntStatus;

  //
  // Initialize synchronous events and the packet buffer.
  //
  HvInitializeEvent(&MouseData->ProtocolResponseEvent);
  HvInitializeEvent(&MouseData->InitialDeviceInfoEvent);

  MouseData->PacketBufferLength = HV_MOUSE_BUFFER_SIZE;
  ntStatus = HvAllocateBuffer(MouseData->PacketBufferLength, &MouseData->PacketBuffer, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Connect to Hyper-V mouse device.
  //
  ntStatus = HvpMouseConnect(MouseData);
  if (!NT_SUCCESS(ntStatus)) {
    return ntStatus;
  }

  //
  // Create device name suffix buffer.
  //
  RtlInitUnicodeString(&deviceNameSuffix, NULL);
  deviceNameSuffix.MaximumLength = POINTER_PORTS_MAXIMUM * sizeof(WCHAR);
  deviceNameSuffix.MaximumLength += sizeof(UNICODE_NULL);
  deviceNameSuffix.Buffer = ExAllocatePool(NonPagedPool, deviceNameSuffix.MaximumLength);
  if (deviceNameSuffix.Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }
  RtlZeroMemory(deviceNameSuffix.Buffer, deviceNameSuffix.MaximumLength);

  //
  // Create device name buffer.
  //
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

  //
  // Loop through all possible pointer device names while creating device object.
  //
  for (ULONG i = 0; i < POINTER_PORTS_MAXIMUM; i++) {
    //
    // Build out device name.
    //
    ntStatus = RtlIntegerToUnicodeString(i, 10, &deviceNameSuffix);
    if (!NT_SUCCESS(ntStatus)) {
      break;
    }
    ntStatus = RtlAppendUnicodeStringToString(&deviceName, &deviceNameSuffix);
    if (!NT_SUCCESS(ntStatus)) {
      break;
    }

    ntStatus = IoCreateDevice(
      MouseData->DriverObject,
      sizeof (*MouseData),
      &deviceName,
      FILE_DEVICE_8042_PORT,
      0,
      FALSE,
      &MouseData->DeviceObject
    );
    if (NT_SUCCESS(ntStatus)) {
      HvMouseDbgPrint(MouseData, HV_MOUSE_DBG_INIT, "Created Hyper-V mouse device at %ws", deviceName.Buffer);
      MouseData->DeviceObject->DeviceExtension = MouseData;
      break;
    }

    //
    // Decrement the device name length and try the next name.
    //
    deviceName.Length -= deviceNameSuffix.Length;
  }

  ExFreePool(deviceNameSuffix.Buffer);
  if (!NT_SUCCESS(ntStatus)) {
    ExFreePool(deviceName.Buffer);
    return ntStatus;
  }

  //
  // Set registry device map.
  //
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
HvpMouseQueryParameters(
  IN OUT PHV_MOUSE_DATA   MouseData,
  IN     PUNICODE_STRING  RegistryPath
  )
{
  RTL_QUERY_REGISTRY_TABLE  parameters[2];
  UNICODE_STRING            parametersPath;
  ULONG                     debugLevel;
  ULONG                     defaultDebugLevel;
  NTSTATUS                  ntStatus;

  defaultDebugLevel = 0;
  RtlZeroMemory(parameters, sizeof (parameters));

  //
  // Fill driver defaults.
  //
  MouseData->DebugLevel = defaultDebugLevel;

  RtlInitUnicodeString(&parametersPath, NULL);
  parametersPath.MaximumLength = RegistryPath->Length + sizeof (L"\\Parameters");
  parametersPath.Buffer = ExAllocatePool(PagedPool, parametersPath.MaximumLength);
  if (parametersPath.Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  //
  // Query the registry for driver parameters.
  //
  RtlZeroMemory(parametersPath.Buffer, parametersPath.MaximumLength);
  RtlAppendUnicodeToString(&parametersPath, RegistryPath->Buffer);
  RtlAppendUnicodeToString(&parametersPath, L"\\Parameters");

  parameters[0].Flags         = RTL_QUERY_REGISTRY_DIRECT;
  parameters[0].Name          = L"DebugLevel";
  parameters[0].EntryContext  = &debugLevel;
  parameters[0].DefaultType   = REG_DWORD;
  parameters[0].DefaultData   = &defaultDebugLevel;
  parameters[0].DefaultLength = sizeof (debugLevel);

  ntStatus = RtlQueryRegistryValues(
    RTL_REGISTRY_ABSOLUTE | RTL_REGISTRY_OPTIONAL,
    parametersPath.Buffer,
    parameters,
    NULL,
    NULL
  );

  ExFreePool(parametersPath.Buffer);
  if (!NT_SUCCESS(ntStatus) && (ntStatus != STATUS_OBJECT_NAME_NOT_FOUND)) {
    return ntStatus;
  }

  //
  // Fill driver parameters.
  //
  MouseData->DebugLevel = debugLevel;

  return STATUS_SUCCESS;
}

NTSTATUS
HvMouseDispatchCreateClose(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  )
{
  //
  // Complete request right away (no action).
  //
  Irp->IoStatus.Information = 0;
  Irp->IoStatus.Status = STATUS_SUCCESS;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);

  return STATUS_SUCCESS;
}

NTSTATUS
HvMouseDispatchInternalDeviceControl(
  IN PDEVICE_OBJECT DeviceObject,
  IN PIRP           Irp
  )
{
  PHV_MOUSE_DATA      mouseData;
  PIO_STACK_LOCATION  irpSp;
  PMOUSE_ATTRIBUTES   mouseAttributes;
  NTSTATUS            ntStatus;

  mouseData = (PHV_MOUSE_DATA) DeviceObject->DeviceExtension;

  Irp->IoStatus.Information = 0;
  irpSp                     = IoGetCurrentIrpStackLocation(Irp);
  ntStatus                  = STATUS_SUCCESS;

  HvMouseDbgPrint(mouseData, HV_MOUSE_DBG_INIT, "I/O control code: 0x%X",
    irpSp->Parameters.DeviceIoControl.IoControlCode);
  switch (irpSp->Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_INTERNAL_MOUSE_CONNECT:
      //
      // Ensure class driver has not already connected previously.
      // Ensure buffer is large enough.
      //
      if (mouseData->MouseClassConnection.ClassService != NULL) {
        ntStatus = STATUS_SHARING_VIOLATION;
        break;
      }
      if (irpSp->Parameters.DeviceIoControl.InputBufferLength < sizeof (mouseData->MouseClassConnection)) {
        ntStatus = STATUS_INVALID_PARAMETER;
        break;
      }

      //
      // Store the class connection data.
      //
      RtlCopyMemory(
        &mouseData->MouseClassConnection,
        irpSp->Parameters.DeviceIoControl.Type3InputBuffer,
        sizeof (mouseData->MouseClassConnection)
      );
      break;

    case IOCTL_INTERNAL_MOUSE_DISCONNECT:
      ntStatus = STATUS_NOT_IMPLEMENTED;
      break;

    case IOCTL_INTERNAL_MOUSE_ENABLE:
      if (mouseData->MouseEnableCount == 0xFFFFFFFF) {
        ntStatus = STATUS_DEVICE_DATA_ERROR;
        break;
      }

      InterlockedIncrement(&mouseData->MouseEnableCount);
      break;

    case IOCTL_INTERNAL_MOUSE_DISABLE:
      if (mouseData->MouseEnableCount == 0) {
        ntStatus = STATUS_DEVICE_DATA_ERROR;
        break;
      }

      InterlockedDecrement(&mouseData->MouseEnableCount);
      break;

    case IOCTL_MOUSE_QUERY_ATTRIBUTES:
      if (irpSp->Parameters.DeviceIoControl.OutputBufferLength < sizeof (*mouseAttributes)) {
        ntStatus = STATUS_BUFFER_TOO_SMALL;
        break;
      }

      //
      // Fill out mouse attributes.
      // Appear as a 3 button mouse with wheel.
      //
      mouseAttributes = (PMOUSE_ATTRIBUTES) Irp->AssociatedIrp.SystemBuffer;
      RtlZeroMemory(mouseAttributes, sizeof (*mouseAttributes));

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
  IN PDRIVER_OBJECT   DriverObject,
  IN PUNICODE_STRING  RegistryPath
  )
{
  PDEVICE_OBJECT  vmbusDeviceObject;
  ULONG           channelId;
  PHV_MOUSE_DATA  mouseData;
  NTSTATUS        ntStatus;

  //
  // Ensure the driver is running on Hyper-V.
  //
  ntStatus = HvDetectHyperV();
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint((PHV_MOUSE_DATA) NULL, HV_MOUSE_DBG_ALL, "System is not Hyper-V (0x%X)",
      ntStatus);
    return ntStatus;
  }

  //
  // Get VMBus device object.
  //
  ntStatus = HvVmbusGetDeviceObject(&vmbusDeviceObject);
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint((PHV_MOUSE_DATA) NULL, HV_MOUSE_DBG_ALL, "Failed to get VMBus (0x%X)",
      ntStatus);
    return ntStatus;
  }

  //
  // Create mouse driver state data
  //
  ntStatus = HvAllocateBuffer(sizeof (*mouseData), &mouseData, NULL);
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint((PHV_MOUSE_DATA) NULL, HV_MOUSE_DBG_ALL, "Failed to allocate mouse data (0x%X)",
      ntStatus);
    return ntStatus;
  }
  mouseData->DriverObject       = DriverObject;
  mouseData->VmbusDeviceObject  = vmbusDeviceObject;

  //
  // Get parameters.
  //
  ntStatus = HvpMouseQueryParameters(mouseData, RegistryPath);
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint(mouseData, HV_MOUSE_DBG_ALL, "Failed to get mouse parameters (0x%X)",
      ntStatus);
    HvFreeBuffer(mouseData, NULL);
    return ntStatus;
  }

  //
  // Locate Hyper-V mouse channel.
  //
  channelId = 0;
  ntStatus = HvVmbusGetNextChannel(
    vmbusDeviceObject,
    &mVmbusMouseId,
    &channelId,
    &mouseData->ChannelHandle
  );
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint(mouseData, HV_MOUSE_DBG_ALL, "Failed to get mouse VMBus channel (0x%X)",
      ntStatus);
    return ntStatus;
  }

  mouseData->MouseEnableCount = 0;
  RtlZeroMemory(&mouseData->MouseClassConnection, sizeof (mouseData->MouseClassConnection));
  RtlZeroMemory(&mouseData->InputData, sizeof (mouseData->InputData));

  //
  // Configure dispatch table.
  //
  DriverObject->MajorFunction[IRP_MJ_CREATE]                  = HvMouseDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_CLOSE]                   = HvMouseDispatchCreateClose;
  DriverObject->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = HvMouseDispatchInternalDeviceControl;

  //
  // Initialize the mouse device.
  //
  ntStatus = HvpMouseInitialize(mouseData, RegistryPath);
  if (!NT_SUCCESS(ntStatus)) {
    HvMouseDbgPrint(mouseData, HV_MOUSE_DBG_ALL, "Failed to initialize (0x%X)",
      ntStatus);
    return ntStatus;
  }

  HvMouseDbgPrint(mouseData, HV_MOUSE_DBG_INIT, "Hyper-V mouse driver started");
  return STATUS_SUCCESS;
}
