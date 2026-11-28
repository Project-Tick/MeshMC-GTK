#include "Json.h"

static JsonNode *parse(const gchar *text)
{
    g_autoptr(GBytes) bytes = g_bytes_new_static(text, strlen(text));
    g_autoptr(GError) error = NULL;
    JsonNode *node = mesh_json_parse(bytes, TRUE, &error);
    g_assert_no_error(error);
    g_assert_nonnull(node);
    return node;
}

static void strict_documents(void)
{
    const gchar *invalid[] = {"", "q", "null", "42", "\357\273\277{}", "{\"a\":\"\377\"}", "{} {}",
                              "{\"a\":\"\\u0000\"}", "{\"a\":1,}"};
    for (guint i = 0; i < G_N_ELEMENTS(invalid); ++i)
    {
        g_autoptr(GError) error = NULL;
        g_autoptr(GBytes) bytes = g_bytes_new_static(invalid[i], strlen(invalid[i]));
        g_autoptr(JsonNode) rejected = mesh_json_parse(bytes, TRUE, &error);
        g_assert_null(rejected);
        g_assert_nonnull(error);
    }
    g_autoptr(JsonNode) node = parse("{\"a\":\"é\",\"b\":null}");
    JsonObject *object = json_node_get_object(node);
    const gchar *all[] = {"a", "b", NULL};
    const gchar *some[] = {"a", NULL};
    const gchar *missing[] = {"a", "c", NULL};
    g_assert_cmpstr(mesh_json_require_string(json_object_get_member(object, "a"), "a", NULL), ==, "é");
    g_assert_true(mesh_json_require_keys(object, all, TRUE, NULL));
    g_assert_true(mesh_json_require_keys(object, some, FALSE, NULL));
    g_assert_false(mesh_json_require_keys(object, some, TRUE, NULL));
    g_assert_false(mesh_json_require_keys(object, missing, FALSE, NULL));
}

static void binary_documents(void)
{
    /* Qt 5.6.3 output for {"nested":[-24,true,{}],"version":"1.20"}. */
    const gchar fixture[] =
        "71626a73010000005c00000005000000540000001403000006006e657374656424000000"
        "06000000180000000c00000001000000000000000afdffff21000000850100009b090000"
        "070076657273696f6e0000000400312e323000000c0000003c000000";
    g_autoptr(JsonNode) hex = json_node_init_string(json_node_alloc(), fixture);
    g_autoptr(GError) error = NULL;
    g_autoptr(GBytes) bytes = mesh_json_require_hex(hex, "fixture", sizeof(fixture) / 2, &error);
    g_assert_no_error(error);
    g_autoptr(JsonNode) file = mesh_json_parse(bytes, FALSE, &error);
    g_assert_no_error(error);
    g_autoptr(JsonNode) rejected = mesh_json_parse(bytes, TRUE, NULL);
    g_assert_null(rejected);
    JsonObject *root = json_node_get_object(file);
    g_assert_cmpstr(json_object_get_string_member(root, "version"), ==, "1.20");
    JsonArray *array = json_object_get_array_member(root, "nested");
    g_assert_cmpint(json_array_get_int_element(array, 0), ==, -24);
    g_assert_true(json_array_get_boolean_element(array, 1));
    g_assert_cmpuint(json_object_get_size(json_array_get_object_element(array, 2)), ==, 0);

    g_autoptr(GBytes) binary = mesh_json_to_binary(file, &error);
    g_assert_no_error(error);
    g_autoptr(JsonNode) decoded = mesh_json_parse(binary, FALSE, &error);
    g_assert_no_error(error);
    JsonObject *decoded_object = json_node_get_object(decoded);
    g_assert_cmpstr(json_object_get_string_member(decoded_object, "version"), ==, "1.20");
    g_assert_cmpint(json_array_get_int_element(json_object_get_array_member(decoded_object, "nested"), 0), ==, -24);
}

static void validation(void)
{
    g_autoptr(JsonNode) inputs = parse("[0,10,1.5,9007199254740992,\"00ff\",\"00FF\",\"2026-11-01T12:34:56Z\","
                                       "\"2026-11-01T12:34:56+00:00\",\"https://example.com/a\",\"\","
                                       "\"a%2\",\"10.13\",\"10.013\"]");
    JsonArray *array = json_node_get_array(inputs);
    gint64 value;
    g_assert_true(mesh_json_require_integer(json_array_get_element(array, 0), NULL, 0, 10, &value, NULL));
    g_assert_cmpint(value, ==, 0);
    g_assert_true(mesh_json_require_integer(json_array_get_element(array, 1), NULL, 0, 10, &value, NULL));
    g_assert_cmpint(value, ==, 10);
    g_assert_false(mesh_json_require_integer(json_array_get_element(array, 2), NULL, 0, 10, &value, NULL));
    g_assert_false(mesh_json_require_integer(json_array_get_element(array, 3), NULL, 0, G_MAXINT64, &value, NULL));
    g_autoptr(GBytes) hex = mesh_json_require_hex(json_array_get_element(array, 4), NULL, 2, NULL);
    g_assert_nonnull(hex);
    g_autoptr(GBytes) wrong_hex = mesh_json_require_hex(json_array_get_element(array, 5), NULL, 2, NULL);
    g_assert_null(wrong_hex);
    g_autoptr(GDateTime) time = mesh_json_require_time(json_array_get_element(array, 6), NULL, TRUE, NULL);
    g_assert_nonnull(time);
    g_autoptr(GDateTime) wrong_time = mesh_json_require_time(json_array_get_element(array, 7), NULL, TRUE, NULL);
    g_assert_null(wrong_time);
    g_assert_nonnull(mesh_json_require_url(json_array_get_element(array, 8), NULL, NULL));
    g_assert_null(mesh_json_require_url(json_array_get_element(array, 9), NULL, NULL));
    g_assert_null(mesh_json_require_url(json_array_get_element(array, 10), NULL, NULL));
    const gchar *version = "(0|[1-9][0-9]*)(\\.(0|[1-9][0-9]*))*";
    g_assert_nonnull(mesh_json_require_matching(json_array_get_element(array, 11), NULL, version, NULL));
    g_assert_null(mesh_json_require_matching(json_array_get_element(array, 12), NULL, version, NULL));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/json/strict-documents", strict_documents);
    g_test_add_func("/json/binary-documents", binary_documents);
    g_test_add_func("/json/validation", validation);
    return g_test_run();
}
