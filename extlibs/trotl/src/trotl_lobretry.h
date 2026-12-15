// Copyright (c) 2026 Mark Williams

/*

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
  modification, are permitted provided that the following conditions are met:

  * Redistributions of source code must retain the above copyright
	notice, this list of conditions and the following disclaimer.
  * Redistributions in binary form must reproduce the above copyright
	notice, this list of conditions and the following disclaimer in
	the documentation and/or other materials provided with the
	distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
  POSSIBILITY OF SUCH DAMAGE.

*/

/*
 * Retry and cleanup rules for LOB calls, apart from OCI so that they can be
 * tested with made-up results (tests/lobretrytest.cpp).
 */

#ifndef TROTL_LOBRETRY_H_
#define TROTL_LOBRETRY_H_

namespace trotl
{
namespace lobretry
{

// 50 calls 100 ms apart: about five seconds
const int Tries = 50;

// OCI_SUCCESS or OCI_SUCCESS_WITH_INFO
inline bool succeeded(int res)
{
	return res == 0 || res == 1;
}

// Repeats call() while it fails with the Oracle error `busy` (ORA-03127,
// ORA-24804: another operation on the session is still active), at most
// Tries times. Returns the last result; any other failure, or one whose
// error code cannot be read, is returned at once for the caller to report.
//   call():            the OCI result
//   errorCode(int &):  false when no diagnostic record could be read
//   pause():           waits before the next call
template<typename Call, typename ErrorCode, typename Pause>
int whileBusy(int busy, Call call, ErrorCode errorCode, Pause pause)
{
	for (int attempt = 1;; ++attempt)
	{
		const int res = call();
		if (succeeded(res))
			return res;
		int code = 0;
		if (attempt >= Tries || !errorCode(code) || code != busy)
			return res;
		pause();
	}
}

// For destructors: frees a LOB locator without throwing. The session may be
// gone, in which case the server has freed its temporary LOBs already.
template<typename IsTemporary, typename FreeTemporary, typename FreeDescriptor>
void release(IsTemporary isTemporary, FreeTemporary freeTemporary, FreeDescriptor freeDescriptor) noexcept
{
	try
	{
		if (isTemporary())
			freeTemporary();
	}
	catch (...)
	{
	}
	try
	{
		freeDescriptor();
	}
	catch (...)
	{
	}
}

}
}

#endif
