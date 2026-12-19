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

#include <core/LogWriter.h>
#include <core/string.h>

#include "clipboardhtml.h"

#if defined(WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include "cocoa.h"
#else
#include <sys/select.h>
#include <sys/time.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <FL/x.H>
#endif

static core::LogWriter vlog("ClipboardHTML");

// Upper limit for the HTML version; a large spreadsheet range is a few
// megabytes, anything beyond is left to the plain text
static const size_t maxHTMLSize = 32 * 1024 * 1024;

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

#if defined(WIN32)

static UINT cf_html()
{
  static UINT format = 0;
  if (format == 0)
    format = RegisterClipboardFormatA("HTML Format");
  return format;
}

static bool open_clipboard()
{
  // Another application might hold the clipboard for a short moment
  for (int i = 0; i < 10; i++) {
    if (OpenClipboard(nullptr))
      return true;
    Sleep(10);
  }
  return false;
}

bool clipboard_has_html()
{
  return IsClipboardFormatAvailable(cf_html());
}

bool clipboard_get_html(std::string* html)
{
  HANDLE handle;
  const char* data;
  size_t len;
  bool ok;

  if (!IsClipboardFormatAvailable(cf_html()))
    return false;

  if (!open_clipboard()) {
    vlog.debug("Could not open the clipboard");
    return false;
  }

  ok = false;
  handle = GetClipboardData(cf_html());
  if (handle != nullptr) {
    data = (const char*)GlobalLock(handle);
    if (data != nullptr) {
      len = GlobalSize(handle);
      if (len > maxHTMLSize)
        vlog.debug("HTML clipboard too large (%d bytes)", (int)len);
      else
        ok = clipboard_extract_cf_html(data, len, html);
      GlobalUnlock(handle);
    }
  }

  CloseClipboard();

  if (ok && !core::isValidUTF8(html->data(), html->size())) {
    vlog.debug("Invalid UTF-8 in HTML clipboard");
    ok = false;
  }

  return ok;
}

#elif defined(__APPLE__)

bool clipboard_has_html()
{
  return cocoa_clipboard_has_html();
}

bool clipboard_get_html(std::string* html)
{
  if (!cocoa_clipboard_get_html(html))
    return false;
  if (html->size() > maxHTMLSize)
    return false;
  return core::isValidUTF8(html->data(), html->size());
}

#else

// Reading a selection is asynchronous in X11. The viewer only needs
// the HTML at the moment the server asks for the clipboard, so it is
// fetched here synchronously through a private window, whose events
// FLTK never sees.

static const int selectionTimeout = 1000; // ms

static Window selection_window()
{
  static Window win = None;

  if (win == None) {
    XSetWindowAttributes attr;

    attr.event_mask = PropertyChangeMask;
    win = XCreateWindow(fl_display, DefaultRootWindow(fl_display),
                        -1, -1, 1, 1, 0, CopyFromParent, InputOnly,
                        nullptr /* CopyFromParent */, CWEventMask, &attr);
  }

  return win;
}

static long elapsed_ms(const struct timeval* start)
{
  struct timeval now;
  gettimeofday(&now, nullptr);
  return (now.tv_sec - start->tv_sec) * 1000 +
         (now.tv_usec - start->tv_usec) / 1000;
}

static bool wait_for_event(Window win, int type, XEvent* ev,
                           const struct timeval* start)
{
  while (elapsed_ms(start) < selectionTimeout) {
    fd_set fds;
    struct timeval tv;

    if (XCheckTypedWindowEvent(fl_display, win, type, ev))
      return true;

    FD_ZERO(&fds);
    FD_SET(ConnectionNumber(fl_display), &fds);
    tv.tv_sec = 0;
    tv.tv_usec = 10 * 1000;
    select(ConnectionNumber(fl_display) + 1, &fds, nullptr, nullptr, &tv);
    // Pull new events into the Xlib queue without handling them
    XEventsQueued(fl_display, QueuedAfterReading);
  }

  return false;
}

