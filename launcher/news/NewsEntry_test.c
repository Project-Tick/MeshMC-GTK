#include "NewsEntry.h"
#include <string.h>

static GPtrArray *parse(const gchar *xml, GError **error)
{
    g_autoptr(GBytes) bytes = g_bytes_new_static(xml, strlen(xml));
    return mesh_news_parse_feed(bytes, error);
}

static void rss(void)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) items = parse(
        "<?xml version=\"1.0\"?><rss xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><channel>"
        "<item><title>A &amp; B</title><description><![CDATA[**Hi** <em>there</em>]]></description>"
        "<dc:creator>MeshMC</dc:creator><link>https://example.org/news</link>"
        "<pubDate>Fri, 25 Nov 2022 21:30:01 +0200</pubDate></item></channel></rss>", &error);
    g_assert_no_error(error);
    g_assert_cmpuint(items->len, ==, 1);
    MeshNewsEntry *entry = items->pdata[0];
    g_assert_cmpstr(mesh_news_entry_title(entry), ==, "A & B");
    g_assert_cmpstr(mesh_news_entry_content(entry), ==, "**Hi** <em>there</em>");
    g_assert_cmpstr(mesh_news_entry_author(entry), ==, "MeshMC");
    g_assert_cmpstr(mesh_news_entry_link(entry), ==, "https://example.org/news");
    g_autoptr(GDateTime) utc = g_date_time_to_utc(mesh_news_entry_date(entry));
    g_assert_cmpint(g_date_time_get_hour(utc), ==, 19);
}
static void atom(void)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) items = parse(
        "<feed xmlns=\"http://www.w3.org/2005/Atom\"><entry><title>New version</title>"
        "<link rel=\"self\" href=\"https://example.org/feed\"/><link href=\"https://example.org/post\"/>"
        "<summary>Short</summary><content>Full</content><author><name>Developer</name></author>"
        "<published>2026-11-27T19:30:01Z</published></entry></feed>", &error);
    g_assert_no_error(error);
    g_assert_cmpuint(items->len, ==, 1);
    MeshNewsEntry *entry = items->pdata[0];
    g_assert_cmpstr(mesh_news_entry_content(entry), ==, "Full");
    g_assert_cmpstr(mesh_news_entry_link(entry), ==, "https://example.org/post");
    g_assert_cmpstr(mesh_news_entry_author(entry), ==, "Developer");
    g_assert_nonnull(mesh_news_entry_date(entry));
}
static void invalid(void)
{
    g_autoptr(GError) error = NULL;
    g_assert_null(parse("<html/>", &error));
    g_assert_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT);
    g_clear_error(&error);
    g_assert_null(parse("<rss><item></rss>", &error));
    g_assert_error(error, G_MARKUP_ERROR, G_MARKUP_ERROR_PARSE);
}
int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/news/rss", rss);
    g_test_add_func("/news/atom", atom);
    g_test_add_func("/news/invalid", invalid);
    return g_test_run();
}
