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

#ifndef __CLIPBOARDHTML_H__
#define __CLIPBOARDHTML_H__

#include <string>

// FLTK only knows plain text and images on the clipboard, so the HTML
// version (which spreadsheets fill with the raw cell values) is read
// directly from the system clipboard. Only the clipboard is supported,
// not the X11 PRIMARY selection.

// clipboard_has_html() returns whether the system clipboard currently
// has an HTML version.
bool clipboard_has_html();

// clipboard_get_html() fetches the HTML version of the system clipboard
// as a UTF-8 HTML document. Returns false if there is none.
bool clipboard_get_html(std::string* html);

// clipboard_extract_cf_html() returns the HTML part of the Windows
// "HTML Format" clipboard data (the part after its offset header).
// Exposed for tests.
bool clipboard_extract_cf_html(const char* data, size_t len,
                               std::string* html);

#endif
