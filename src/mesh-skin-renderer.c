/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-skin-renderer.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include <epoxy/gl.h>

#include "mesh-skin-utils.h"
#include "mesh-texture-mappings.h"

typedef struct
{
  GLfloat x, y, z;
} Point;
typedef struct
{
  Point position;
  GLfloat uv[2], material, transparent;
} Vertex;
typedef struct
{
  GLuint vertices[3];
  gfloat depth;
} Triangle;

struct _MeshSkinRenderer
{
  GLuint program, background, vao, vbo, ebo, bg_vao, bg_vbo;
  GLuint textures[2];
  GArray *vertices;
  GArray *indices;
  GArray *translucent;
  gfloat width[2], height[2];
};

static GLuint
shader (const gchar *name, GLenum type, gboolean gles, GError **error)
{
  g_autoptr (GBytes) bytes = mesh_skin_resource ("shaders", name, error);
  if (!bytes)
    return 0;
  gsize size;
  const GLchar *source = g_bytes_get_data (bytes, &size);
  const GLchar *header = gles
                             ? (const GLchar *) "#version 300 es\nprecision highp float;\nprecision highp int;\n"
                             : (const GLchar *) "#version 150 core\n";
  const GLchar *sources[] = { header, source };
  const GLint lengths[] = { (GLint) strlen ((const gchar *) header), (GLint) size };
  GLuint id = glCreateShader (type);
  glShaderSource (id, G_N_ELEMENTS (sources), sources, lengths);
  glCompileShader (id);
  GLint ok;
  glGetShaderiv (id, GL_COMPILE_STATUS, &ok);
  if (!ok)
    {
      gchar log[1024] = { 0 };
      glGetShaderInfoLog (id, sizeof (log), NULL, log);
      glDeleteShader (id);
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Could not compile %s: %s", name, log);
      return 0;
    }
  return id;
}

static GLuint
program (const gchar *vertex, const gchar *fragment, const gchar *const *attributes, gboolean gles, GError **error)
{
  GLuint vs = shader (vertex, GL_VERTEX_SHADER, gles, error);
  if (!vs)
    return 0;
  GLuint fs = shader (fragment, GL_FRAGMENT_SHADER, gles, error);
  if (!fs)
    {
      glDeleteShader (vs);
      return 0;
    }
  GLuint p = glCreateProgram ();
  glAttachShader (p, vs);
  glAttachShader (p, fs);
  for (guint i = 0; attributes[i]; ++i)
    glBindAttribLocation (p, i, attributes[i]);
  glLinkProgram (p);
  glDeleteShader (vs);
  glDeleteShader (fs);
  GLint ok;
  glGetProgramiv (p, GL_LINK_STATUS, &ok);
  if (!ok)
    {
      gchar log[1024] = { 0 };
      glGetProgramInfoLog (p, sizeof (log), NULL, log);
      glDeleteProgram (p);
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Could not link skin renderer: %s", log);
      return 0;
    }
  return p;
}

