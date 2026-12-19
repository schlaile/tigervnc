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

#include <stdio.h>

#include <string>

#include <gtest/gtest.h>

#include "cfhtml.h"

#define CF_HTML_HEADER "Version:0.9\r\n" \
                       "StartHTML:%010d\r\n" \
                       "EndHTML:%010d\r\n" \
                       "StartFragment:%010d\r\n" \
                       "EndFragment:%010d\r\n"

// Builds "HTML Format" data with correct offsets around the given
// document, as Windows applications do
static std::string make_cf_html(const std::string& before,
                                const std::string& fragment,
                                const std::string& after,
                                bool noStartHTML = false)
{
  char header[256];
  int len, startHTML, endHTML, startFragment, endFragment;

  len = snprintf(header, sizeof(header), CF_HTML_HEADER, 0, 0, 0, 0);
  startHTML = len;
  startFragment = startHTML + before.size();
  endFragment = startFragment + fragment.size();
  endHTML = endFragment + after.size();
  snprintf(header, sizeof(header), CF_HTML_HEADER,
           noStartHTML ? -1 : startHTML, noStartHTML ? -1 : endHTML,
           startFragment, endFragment);

  return std::string(header) + before + fragment + after;
}

TEST(CFHTML, wholeDocument)
{
  // As Excel puts it, with x:num for the raw value
  std::string before = "<html><body><table><!--StartFragment-->";
  std::string fragment = "<tr><td x:num=\"1299\">1.299,00 \xe2\x82\xac</td></tr>";
  std::string after = "<!--EndFragment--></table></body></html>";
  std::string data = make_cf_html(before, fragment, after);
  std::string html;

  ASSERT_TRUE(clipboard_extract_cf_html(data.data(), data.size(), &html));
  EXPECT_EQ(html, before + fragment + after);
}

TEST(CFHTML, onlyFragment)
{
  std::string fragment = "<table><tr><td sdval=\"12.5\">12,50</td></tr></table>";
  std::string data = make_cf_html("", fragment, "", true);
  std::string html;

  ASSERT_TRUE(clipboard_extract_cf_html(data.data(), data.size(), &html));
  EXPECT_EQ(html, fragment);
}

TEST(CFHTML, trailingNul)
{
  std::string doc = "<html><body>x</body></html>";
  std::string data = make_cf_html(doc, "", "");
  std::string html;

  // GlobalSize() is often larger than the data, with NULs after it
  data.append(16, '\0');

  ASSERT_TRUE(clipboard_extract_cf_html(data.data(), data.size(), &html));
  EXPECT_EQ(html, doc);
}

TEST(CFHTML, endPastData)
{
  std::string doc = "<html><body>x</body></html>";
  std::string data = make_cf_html(doc, "", "");
  std::string html;

  // Offsets that point past the data are cut to the data
  data.resize(data.size() - 7);

  ASSERT_TRUE(clipboard_extract_cf_html(data.data(), data.size(), &html));
  EXPECT_EQ(html, doc.substr(0, doc.size() - 7));
}

TEST(CFHTML, invalid)
{
  std::string html;
  std::string noHeader = "<html><body>StartHTML:0</body></html>";
  std::string badOffset = "Version:0.9\r\nStartHTML:9999\r\nEndHTML:10000\r\n";

  EXPECT_FALSE(clipboard_extract_cf_html("", 0, &html));
  EXPECT_FALSE(clipboard_extract_cf_html(noHeader.data(), noHeader.size(),
                                         &html));
  EXPECT_FALSE(clipboard_extract_cf_html(badOffset.data(), badOffset.size(),
                                         &html));
}
