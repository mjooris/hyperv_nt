//
// ntcompat.h
// Definitions backported from newer DDK/WDKs.
//
// Copyright © 2026 John Davis. All rights reserved.
//

#ifndef _HV_NT_COMPAT_
#define _HV_NT_COMPAT_


typedef ULONG PFN_NUMBER, *PPFN_NUMBER;

#define MmGetMdlPfnArray(Mdl) ((PPFN_NUMBER)(Mdl + 1))

#endif
