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

/**
 * Console messages in the tagged format MeshMC recognizes when it watches the
 * game log: every line of the message is prefixed with "!![Level]!".
 */
final class Log
{
    private Log()
    {
    }

    static void launcher(String message)
    {
        tagged(message, "Launcher");
    }

    static void error(String message)
    {
        tagged(message, "Error");
    }

    static void fatal(String message)
    {
        tagged(message, "Fatal");
    }

    static void blank()
    {
        System.out.println();
    }

    private static void tagged(String message, String level)
    {
        String tag = "!![" + level + "]!";
        System.out.println(tag + message.replace("\n", "\n" + tag));
    }
}
