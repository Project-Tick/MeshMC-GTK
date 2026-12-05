#include "mesh-po-translator.h"

#include <string.h>

#include "mesh-file-system.h"

struct _MeshPoCatalog
{
  gatomicrefcount refs;
  GHashTable *messages;
  GHashTable *unambiguous;
  gchar *plural_rule;
  guint plural_count;
  MeshPoStatistics statistics;
};

typedef struct
{
  const gchar *cursor;
  guint64 n;
  guint depth;
  gboolean valid;
} Expression;

static gboolean
token (Expression *expr, const gchar *token)
{
  while (g_ascii_isspace (*expr->cursor))
    ++expr->cursor;
  if (!g_str_has_prefix (expr->cursor, token))
    return FALSE;
  expr->cursor += strlen (token);
  return TRUE;
}

static guint64 conditional (Expression *expr, gboolean evaluate);

static guint64
atom (Expression *expr, gboolean evaluate)
{
  if (++expr->depth > 64)
    {
      expr->valid = FALSE;
      --expr->depth;
      return 0;
    }
  guint64 result = 0;
  if (token (expr, "("))
    {
      result = conditional (expr, evaluate);
      if (!token (expr, ")"))
        expr->valid = FALSE;
    }
  else if (token (expr, "!"))
    result = !atom (expr, evaluate);
  else if (token (expr, "-"))
    result = 0 - atom (expr, evaluate);
  else if (token (expr, "+"))
    result = atom (expr, evaluate);
  else if (token (expr, "n"))
    result = expr->n;
  else if (g_ascii_isdigit (*expr->cursor))
    {
      gchar *end;
      result = g_ascii_strtoull (expr->cursor, &end, 10);
      expr->cursor = end;
    }
  else
    expr->valid = FALSE;
  --expr->depth;
  return result;
}

enum
{
  OR,
  AND,
  EQ,
  NE,
  LE,
  GE,
  LT,
  GT,
  ADD,
  SUB,
  MUL,
  DIV,
  MOD
};

static guint64
binary (Expression *expr, guint precedence, gboolean evaluate)
{
  const gchar *const operators[][5] = {
    { "||", NULL }, { "&&", NULL }, { "==", "!=", NULL }, { "<=", ">=", "<", ">", NULL }, { "+", "-", NULL }, { "*", "/", "%", NULL }
  };
  const guint first_operator[] = { OR, AND, EQ, LE, ADD, MUL };
  if (precedence == G_N_ELEMENTS (operators))
    return atom (expr, evaluate);
  guint64 value = binary (expr, precedence + 1, evaluate);
  while (expr->valid)
    {
      guint i = 0;
      while (operators[precedence][i] && !token (expr, operators[precedence][i]))
        ++i;
      if (!operators[precedence][i])
        break;
      const guint operation = first_operator[precedence] + i;
      const gboolean use_rhs = evaluate && (operation != OR || !value) && (operation != AND || value);
      const guint64 rhs = binary (expr, precedence + 1, use_rhs);
      if (!evaluate)
        continue;
      switch (operation)
        {
        case OR:
          value = value || rhs;
          break;
        case AND:
          value = value && rhs;
          break;
        case EQ:
          value = value == rhs;
          break;
        case NE:
          value = value != rhs;
          break;
        case LE:
          value = value <= rhs;
          break;
        case GE:
          value = value >= rhs;
          break;
        case LT:
          value = value < rhs;
          break;
        case GT:
          value = value > rhs;
          break;
        case ADD:
          value += rhs;
          break;
        case SUB:
          value -= rhs;
          break;
        case MUL:
          value *= rhs;
          break;
        case DIV:
        case MOD:
          if (!rhs)
            expr->valid = FALSE;
          else
            value = operation == DIV ? value / rhs : value % rhs;
          break;
        }
    }
  return value;
}

