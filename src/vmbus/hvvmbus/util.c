//
// util.c
// Hyper-V VMBus driver for Windows NT
//
// Copyright © 2026 John Davis. All rights reserved.
//

#include "hvvmbus.h"
#include "cpuid.h"

VOID
HvpTimerDpc(
  IN PKDPC      Dpc,
  IN PHV_TIMER  Timer,
  IN PVOID      SystemArgument1,
  IN PVOID      SystemArgument2
  )
{
  if (Timer->Callback != NULL) {
    Timer->Callback(Timer->Context);
  }
}

HYPERV_API
ULONG
HvGetDebugLevel(
  IN PUNICODE_STRING  RegistryPath,
  IN PWSTR            ValueName OPTIONAL
  )
{
  RTL_QUERY_REGISTRY_TABLE  parameters[2];
  UNICODE_STRING            parametersPath;
  ULONG                     debugLevel;
  ULONG                     defaultDebugLevel;
  NTSTATUS                  ntStatus;

  defaultDebugLevel = 0;
  RtlZeroMemory(parameters, sizeof (parameters));

  RtlInitUnicodeString(&parametersPath, NULL);
  parametersPath.MaximumLength = RegistryPath->Length + sizeof (L"\\Parameters");
  parametersPath.Buffer = ExAllocatePool(PagedPool, parametersPath.MaximumLength);
  if (parametersPath.Buffer == NULL) {
    return 0;
  }

  //
  // Query the registry for the debug level.
  //
  RtlZeroMemory(parametersPath.Buffer, parametersPath.MaximumLength);
  RtlAppendUnicodeToString(&parametersPath, RegistryPath->Buffer);
  RtlAppendUnicodeToString(&parametersPath, L"\\Parameters");

  parameters[0].Flags         = RTL_QUERY_REGISTRY_DIRECT;
  parameters[0].Name          = (ValueName != NULL) ? ValueName : L"DebugLevel";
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
  if (!NT_SUCCESS(ntStatus)) {
    return 0;
  }
  return debugLevel;
}

