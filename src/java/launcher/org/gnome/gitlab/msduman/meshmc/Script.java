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

package org.gnome.gitlab.msduman.meshmc;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * The "key value" lines of a launch script. Keys repeat for list-valued
 * parameters such as the classpath, so every key keeps its values in the
 * order the script mentioned them.
 */
final class Script
{
    private final Map<String, List<String>> values = new LinkedHashMap<String, List<String>>();

    void add(String key, String value)
    {
        List<String> existing = values.get(key);
        if (existing == null)
        {
            existing = new ArrayList<String>();
            values.put(key, existing);
        }
        existing.add(value);
    }

    /** The first value of a key, or null when the script never mentions it. */
    String first(String key)
    {
        List<String> existing = values.get(key);
        return existing == null || existing.isEmpty() ? null : existing.get(0);
    }

    /** All values of a key in script order, or null when the script never mentions it. */
    List<String> all(String key)
    {
        return values.get(key);
    }

    /** The first value of a key, or a fallback when the script never mentions it. */
    String optional(String key, String fallback)
    {
        String value = first(key);
        return value == null ? fallback : value;
    }
}
