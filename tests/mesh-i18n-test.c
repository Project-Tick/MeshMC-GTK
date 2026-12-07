#include <locale.h>

#include "mesh-file-system.h"
#include "mesh-i18n.h"

static const gchar *catalog;

static void
messages (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp ("meshmc-i18n-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *locale_file = g_build_filename (directory, "tr", "LC_MESSAGES", "meshmc.mo", NULL);
  g_autoptr (GBytes) contents = mesh_fs_read (catalog, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_fs_write (locale_file, contents, &error));
  g_assert_no_error (error);
  mesh_i18n_init (directory);
  g_assert_cmpstr (_ ("Missing test message"), ==, "Missing test message");
  g_assert_cmpstr (C_ ("Unknown context", "Open"), ==, "Open");

  const gchar *locale = setlocale (LC_CTYPE, NULL);
  if (g_str_equal (locale, "C") || g_str_has_prefix (locale, "C.") || g_str_equal (locale, "POSIX"))
    g_test_skip ("The system has no locale that enables Gettext language overrides");
  else
    {
      g_assert_cmpstr (_ ("Open"), ==, "Aç");
      g_assert_cmpstr (C_ ("door", "Open"), ==, "Açık");
      g_assert_cmpstr (g_dngettext (GETTEXT_PACKAGE, "%u file", "%u files", 1), ==, "%u dosya");
      g_assert_cmpstr (g_dngettext (GETTEXT_PACKAGE, "%u file", "%u files", 2), ==, "Dosya: %u");
      g_autofree gchar *formatted = mesh_format (C_ ("i18n-test", "Text %1 %2"), (const gchar *const[]){ "A", "B", NULL });
      g_assert_cmpstr (formatted, ==, "B ve A");
    }

  g_assert_true (mesh_fs_remove (directory, &error));
  g_assert_no_error (error);
}

gint
main (gint argc, gchar **argv)
{
  if (!setlocale (LC_ALL, ""))
#ifdef G_OS_WIN32
    g_setenv ("LC_ALL", "en-US.UTF-8", TRUE);
#else
    g_setenv ("LC_ALL", "C.UTF-8", TRUE);
#endif
  g_test_init (&argc, &argv, NULL);
  g_assert_cmpint (argc, ==, 2);
  catalog = argv[1];
  g_test_add_func ("/i18n/compiled-catalog", messages);
  return g_test_run ();
}
