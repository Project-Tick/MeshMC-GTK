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

/**
 * Prints the identity of the JVM that runs it, one "key=value" line per
 * property. The launcher uses this to validate a Java installation and to
 * show its version, architecture and vendor. A JVM that cannot run this
 * class cannot run the game either, so a failure here is the diagnosis.
 */
public class JavaCheck
{
    private static final String[] KEYS = { "os.arch", "java.version", "java.vendor" };

    public static void main(String[] arguments)
    {
        int missing = 0;
        for (String key : KEYS)
        {
            String property = System.getProperty(key);
            if (property == null)
                missing = 1;
            else
                System.out.println(key + "=" + property);
        }
        System.exit(missing);
    }
}
