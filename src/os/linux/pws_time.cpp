/*
* Copyright (c) 2003-2015 Rony Shapiro <ronys@users.sourceforge.net>.
* All rights reserved. Use of the code is allowed under the
* Artistic License 2.0 terms, as specified in the LICENSE file
* distributed with this code, or available from
* http://www.opensource.org/licenses/artistic-license-2.0.php
*/

/**
 * \file Linux-specific implementation of some time related functionality
 */

#include "pws_time.h"
#include "../utf8conv.h"

#include <algorithm>
#include <ctime>

struct tm *gmtime64_r(const __time64_t *timep, struct tm *result)
{
  return gmtime_r(reinterpret_cast<const time_t *>(timep), result);
}

int pws_os::asctime(TCHAR *s, size_t max_len, tm const *t)
{
  if (s == nullptr || max_len == 0 || t == nullptr) {
    return -1;
  }
  char cbuf[32];
  if (std::strftime(cbuf, sizeof(cbuf), "%a %b %e %H:%M:%S %Y\n", t) == 0) {
    s[0] = L'\0';
    return -1;
  }
  const std::wstring wstr = pws_os::towc(cbuf);
  const size_t copy_len = std::min(wstr.size(), max_len - 1);
  std::copy_n(wstr.begin(), copy_len, s);
  s[copy_len] = L'\0';
  return 0;
}