MeshSkinRenderer *
mesh_skin_renderer_new (GError **error)
{
  MeshSkinRenderer *renderer = g_new0 (MeshSkinRenderer, 1);
  renderer->vertices = g_array_new (FALSE, FALSE, sizeof (Vertex));
  renderer->indices = g_array_new (FALSE, FALSE, sizeof (GLuint));
  renderer->translucent = g_array_new (FALSE, FALSE, sizeof (Triangle));
  GdkGLContext *context = gdk_gl_context_get_current ();
  gboolean gles = context && gdk_gl_context_get_api (context) == GDK_GL_API_GLES;
  const gchar *attributes[] = { "position", "texcoords", "texnr", "transparency", NULL };
  const gchar *bg_attributes[] = { "position", NULL };
  renderer->program = program ("skin.vert", "skin.frag", attributes, gles, error);
  if (renderer->program)
    renderer->background = program ("bg.vert", "bg.frag", bg_attributes, gles, error);
  if (!renderer->background)
    {
      mesh_skin_renderer_free (renderer);
      return NULL;
    }

  glGenVertexArrays (1, &renderer->vao);
  glGenBuffers (1, &renderer->vbo);
  glGenBuffers (1, &renderer->ebo);
  glGenTextures (2, renderer->textures);
  glBindVertexArray (renderer->vao);
  glBindBuffer (GL_ARRAY_BUFFER, renderer->vbo);
  glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, renderer->ebo);
  const gsize offsets[] = { offsetof (Vertex, position), offsetof (Vertex, uv), offsetof (Vertex, material),
                            offsetof (Vertex, transparent) };
  const GLint dimensions[] = { 3, 2, 1, 1 };
  for (guint i = 0; i < G_N_ELEMENTS (offsets); ++i)
    {
      glVertexAttribPointer (i, dimensions[i], GL_FLOAT, GL_FALSE, sizeof (Vertex), (const void *) offsets[i]);
      glEnableVertexAttribArray (i);
    }
  glGenVertexArrays (1, &renderer->bg_vao);
  glGenBuffers (1, &renderer->bg_vbo);
  glBindVertexArray (renderer->bg_vao);
  glBindBuffer (GL_ARRAY_BUFFER, renderer->bg_vbo);
  const GLfloat corners[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
  glBufferData (GL_ARRAY_BUFFER, sizeof (corners), corners, GL_STATIC_DRAW);
  glEnableVertexAttribArray (0);
  glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
  glBindVertexArray (0);
  glBindBuffer (GL_ARRAY_BUFFER, 0);
  return renderer;
}

void
mesh_skin_renderer_free (MeshSkinRenderer *renderer)
{
  if (!renderer)
    return;
  glDeleteProgram (renderer->program);
  glDeleteProgram (renderer->background);
  glDeleteBuffers (1, &renderer->vbo);
  glDeleteBuffers (1, &renderer->ebo);
  glDeleteBuffers (1, &renderer->bg_vbo);
  glDeleteVertexArrays (1, &renderer->vao);
  glDeleteVertexArrays (1, &renderer->bg_vao);
  glDeleteTextures (2, renderer->textures);
  g_array_unref (renderer->vertices);
  g_array_unref (renderer->indices);
  g_array_unref (renderer->translucent);
  g_free (renderer);
}

static void
quad (MeshSkinRenderer *renderer, const Point *corners, const guint *order, const MeshSkinRectangle *rect, const MeshSkinMapping *mapping)
{
  const guint material = mapping->material;
  GLfloat left = rect->x / renderer->width[material], right = (rect->x + rect->width) / renderer->width[material];
  GLfloat top = rect->y / renderer->height[material], bottom = (rect->y + rect->height) / renderer->height[material];
  if (rect->flip_x)
    {
      const GLfloat old = left;
      left = right;
      right = old;
    }
  if (rect->flip_y)
    {
      const GLfloat old = top;
      top = bottom;
      bottom = old;
    }
  const GLfloat uv[][2] = { { left, bottom }, { right, bottom }, { right, top }, { left, top } };
  const GLuint start = renderer->vertices->len;
  for (guint i = 0; i < 4; ++i)
    {
      Vertex v = { corners[order[i]], { uv[i][0], uv[i][1] }, material, mapping->transparent };
      g_array_append_val (renderer->vertices, v);
    }
  const GLuint tris[] = { start, start + 1, start + 3, start + 1, start + 2, start + 3 };
  g_array_append_vals (renderer->indices, tris, G_N_ELEMENTS (tris));
  if (mapping->transparent)
    {
      Triangle first = { { tris[0], tris[1], tris[2] }, 0 }, second = { { tris[3], tris[4], tris[5] }, 0 };
      g_array_append_val (renderer->translucent, first);
      g_array_append_val (renderer->translucent, second);
    }
}

