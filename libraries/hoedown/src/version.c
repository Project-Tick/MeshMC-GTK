#include "hoedown/version.h"

void
hoedown_version (gint *major, gint *minor, gint *revision)
{
  *major = HOEDOWN_VERSION_MAJOR;
  *minor = HOEDOWN_VERSION_MINOR;
  *revision = HOEDOWN_VERSION_REVISION;
}