static bool read_property(Window win, Atom property, Atom* type,
                          int* format, std::string* data)
{
  unsigned long offset, nitems, remaining;
  unsigned char* buf;
  int fmt;
  Atom t;

  data->clear();
  offset = 0;
  do {
    if (XGetWindowProperty(fl_display, win, property, offset / 4,
                           1024 * 1024, False, AnyPropertyType,
                           &t, &fmt, &nitems, &remaining,
                           &buf) != Success)
      return false;

    if (t == None) {
      XFree(buf);
      return false;
    }

    // Format 32 items are longs in memory but 4 bytes on the wire
    size_t bytes = nitems * (fmt == 32 ? sizeof(long) : fmt / 8);
    data->append((const char*)buf, bytes);
    offset += nitems * (fmt / 8);
    XFree(buf);

    if (data->size() > maxHTMLSize)
      return false;
  } while (remaining > 0);

  XDeleteProperty(fl_display, win, property);

  *type = t;
  *format = fmt;
  return true;
}

static bool get_selection(Atom target, std::string* data, Atom* type)
{
  Atom clipboard, property, incr;
  Window win;
  XEvent ev;
  struct timeval start;
  int format;

  clipboard = XInternAtom(fl_display, "CLIPBOARD", False);
  property = XInternAtom(fl_display, "TIGERVNC_CLIPBOARD_HTML", False);
  incr = XInternAtom(fl_display, "INCR", False);

  if (XGetSelectionOwner(fl_display, clipboard) == None)
    return false;

  win = selection_window();
  XDeleteProperty(fl_display, win, property);
  XConvertSelection(fl_display, clipboard, target, property, win,
                    CurrentTime);
  XFlush(fl_display);

  gettimeofday(&start, nullptr);

  if (!wait_for_event(win, SelectionNotify, &ev, &start)) {
    vlog.debug("Timeout waiting for the clipboard owner");
    return false;
  }
  if (ev.xselection.property == None)
    return false;

  if (!read_property(win, property, type, &format, data))
    return false;

  if (*type != incr)
    return true;

  // Large data comes in chunks (ICCCM INCR); the property was
  // deleted by read_property() which starts the transfer
  data->clear();
  while (true) {
    std::string chunk;
    Atom ctype;

    do {
      if (!wait_for_event(win, PropertyNotify, &ev, &start)) {
        vlog.debug("Timeout during incremental clipboard transfer");
        return false;
      }
    } while (ev.xproperty.atom != property ||
             ev.xproperty.state != PropertyNewValue);

    if (!read_property(win, property, &ctype, &format, &chunk))
      return false;
    if (chunk.empty())
      break;

    *type = ctype;
    data->append(chunk);
    if (data->size() > maxHTMLSize)
      return false;
  }

  return true;
}

static Atom text_html()
{
  return XInternAtom(fl_display, "text/html", False);
}

bool clipboard_has_html()
{
  std::string data;
  Atom type;

  if (!get_selection(XInternAtom(fl_display, "TARGETS", False),
                     &data, &type))
    return false;
  if (type != XA_ATOM)
    return false;

  // read_property() keeps format 32 items as longs
  const long* atoms = (const long*)data.data();
  size_t count = data.size() / sizeof(long);
  for (size_t i = 0; i < count; i++) {
    if ((Atom)atoms[i] == text_html())
      return true;
  }

  return false;
}

bool clipboard_get_html(std::string* html)
{
  std::string data;
  Atom type;

  if (!get_selection(text_html(), &data, &type))
    return false;

  // Some applications (e.g. Firefox) put UTF-16 with a byte order mark
  if (data.size() >= 2 && (unsigned char)data[0] == 0xff &&
      (unsigned char)data[1] == 0xfe) {
    std::wstring wide;
    for (size_t i = 2; i + 1 < data.size(); i += 2) {
      wide.push_back((wchar_t)((unsigned char)data[i] |
                               ((unsigned char)data[i + 1] << 8)));
    }
    data = core::utf16ToUTF8(wide.c_str(), wide.size());
  }

  size_t nul = data.find('\0');
  if (nul != std::string::npos)
    data.resize(nul);

  if (data.empty() || !core::isValidUTF8(data.data(), data.size()))
    return false;

  *html = data;
  return true;
}

#endif