static void
box (MeshSkinRenderer *renderer, gfloat w, gfloat h, gfloat d, gfloat x, gfloat y, const MeshSkinMapping *mapping)
{
  Point p[] = {
    { -w / 2, -h / 2, d / 2 }, { w / 2, -h / 2, d / 2 }, { w / 2, h / 2, d / 2 }, { -w / 2, h / 2, d / 2 }, { -w / 2, -h / 2, -d / 2 }, { w / 2, -h / 2, -d / 2 }, { w / 2, h / 2, -d / 2 }, { -w / 2, h / 2, -d / 2 }
  };
  for (guint i = 0; i < G_N_ELEMENTS (p); ++i)
    {
      if (mapping->material == MESH_CAPE_TEXTURE)
        {
          const gfloat yy = p[i].y - 8, zz = p[i].z + .5f;
          p[i] = (Point){ -p[i].x, 8 + yy * .98480775f + zz * .17364818f,
                          -2 + yy * .17364818f - zz * .98480775f };
        }
      else
        {
          p[i].x += x;
          p[i].y += y;
        }
    }
  const guint faces[][4] = { { 0, 1, 2, 3 }, { 1, 5, 6, 2 }, { 5, 4, 7, 6 }, { 4, 0, 3, 7 }, { 4, 5, 1, 0 }, { 3, 2, 6, 7 } };
  const MeshSkinRectangle *uv[] = { &mapping->front, &mapping->left, &mapping->back, &mapping->right,
                                    &mapping->bottom, &mapping->top };
  for (guint i = 0; i < G_N_ELEMENTS (faces); ++i)
    quad (renderer, p, faces[i], uv[i], mapping);
}

static void
upload (MeshSkinRenderer *renderer, guint slot, GdkPixbuf *image)
{
  if (!image)
    return;
  g_autoptr (GdkPixbuf) alpha = gdk_pixbuf_get_has_alpha (image) ? g_object_ref (image) : gdk_pixbuf_add_alpha (image, FALSE, 0, 0, 0);
  const gint w = gdk_pixbuf_get_width (alpha), h = gdk_pixbuf_get_height (alpha);
  renderer->width[slot] = w;
  renderer->height[slot] = h;
  const gint stride = gdk_pixbuf_get_rowstride (alpha);
  const guchar *bytes = gdk_pixbuf_read_pixels (alpha);
  g_autofree guchar *tight = NULL;
  if (stride % 4)
    {
      tight = g_malloc_n (h, w * 4);
      for (gint y = 0; y < h; ++y)
        memcpy (tight + y * w * 4, bytes + y * stride, w * 4);
      bytes = tight;
    }
  glActiveTexture (GL_TEXTURE0 + slot);
  glBindTexture (GL_TEXTURE_2D, renderer->textures[slot]);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei (GL_UNPACK_ROW_LENGTH, tight ? w : stride / 4);
  glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
  glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);
}

