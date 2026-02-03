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

BOOLEAN
_bittest (
  LONG const *Base,
  LONG Offset
  );

BOOLEAN
_bittestandcomplement (
  LONG *Base,
  LONG Offset
  );

BOOLEAN
_bittestandset (
  LONG *Base,
  LONG Offset
  );

BOOLEAN
_bittestandreset (
  LONG *Base,
  LONG Offset
  );

BOOLEAN
_interlockedbittestandset (
  LONG volatile *Base,
  LONG Offset
  );

BOOLEAN
_interlockedbittestandreset (
  LONG volatile *Base,
  LONG Offset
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

#ifndef MmGetMdlByteOffset
#define MmGetMdlByteOffset(Mdl)  ((Mdl)->ByteOffset)
#endif

#endif
