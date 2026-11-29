#include "ParseUtils.h"

gchar *
mesh_minecraft_format_timestamp (GDateTime *time)
{
  return g_date_time_format (time, "%Y-%m-%dT%H:%M:%S%:z");
}