void
mesh_skin_renderer_set_textures (MeshSkinRenderer *renderer, GdkPixbuf *skin, GdkPixbuf *cape, MeshSkinModel model)
{
  g_array_set_size (renderer->vertices, 0);
  g_array_set_size (renderer->indices, 0);
  g_array_set_size (renderer->translucent, 0);
  if (!skin)
    return;
  upload (renderer, 0, skin);
  upload (renderer, 1, cape);
  const gboolean modern = gdk_pixbuf_get_height (skin) >= 64;
  const gboolean slim = model == MESH_SKIN_SLIM;
  const gfloat arm = slim ? 3 : 4;
  const gfloat offset = 4 + arm / 2;
  if (cape)
    box (renderer, 10, 16, 1, 0, 0, &mesh_skin_cape_layout[gdk_pixbuf_get_height (cape) >= 34 ? 0 : 1]);
  box (renderer, 8, 8, 8, 0, 12, &mesh_skin_head);
  box (renderer, 8, 12, 4, 0, 2, &mesh_skin_torso);
  box (renderer, 4, 12, 4, -2, -10, &mesh_skin_right_leg);
  box (renderer, 4, 12, 4, 2, -10, modern ? &mesh_skin_left_leg : &mesh_skin_left_leg_old);
  const MeshSkinMapping *left = modern ? (slim ? &mesh_skin_left_arm_slim : &mesh_skin_left_arm_classic) : (slim ? &mesh_skin_left_arm_old_slim : &mesh_skin_left_arm_old_classic);
  const MeshSkinMapping *right = modern ? (slim ? &mesh_skin_right_arm_slim : &mesh_skin_right_arm_classic) : (slim ? &mesh_skin_right_arm_old_slim : &mesh_skin_right_arm_old_classic);
  box (renderer, arm, 12, 4, offset, 2, left);
  box (renderer, arm, 12, 4, -offset, 2, right);
  box (renderer, 9, 9, 9, 0, 12, &mesh_skin_head_cover);
  if (modern)
    {
      box (renderer, 9, 13, 5, 0, 2, &mesh_skin_torso_cover);
      box (renderer, 5, 13, 5.01f, 2, -10, &mesh_skin_left_leg_cover);
      box (renderer, 5, 13, 5.02f, -2, -10, &mesh_skin_right_leg_cover);
      box (renderer, arm + 1, 13, 5.03f, offset, 2, slim ? &mesh_skin_left_arm_cover_slim : &mesh_skin_left_arm_cover_classic);
      box (renderer, arm + 1, 13, 5.03f, -offset, 2, slim ? &mesh_skin_right_arm_cover_slim : &mesh_skin_right_arm_cover_classic);
    }
  glBindVertexArray (renderer->vao);
  glBindBuffer (GL_ARRAY_BUFFER, renderer->vbo);
  glBufferData (GL_ARRAY_BUFFER, renderer->vertices->len * sizeof (Vertex), renderer->vertices->data, GL_STATIC_DRAW);
  glBufferData (GL_ELEMENT_ARRAY_BUFFER, (renderer->indices->len + 3 * renderer->translucent->len) * sizeof (GLuint),
                NULL, GL_DYNAMIC_DRAW);
  glBufferSubData (GL_ELEMENT_ARRAY_BUFFER, 0, renderer->indices->len * sizeof (GLuint), renderer->indices->data);
  glBindVertexArray (0);
}

static gint
farthest (gconstpointer a, gconstpointer b)
{
  const gfloat left = ((const Triangle *) a)->depth, right = ((const Triangle *) b)->depth;
  return (left < right) - (left > right);
}

static void
contrast (const GdkRGBA *color, GLfloat out[3])
{
  /* Adjust OKLab lightness, keeping hue and chroma. */
  const gfloat r = color->red, g = color->green, b = color->blue;
  gfloat l = cbrtf (.4122214708f * r + .5363325363f * g + .0514459929f * b);
  gfloat m = cbrtf (.2119034982f * r + .6806995451f * g + .1073969566f * b);
  gfloat s = cbrtf (.0883024619f * r + .2817188376f * g + .6299787005f * b);
  const gfloat lightness = .2104542553f * l + .7936177850f * m - .0040720468f * s;
  const gfloat shift = lightness < .035f ? .035f : -.035f;
  l += shift;
  m += shift;
  s += shift;
  l *= l * l;
  m *= m * m;
  s *= s * s;
  out[0] = CLAMP (4.0767416621f * l - 3.3077115913f * m + .2309699292f * s, 0.f, 1.f);
  out[1] = CLAMP (-1.2684380046f * l + 2.6097574011f * m - .3413193965f * s, 0.f, 1.f);
  out[2] = CLAMP (-.0041960863f * l - .7034186147f * m + 1.7076147010f * s, 0.f, 1.f);
}

