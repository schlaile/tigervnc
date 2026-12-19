/* Copyright 2026 Peter Schlaile
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "cfhtml.h"

static bool get_header_value(const char* data, size_t len,
                             const char* name, long* value)
{
  const char* end = data + len;
  size_t nlen = strlen(name);

  for (const char* p = data; p + nlen < end; p++) {
    // The header ends where the HTML starts
    if (*p == '<')
      return false;
    if ((p == data || p[-1] == '\n') && strncmp(p, name, nlen) == 0 &&
        p[nlen] == ':') {
      char* stop;
      std::string num(p + nlen + 1,
                      std::min((size_t)(end - (p + nlen + 1)), (size_t)20));
      *value = strtol(num.c_str(), &stop, 10);
      return stop != num.c_str();
    }
  }

  return false;
}

bool clipboard_extract_cf_html(const char* data, size_t len,
                               std::string* html)
{
  long start, stop;

  // Prefer the whole document, as consumers on the other side expect
  // one, but StartHTML may be -1 (only a fragment is given)
  if (!get_header_value(data, len, "StartHTML", &start) ||
      !get_header_value(data, len, "EndHTML", &stop) ||
      start < 0 || stop < 0) {
    if (!get_header_value(data, len, "StartFragment", &start) ||
        !get_header_value(data, len, "EndFragment", &stop))
      return false;
  }

  // EndHTML is sometimes past the data or zero; then use all of it
  if ((size_t)stop > len || stop <= start)
    stop = len;
  if (start < 0 || (size_t)start >= len)
    return false;

  html->assign(data + start, stop - start);

  // Some applications include the terminating NUL in the offsets
  size_t nul = html->find('\0');
  if (nul != std::string::npos)
    html->resize(nul);

  return !html->empty();
}