static guint64
conditional (Expression *expr, gboolean evaluate)
{
  const guint64 condition = binary (expr, 0, evaluate);
  if (!expr->valid || !token (expr, "?"))
    return condition;
  if (++expr->depth > 64)
    {
      expr->valid = FALSE;
      --expr->depth;
      return 0;
    }
  const guint64 yes = conditional (expr, evaluate && condition);
  if (!token (expr, ":"))
    expr->valid = FALSE;
  const guint64 no = conditional (expr, evaluate && !condition);
  --expr->depth;
  return condition ? yes : no;
}

static guint
plural_index (MeshPoCatalog *catalog, guint64 count)
{
  if (!catalog->plural_rule)
    return count != 1;
  Expression expr = { .cursor = catalog->plural_rule, .n = count, .valid = TRUE };
  const guint64 result = conditional (&expr, TRUE);
  return expr.valid && !*expr.cursor && result < catalog->plural_count ? result : 0;
}

static gboolean
append_quoted (GString *string, const gchar *text)
{
  while (g_ascii_isspace (*text))
    ++text;
  if (*text++ != '"')
    return FALSE;
  while (*text && *text != '"')
    {
      guint value = (guchar) *text++;
      if (value == '\\')
        {
          const gchar escape = *text++;
          switch (escape)
            {
            case 'a':
              value = '\a';
              break;
            case 'b':
              value = '\b';
              break;
            case 'f':
              value = '\f';
              break;
            case 'n':
              value = '\n';
              break;
            case 'r':
              value = '\r';
              break;
            case 't':
              value = '\t';
              break;
            case 'v':
              value = '\v';
              break;
            case '\\':
            case '"':
            case '\'':
            case '?':
              value = escape;
              break;
            default:
              if (escape == 'x')
                {
                  if (!g_ascii_isxdigit (*text))
                    return FALSE;
                  value = 0;
                  while (g_ascii_isxdigit (*text))
                    value = (value * 16 + g_ascii_xdigit_value (*text++)) & 255u;
                }
              else if (escape >= '0' && escape <= '7')
                {
                  value = escape - '0';
                  for (guint i = 0; i < 2 && *text >= '0' && *text <= '7'; ++i)
                    value = (value * 8 + (*text++ - '0')) & 255u;
                }
              else
                return FALSE;
            }
        }
      if (!value)
        return FALSE;
      g_string_append_c (string, value);
    }
  if (*text++ != '"')
    return FALSE;
  while (g_ascii_isspace (*text))
    ++text;
  return !*text;
}

typedef struct
{
  GString *context;
  GString *id;
  GString *plural;
  GPtrArray *forms;
  GString *active;
  gboolean fuzzy;
} Entry;

static void
free_string (gpointer data)
{
  if (data)
    g_string_free (data, TRUE);
}

static void
clear_entry (Entry *entry)
{
  free_string (entry->context);
  free_string (entry->id);
  free_string (entry->plural);
  g_clear_pointer (&entry->forms, g_ptr_array_unref);
  *entry = (Entry){ 0 };
}

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (Entry, clear_entry)

static void
read_header (MeshPoCatalog *catalog, const gchar *header)
{
  g_auto (GStrv) lines = g_strsplit (header, "\n", -1);
  for (gchar **line = lines; *line; ++line)
    {
      if (!g_str_has_prefix (*line, "Plural-Forms:"))
        continue;
      const gchar *count = strstr (*line, "nplurals=");
      const gchar *rule = strstr (*line, "plural=");
      if (!count || !rule)
        continue;
      const guint64 n = g_ascii_strtoull (count + strlen ("nplurals="), NULL, 10);
      rule += strlen ("plural=");
      const gchar *end = strchr (rule, ';');
      if (!end)
        end = rule + strlen (rule);
      if (n > 0 && n <= 32 && end - rule <= 512)
        {
          g_free (catalog->plural_rule);
          catalog->plural_rule = g_strstrip (g_strndup (rule, end - rule));
          catalog->plural_count = n;
        }
    }
}