/// @brief Checks the current platform for Hyper-V presence.
/// @return STATUS_SUCCESS if the current platform is Hyper-V.
HYPERV_API
NTSTATUS
HvDetectHyperV(
  VOID
  )
{
  int regs[4];
  ULONG maxHvLeaf;

  // Ensure this is a virtualized platform.
  // NT can run on platforms without CPUID, but just assume it's there.
  __cpuid(regs, CPUID_LEAF_FEATURE);
  if ((regs[REG_ECX] & BIT31) == 0) {
    HvDebugPrint(0, "Not on a hypervisor, features: 0x%X 0x%X 0x%X", regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
    return STATUS_INVALID_PARAMETER;
  }

  // Get max hypervisor leaf.
  __cpuid(regs, CPUID_LEAF_HYPERVISOR);
  maxHvLeaf = regs[REG_EAX];
  if (maxHvLeaf < CPUID_LEAF_HV_LIMITS) {
    HvDebugPrint(0, "Not on Hyper-V, max HV leaf: 0x%X", maxHvLeaf);
    return STATUS_INVALID_PARAMETER;
  }
  __cpuid(regs, CPUID_LEAF_HV_INTID);
  if (regs[REG_EAX] != CPUID_HV_ID) {
    HvDebugPrint(0, "Not on Hyper-V, HV ID: 0x%X", regs[REG_EAX]);
    return STATUS_INVALID_PARAMETER;
  }

  // Get Hyper-V version.
  __cpuid(regs, CPUID_LEAF_HV_SYSID);
  HvDebugPrint(1, "Hyper-V version: %d.%d.%d [SP%d]", regs[REG_EBX] >> 16, regs[REG_EBX] & 0xFFFF, regs[REG_EAX], regs[REG_ECX]);
  return STATUS_SUCCESS;
}

HYPERV_API
VOID
HvGetHyperVFeatures(
  VOID
  )
{
  int regs[4];

  // Get Hyper-V features.
  __cpuid(regs, CPUID_LEAF_HV_FEATURE);
  HvDebugPrint(1, "Hyper-V features: 0x%X 0x%X 0x%X 0x%X", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
  __cpuid(regs, CPUID_LEAF_HV_RECOMMENDS);
  HvDebugPrint(1, "Hyper-V recommendations: 0x%X 0x%X 0x%X 0x%X", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX], regs[REG_EDX]);
  __cpuid(regs, CPUID_LEAF_HV_LIMITS);
  HvDebugPrint(1, "Hyper-V limits: %d virtual CPUs, %d logical CPUs, %d interrupts", regs[REG_EAX], regs[REG_EBX], regs[REG_ECX]);
}

VOID
HvpSetGuestId(
  VOID
  )
{
  HV_GUEST_ID   guestId;

  // Windows NT prior to version 4.0 does not export PsGetVersion.
  // PsGetVersion does not exist at all prior to 3.51.
  //
  // Just report as NT 4.0 here always.
  // Version information is mainly reported via KVP, which can be done much later when the registry has been configured.
  guestId.IsOpenSource = 0;
  guestId.ClosedSource.MajorVersion = 4;
  guestId.ClosedSource.MinorVersion = 0;
  guestId.ClosedSource.BuildNumber = 1381;
  guestId.ClosedSource.ServiceVersion = 0;
  guestId.ClosedSource.OsId     = HV_OS_ID_WINDOWSNT;
  guestId.ClosedSource.VendorId = HV_VENDOR_ID_MICROSOFT;

  // Set guest identification MSR.
  __writemsr(HV_MSR_GUEST, guestId.Value);
}

HYPERV_API
NTSTATUS
HvAllocateBuffer(
  IN  ULONG     Length,
  OUT PVOID     *Buffer,
  OUT PMDL      *Mdl OPTIONAL
  )
{
  *Buffer = ExAllocatePool(NonPagedPool, Length);
  if (*Buffer == NULL) {
    return STATUS_INSUFFICIENT_RESOURCES;
  }

  if (Mdl != NULL) {
    *Mdl = IoAllocateMdl(*Buffer, Length, FALSE, FALSE, NULL);
    if (*Mdl == NULL) {
      ExFreePool(*Buffer);
      *Buffer = NULL;
      return STATUS_INSUFFICIENT_RESOURCES;
    }

    MmBuildMdlForNonPagedPool(*Mdl);
  }

  return STATUS_SUCCESS;
}

HYPERV_API
VOID
HvFreeBuffer(
  IN PVOID    Buffer,
  IN PMDL     Mdl OPTIONAL
  )
{
  if (Mdl != NULL) {
    IoFreeMdl(Mdl);
  }
  ExFreePool(Buffer);
}

HYPERV_API
VOID
HvInitializeEvent(
  IN PHV_EVENT  Event
  )
{
  KeInitializeEvent(&Event->Event, SynchronizationEvent, FALSE);
}

HYPERV_API
VOID
HvResetEvent(
  IN PHV_EVENT  Event
  )
{
  KeResetEvent(&Event->Event);
}

HYPERV_API
VOID
HvSetEvent(
  IN PHV_EVENT  Event
  )
{
  KeSetEvent(&Event->Event, (KPRIORITY) 0, FALSE);
}

HYPERV_API
BOOLEAN
HvWaitEvent(
  IN PHV_EVENT  Event,
  IN ULONG      MsToWait
  )
{
  LARGE_INTEGER timeout;
  NTSTATUS      ntStatus;

  timeout.QuadPart = -(MsToWait * 10000LL);
  ntStatus = KeWaitForSingleObject(
    &Event->Event,
    Executive,
    KernelMode,
    FALSE,
    (MsToWait > 0) ? &timeout : NULL
  );

  return (ntStatus == STATUS_SUCCESS);
}

HYPERV_API
VOID
HvInitializeTimer(
  IN PHV_TIMER          Timer,
  IN PHV_TIMER_ROUTINE  Callback,
  IN PVOID              Context
  )
{
  Timer->Callback = Callback;
  Timer->Context  = Context;
  KeInitializeDpc(&Timer->Dpc, HvpTimerDpc, Timer);
  KeInitializeTimer(&Timer->Timer);
}

HYPERV_API
BOOLEAN
HvSetTimer(
  IN PHV_TIMER  Timer,
  IN ULONG      MsToWait
  )
{
  LARGE_INTEGER dueTime;

  dueTime.QuadPart = -(MsToWait * 10000LL);
  return KeSetTimer(&Timer->Timer, dueTime, &Timer->Dpc);
}

HYPERV_API
BOOLEAN
HvCancelTimer(
  IN PHV_TIMER  Timer
  )
{
  return KeCancelTimer(&Timer->Timer);
}

HYPERV_API
NTSTATUS
HvGuidFromUnicodeString(
  IN  PUNICODE_STRING String,
  OUT PHV_GUID        Guid    
  )
{
  WCHAR   char1;
  WCHAR   char2;
  UCHAR   value;
  ULONG   sIndex;
  ULONG   gIndex;

  //
  // Convert string to GUID.
  // GUID strings have 36 characters always.
  //
  // 12345678-1234-1234-1234-123456789abc
  //
  sIndex = 0;
  gIndex = 0;
  while (sIndex < 36) {
    //
    // Skip over hyphens, ensuring they are hyphens.
    //
    if ((sIndex == 8) || (sIndex == 13) || (sIndex == 18) || (sIndex == 23)) {
      if (String->Buffer[sIndex] != '-') {
        return STATUS_INVALID_PARAMETER;
      }
      sIndex++;
      continue;
    }

    char1 = String->Buffer[sIndex];
    char2 = String->Buffer[sIndex + 1];

    if ((char1 >= '0') && (char1 <= '9')) {
      char1 -= '0';
    } else if ((char1 >= 'a') && (char1 <= 'f')) {
      char1 = (char1 - 'a') + 10;
    } else if ((char1 >= 'A') && (char1 <= 'F')) {
      char1 = (char1 - 'A') + 10;
    } else {
      return STATUS_INVALID_PARAMETER;
    }
    if ((char2 >= '0') && (char2 <= '9')) {
      char2 -= '0';
    } else if ((char2 >= 'a') && (char2 <= 'f')) {
      char2 = (char2 - 'a') + 10;
    } else if ((char2 >= 'A') && (char2 <= 'F')) {
      char2 = (char2 - 'A') + 10;
    } else {
      return STATUS_INVALID_PARAMETER;
    }

    value = ((char1 & 0xF) << 4) | (char2 & 0xF);

    //
    // Populate GUID structure.
    //
    switch (gIndex) {
      //
      // First dword needs to be little endian.
      //
      case 0:
        Guid->Bytes[3] = value;
        break;
      case 1:
        Guid->Bytes[2] = value;
        break;
      case 2:
        Guid->Bytes[1] = value;
        break;
      case 3:
        Guid->Bytes[0] = value;
        break;

      //
      // Second and third words need to be little endian.
      //
      case 4:
      case 6:
        Guid->Bytes[gIndex + 1] = value;
        break;
      case 5:
      case 7:
        Guid->Bytes[gIndex - 1] = value;
        break;

      default:
        Guid->Bytes[gIndex] = value;
        break;
    }

    gIndex++;
    sIndex += 2;
  }

  return STATUS_SUCCESS;
}