void
mesh_skin_renderer_draw (MeshSkinRenderer *renderer, gint width, gint height, gint scale, gfloat spin, gfloat lift, gfloat distance, const GdkRGBA *background)
{
  if (width <= 0 || height <= 0)
    return;
  glViewport (0, 0, width * scale, height * scale);
  glDepthMask (GL_TRUE);
  glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable (GL_BLEND);
  glDisable (GL_DEPTH_TEST);

  GLfloat alternate[3];
  contrast (background, alternate);
  glUseProgram (renderer->background);
  glUniform3f (glGetUniformLocation (renderer->background, "baseColor"), background->red, background->green, background->blue);
  glUniform3fv (glGetUniformLocation (renderer->background, "alternateColor"), 1, alternate);
  glUniform1f (glGetUniformLocation (renderer->background, "fDevicePixelSize"), scale);
  glBindVertexArray (renderer->bg_vao);
  glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);

  if (renderer->indices->len)
    {
      const gfloat sy = sinf (spin), cy = cosf (spin), sp = sinf (lift), cp = cosf (lift);
      const Point direction = { sy * cp, sp, cy * cp };
      const gfloat focal = 1 / tanf ((float) G_PI / 8), horizontal = focal * height / width;
      const gfloat a = -(100.f + .1f) / (100.f - .1f), b = -(2.f * 100.f * .1f) / (100.f - .1f);
      const GLfloat matrix[] = { horizontal * cy, -focal * sy * sp, a * direction.x, -direction.x,
                                 0, focal * cp, a * direction.y, -direction.y, -horizontal * sy, -focal * cy * sp,
                                 a * direction.z, -direction.z, 0, 0, b - a * distance, distance };
      glBindVertexArray (renderer->vao);
      glEnable (GL_DEPTH_TEST);
      glUseProgram (renderer->program);
      glUniformMatrix4fv (glGetUniformLocation (renderer->program, "worldToView"), 1, GL_FALSE, matrix);
      glUniform1i (glGetUniformLocation (renderer->program, "skinTexture"), 0);
      glUniform1i (glGetUniformLocation (renderer->program, "capeTexture"), 1);
      for (guint i = 0; i < 2; ++i)
        {
          glActiveTexture (GL_TEXTURE0 + i);
          glBindTexture (GL_TEXTURE_2D, renderer->width[i] ? renderer->textures[i] : renderer->textures[0]);
        }
      const GLint pass = glGetUniformLocation (renderer->program, "renderPass");
      glUniform1i (pass, 0);
      glDrawElements (GL_TRIANGLES, renderer->indices->len, GL_UNSIGNED_INT, NULL);

      g_autoptr (GArray) sorted = g_array_sized_new (FALSE, FALSE, sizeof (GLuint), renderer->translucent->len * 3);
      for (guint i = 0; i < renderer->translucent->len; ++i)
        {
          Triangle *tri = &g_array_index (renderer->translucent, Triangle, i);
          tri->depth = 0;
          for (guint j = 0; j < 3; ++j)
            {
              Point p = g_array_index (renderer->vertices, Vertex, tri->vertices[j]).position;
              tri->depth -= direction.x * p.x + direction.y * p.y + direction.z * p.z;
            }
        }
      g_array_sort (renderer->translucent, farthest);
      for (guint i = 0; i < renderer->translucent->len; ++i)
        g_array_append_vals (sorted, g_array_index (renderer->translucent, Triangle, i).vertices, 3);
      const gsize first = renderer->indices->len * sizeof (GLuint);
      glBufferSubData (GL_ELEMENT_ARRAY_BUFFER, first, sorted->len * sizeof (GLuint), sorted->data);
      glEnable (GL_BLEND);
      glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      glDepthMask (GL_FALSE);
      glUniform1i (pass, 1);
      glDrawElements (GL_TRIANGLES, sorted->len, GL_UNSIGNED_INT, (const void *) first);
    }
  glDepthMask (GL_TRUE);
  glDisable (GL_DEPTH_TEST);
  glDisable (GL_BLEND);
  glBindVertexArray (0);
  glUseProgram (0);
  glActiveTexture (GL_TEXTURE0);
}