static gchar *
message_key (const gchar *context, const gchar *id)
{
  const gsize length = context ? strlen (context) : 0;
  const gsize prefix = length && context[length - 1] == '|' ? length - 1 : length;
  GString *key = g_string_new (NULL);
  g_string_append_printf (key, "%" G_GSIZE_FORMAT ":", prefix);
  if (prefix)
    g_string_append_len (key, context, prefix);
  g_string_append (key, id);
  return g_string_free_and_steal (key);
}

static gboolean
commit (MeshPoCatalog *catalog, Entry *entry)
{
  if (!entry->id)
    return entry->context == NULL;
  if (!entry->forms || !entry->forms->len)
    return FALSE;
  GString *first = entry->forms->pdata[0];
  if (!entry->id->len)
    {
      if (first)
        read_header (catalog, first->str);
      return TRUE;
    }
  g_autoptr (GPtrArray) forms = g_ptr_array_new_with_free_func (g_free);
  gboolean translated = FALSE;
  for (guint i = 0; i < entry->forms->len; ++i)
    {
      const GString *form = entry->forms->pdata[i];
      if (form && !g_utf8_validate (form->str, form->len, NULL))
        return FALSE;
      translated |= form && form->len;
      g_ptr_array_add (forms, form && form->len ? g_strdup (form->str) : NULL);
    }
  if (!translated || entry->fuzzy)
    {
      if (translated)
        ++catalog->statistics.fuzzy;
      else
        ++catalog->statistics.untranslated;
      return TRUE;
    }
  ++catalog->statistics.translated;
  if (!g_utf8_validate (entry->id->str, entry->id->len, NULL) ||
      (entry->context && !g_utf8_validate (entry->context->str, entry->context->len, NULL)))
    return FALSE;
  const gchar *context = entry->context ? entry->context->str : NULL;
  const gchar *disambiguation = context ? strchr (context, '|') : NULL;
  if (disambiguation && disambiguation[1])
    {
      g_autofree gchar *base = g_strndup (context, disambiguation - context);
      g_autofree gchar *key = message_key (base, entry->id->str);
      if (!g_hash_table_contains (catalog->messages, key))
        g_hash_table_insert (catalog->messages, g_steal_pointer (&key), g_ptr_array_ref (forms));
    }
  g_hash_table_replace (catalog->messages, message_key (context, entry->id->str), g_ptr_array_ref (forms));
  const gchar *value = forms->pdata[0];
  if (value)
    {
      const gchar *previous = g_hash_table_lookup (catalog->unambiguous, entry->id->str);
      if (!previous || !g_str_equal (previous, value))
        g_hash_table_replace (catalog->unambiguous, g_strdup (entry->id->str), g_strdup (previous ? "" : value));
    }
  return TRUE;
}

static gboolean
next_entry (MeshPoCatalog *catalog, Entry *entry)
{
  if (!commit (catalog, entry))
    return FALSE;
  clear_entry (entry);
  return TRUE;
}

