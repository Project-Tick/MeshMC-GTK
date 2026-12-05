#include "mesh-json.h"
#include "mesh-parse-utils.h"

static void
timestamp_round_trip (void)
{
  static const gchar *const times[] = {
    "2016-02-29T13:49:54+01:00",
    "2016-02-26T15:21:11+00:01",
    "2016-02-24T15:52:36+01:13",
    "2016-02-18T17:41:00+00:00",
    "2016-02-17T15:23:19+00:00",
    "2016-02-16T15:22:39+09:22",
    "2016-02-10T15:06:41+00:00",
    "2016-02-04T15:28:02-05:33"
  };
  for (guint i = 0; i < G_N_ELEMENTS (times); ++i)
    {
      g_autoptr (JsonNode) node = json_node_init_string (json_node_alloc (), times[i]);
      g_autoptr (GDateTime) parsed = mesh_json_require_time (node, "time", FALSE, NULL);
      g_assert_nonnull (parsed);
      g_autofree gchar *formatted = mesh_minecraft_format_timestamp (parsed);
      g_assert_cmpstr (formatted, ==, times[i]);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/minecraft/timestamp-round-trip", timestamp_round_trip);
  return g_test_run ();
}
