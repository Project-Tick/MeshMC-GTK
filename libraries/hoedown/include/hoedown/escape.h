/* escape.h - escape utilities */

#pragma once

#include "buffer.h"

#ifdef __cplusplus
extern "C"
{
#endif

  /*************
   * FUNCTIONS *
   *************/

  /* hoedown_escape_href: escape (part of) a URL inside HTML */
  void hoedown_escape_href (hoedown_buffer *ob, const uint8_t *data, size_t size);

  /* hoedown_escape_html: escape HTML */
  void hoedown_escape_html (hoedown_buffer *ob, const uint8_t *data, size_t size, int secure);

#ifdef __cplusplus
}
#endif