static gboolean
parse_line (MeshPoCatalog *catalog, Entry *entry, gchar *line)
{
  if (!*line || *line == '#')
    {
      if (entry->forms && !next_entry (catalog, entry))
        return FALSE;
      if (g_str_has_prefix (line, "#,"))
        {
          g_auto (GStrv) flags = g_strsplit (line + 2, ",", -1);
          for (gchar **flag = flags; *flag; ++flag)
            entry->fuzzy |= g_str_equal (g_strstrip (*flag), "fuzzy");
        }
      return TRUE;
    }
  if (*line == '"')
    return entry->active && append_quoted (entry->active, line);
  if (g_str_has_prefix (line, "msgctxt "))
    {
      if (entry->forms && !next_entry (catalog, entry))
        return FALSE;
      if (entry->id || entry->context)
        return FALSE;
      entry->active = entry->context = g_string_new (NULL);
      return append_quoted (entry->active, line + 8);
    }
  if (g_str_has_prefix (line, "msgid "))
    {
      if (entry->forms && !next_entry (catalog, entry))
        return FALSE;
      if (entry->id)
        return FALSE;
      entry->active = entry->id = g_string_new (NULL);
      return append_quoted (entry->active, line + 6);
    }
  if (g_str_has_prefix (line, "msgid_plural "))
    {
      if (!entry->id || entry->plural || entry->forms)
        return FALSE;
      entry->active = entry->plural = g_string_new (NULL);
      return append_quoted (entry->active, line + 13);
    }
  if (!entry->id || !g_str_has_prefix (line, "msgstr"))
    return FALSE;
  const gchar *quote = line + 6;
  guint64 index = 0;
  if (*quote == '[')
    {
      gchar *end;
      if (!entry->plural || !g_ascii_isdigit (*++quote))
        return FALSE;
      index = g_ascii_strtoull (quote, &end, 10);
      if (index >= 32 || *end != ']')
        return FALSE;
      quote = end + 1;
    }
  else if (entry->plural || !g_ascii_isspace (*quote))
    return FALSE;
  if (!entry->forms)
    entry->forms = g_ptr_array_new_with_free_func (free_string);
  if (index >= entry->forms->len)
    g_ptr_array_set_size (entry->forms, index + 1);
  if (entry->forms->pdata[index])
    return FALSE;
  entry->active = entry->forms->pdata[index] = g_string_new (NULL);
  return append_quoted (entry->active, quote);
}

MeshPoCatalog *
mesh_po_catalog_parse (GBytes *bytes, GError **error)
{
  gsize length;
  const gchar *contents = g_bytes_get_data (bytes, &length);
  if (!contents || !length || memchr (contents, 0, length) || !g_utf8_validate (contents, length, NULL))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "PO catalog must contain UTF-8 text");
      return NULL;
    }
  if (length >= 3 && memcmp (contents, "\xef\xbb\xbf", 3) == 0)
    {
      contents += 3;
      length -= 3;
    }
  g_autofree gchar *text = g_strndup (contents, length);
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  g_autoptr (MeshPoCatalog) catalog = g_new0 (MeshPoCatalog, 1);
  g_atomic_ref_count_init (&catalog->refs);
  catalog->messages = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_ptr_array_unref);
  catalog->unambiguous = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
  catalog->plural_count = 2;
  g_auto (Entry) entry = { 0 };
  guint i = 0;
  for (; lines[i]; ++i)
    if (!parse_line (catalog, &entry, g_strstrip (lines[i])))
      break;
  if (lines[i] || !commit (catalog, &entry))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid PO entry at line %u", i + 1);
      return NULL;
    }
  return g_steal_pointer (&catalog);
}

MeshPoCatalog *
mesh_po_catalog_read (const gchar *path, GError **error)
{
  g_autoptr (GBytes) bytes = mesh_fs_read (path, error);
  return bytes ? mesh_po_catalog_parse (bytes, error) : NULL;
}

MeshPoStatistics
mesh_po_catalog_statistics (MeshPoCatalog *catalog)
{
  return catalog->statistics;
}

MeshPoCatalog *
mesh_po_catalog_ref (MeshPoCatalog *catalog)
{
  if (catalog)
    g_atomic_ref_count_inc (&catalog->refs);
  return catalog;
}

void
mesh_po_catalog_unref (MeshPoCatalog *catalog)
{
  if (catalog && g_atomic_ref_count_dec (&catalog->refs))
    {
      g_hash_table_unref (catalog->messages);
      g_hash_table_unref (catalog->unambiguous);
      g_free (catalog->plural_rule);
      g_free (catalog);
    }
}

guint
mesh_po_catalog_size (MeshPoCatalog *catalog)
{
  return g_hash_table_size (catalog->messages);
}

