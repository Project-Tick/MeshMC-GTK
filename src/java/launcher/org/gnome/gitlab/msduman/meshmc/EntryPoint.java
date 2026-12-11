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

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;

/**
 * Initial main class of a launcher part launch.
 *
 * The launcher starts the game JVM with this class and feeds a launch script
 * through standard input. Every script line is either a "key value" pair or
 * one of the commands "launcher", "launch" and "abort". The process stays
 * idle while the script streams in, so external tools have time to attach to
 * the JVM before the game starts; the "launch" command then hands control to
 * the selected game launcher inside this same JVM.
 */
public final class EntryPoint
{
    private static final int FAILED = 1;

    private EntryPoint()
    {
    }

    public static void main(String[] arguments)
    {
        int status = run();
        if (status != 0)
            System.exit(status);
    }

    private static int run()
    {
        Script script = new Script();
        OnesixLauncher game = null;
        boolean start = false;
        try
        {
            BufferedReader input = new BufferedReader(new InputStreamReader(System.in, "UTF-8"));
            for (String line; (line = input.readLine()) != null; )
            {
                int split = line.indexOf(' ');
                if (split < 0)
                {
                    if (line.equals("launch"))
                    {
                        start = true;
                        break;
                    }
                    if (line.equals("abort"))
                        break;
                    throw new IOException("Error while parsing: " + line);
                }
                String command = line.substring(0, split);
                String value = line.substring(split + 1);
                if (command.equals("launcher"))
                {
                    if (!value.equals("onesix"))
                        throw new IOException("Invalid launcher type: " + value);
                    game = new OnesixLauncher();
                    Log.launcher("Using onesix launcher.");
                    Log.blank();
                }
                else
                    script.add(command, value);
            }
        }
        catch (IOException failure)
        {
            System.err.println("The launch script could not be read:");
            failure.printStackTrace();
            return FAILED;
        }
        if (!start)
        {
            System.err.println("Launch aborted by the launcher.");
            return FAILED;
        }
        if (game == null)
        {
            System.err.println("No valid launcher implementation specified.");
            return FAILED;
        }
        int status = game.launch(script);
        if (status != 0)
            System.out.println("Exiting with " + status);
        return status;
    }
}
