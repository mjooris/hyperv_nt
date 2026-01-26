//
// ntcompat.h
// Definitions backported from newer DDK/WDKs.
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_NT_COMPAT_
#define _HV_NT_COMPAT_

#define BitTest _bittest
#define BitTestAndComplement _bittestandcomplement
#define BitTestAndSet _bittestandset
#define BitTestAndReset _bittestandreset
#define InterlockedBitTestAndSet _interlockedbittestandset
#define InterlockedBitTestAndSetAcquire _interlockedbittestandset
#define InterlockedBitTestAndSetRelease _interlockedbittestandset
#define InterlockedBitTestAndSetNoFence _interlockedbittestandset
#define InterlockedBitTestAndReset _interlockedbittestandreset
#define InterlockedBitTestAndResetAcquire _interlockedbittestandreset
#define InterlockedBitTestAndResetRelease _interlockedbittestandreset
#define InterlockedBitTestAndResetNoFence _interlockedbittestandreset

_Must_inspect_result_
BOOLEAN
_bittest (
  _In_reads_bytes_((Offset/8)+1) LONG const *Base,
  _In_range_(>=,0) LONG Offset
  );

BOOLEAN
_bittestandcomplement (
  _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
  _In_range_(>=,0) LONG Offset
  );

BOOLEAN
_bittestandset (
  _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
  _In_range_(>=,0) LONG Offset
  );

BOOLEAN
_bittestandreset (
  _Inout_updates_bytes_((Offset/8)+1) LONG *Base,
  _In_range_(>=,0) LONG Offset
  );

BOOLEAN
_interlockedbittestandset (
  _Inout_updates_bytes_((Offset/8)+1) _Interlocked_operand_ LONG volatile *Base,
  _In_range_(>=,0) LONG Offset
  );

BOOLEAN
_interlockedbittestandreset (
  _Inout_updates_bytes_((Offset/8)+1) _Interlocked_operand_ LONG volatile *Base,
  _In_range_(>=,0) LONG Offset
  );

__inline
VOID
MemoryBarrier(
  VOID
  )
{
  LONG Barrier;
  __asm {
    xchg Barrier, eax
  }
}

typedef ULONG PFN_NUMBER, *PPFN_NUMBER;

#define MmGetMdlPfnArray(Mdl) ((PPFN_NUMBER)(Mdl + 1))

#endif