static const gchar *
lookup (MeshPoCatalog *catalog, const gchar *context, const gchar *id, guint index)
{
  g_autofree gchar *key = message_key (context, id);
  GPtrArray *forms = g_hash_table_lookup (catalog->messages, key);
  if (!forms && context)
    {
      const gchar *note = strchr (context, '|');
      if (note && note[1])
        {
          g_autofree gchar *base = g_strndup (context, note - context);
          g_autofree gchar *base_key = message_key (base, id);
          forms = g_hash_table_lookup (catalog->messages, base_key);
        }
    }
  return forms && index < forms->len ? forms->pdata[index] : NULL;
}

const gchar *
mesh_po_catalog_get (MeshPoCatalog *catalog, const gchar *context, const gchar *id)
{
  if (!catalog)
    return id;
  const gchar *translation = lookup (catalog, context, id, 0);
  if (!translation && context)
    translation = lookup (catalog, NULL, id, 0);
  if (!translation && !context)
    {
      const gchar *shared = g_hash_table_lookup (catalog->unambiguous, id);
      translation = shared && *shared ? shared : NULL;
    }
  return translation ? translation : id;
}

const gchar *
mesh_po_catalog_get_plural (MeshPoCatalog *catalog, const gchar *context, const gchar *id, const gchar *plural, guint64 count)
{
  if (catalog)
    {
      const guint index = plural_index (catalog, count);
      const gchar *translation = lookup (catalog, context, id, index);
      if (!translation && context)
        translation = lookup (catalog, NULL, id, index);
      if (translation)
        return translation;
    }
  return count == 1 ? id : plural;
}

G_LOCK_DEFINE_STATIC (active_catalog);
static MeshPoCatalog *active_catalog;
static GPrivate local_catalog = G_PRIVATE_INIT ((GDestroyNotify) mesh_po_catalog_unref);

void
mesh_translation_set_active (MeshPoCatalog *catalog)
{
  G_LOCK (active_catalog);
  MeshPoCatalog *previous = active_catalog;
  active_catalog = mesh_po_catalog_ref (catalog);
  G_UNLOCK (active_catalog);
  mesh_po_catalog_unref (previous);
}

static MeshPoCatalog *
current_catalog (void)
{
  MeshPoCatalog *local = g_private_get (&local_catalog);
  G_LOCK (active_catalog);
  MeshPoCatalog *catalog = active_catalog;
  if (catalog != local)
    mesh_po_catalog_ref (catalog);
  G_UNLOCK (active_catalog);
  if (catalog != local)
    g_private_replace (&local_catalog, catalog);
  return catalog;
}

const gchar *
mesh_tr_context (const gchar *context, const gchar *id)
{
  return mesh_po_catalog_get (current_catalog (), context, id);
}
const gchar *
mesh_tr (const gchar *id)
{
  return mesh_tr_context (NULL, id);
}
const gchar *
mesh_tr_plural (const gchar *context, const gchar *id, const gchar *plural, guint64 count)
{
  return mesh_po_catalog_get_plural (current_catalog (), context, id, plural, count);
}

gchar *
mesh_tr_format (const gchar *context, const gchar *id, const gchar *const *arguments)
{
  const gchar *format = mesh_tr_context (context, id);
  const guint count = arguments ? g_strv_length ((gchar **) arguments) : 0;
  GString *result = g_string_new (NULL);
  for (const gchar *p = format; *p;)
    {
      if (*p == '%' && p[1] >= '1' && p[1] <= '9')
        {
          gchar *end;
          const guint64 index = g_ascii_strtoull (p + 1, &end, 10);
          if (index <= count)
            {
              g_string_append (result, arguments[index - 1]);
              p = end;
              continue;
            }
        }
      g_string_append_c (result, *p++);
    }
  return g_string_free_and_steal (result);
}
