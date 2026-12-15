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

import java.applet.Applet;
import java.io.File;
import java.lang.reflect.Field;
import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.util.ArrayList;
import java.util.List;

/**
 * Starts Minecraft inside the running JVM. Current versions expose a main
 * class; applet-era versions are hosted in a window through the applet
 * interface they were written against.
 */
final class OnesixLauncher
{
    private static final int FAILED = -1;
    private static final String DEFAULT_MAIN_CLASS = "net.minecraft.client.Minecraft";
    private static final String DEFAULT_APPLET_CLASS = "net.minecraft.client.MinecraftApplet";

    private List<String> parameters;
    private List<String> traits;
    private String mainClass;
    private String appletClass;
    private String userName;
    private String sessionId;
    private String windowTitle;
    private String windowSize;
    private String serverAddress;
    private String serverPort;
    private String world;
    private boolean quickPlay;
    private boolean maximize;
    private int windowWidth;
    private int windowHeight;
    private String gameDirectory;

    int launch(Script script)
    {
        if (!configure(script))
            return FAILED;
        if (traits.contains("legacyLaunch") || traits.contains("alphaLaunch"))
            return launchAppletEra();
        return launchMainClass();
    }

    private boolean configure(Script script)
    {
        parameters = script.all("param");
        if (parameters == null)
            parameters = new ArrayList<String>();
        traits = script.all("traits");
        if (traits == null)
            traits = new ArrayList<String>();
        mainClass = script.optional("mainClass", DEFAULT_MAIN_CLASS);
        appletClass = script.optional("appletClass", DEFAULT_APPLET_CLASS);
        userName = script.first("userName");
        sessionId = script.first("sessionId");
        /* The classpath and natives travel in the script even though the
         * launcher already put both on the command line; requiring them here
         * keeps the script format honest about what a launch needs. */
        if (userName == null || sessionId == null || script.first("natives") == null || script.all("cp") == null)
        {
            System.err.println("Not enough arguments.");
            return false;
        }
        windowTitle = script.optional("windowTitle", "Minecraft");
        windowSize = script.optional("windowParams", "854x480");
        serverAddress = script.first("serverAddress");
        serverPort = script.first("serverPort");
        world = script.first("joinWorld");
        quickPlay = script.optional("useQuickPlay", "").startsWith("1");
        gameDirectory = System.getProperty("user.dir");
        /* Third party mods such as CraftPresence read these property names. */
        System.setProperty("multimc.instance.title", script.optional("instanceTitle", "Minecraft"));
        System.setProperty("multimc.instance.icon", script.optional("instanceIconId", "default"));
        maximize = windowSize.equalsIgnoreCase("max");
        windowWidth = 854;
        windowHeight = 480;
        String[] dimensions = windowSize.split("x");
        if (!maximize && dimensions.length == 2)
        {
            try
            {
                windowWidth = Integer.parseInt(dimensions[0]);
                windowHeight = Integer.parseInt(dimensions[1]);
            }
            catch (NumberFormatException ignored)
            {
            }
        }
        return true;
    }

    private int launchMainClass()
    {
        List<String> arguments = new ArrayList<String>(parameters);
        if (!maximize)
        {
            arguments.add("--width");
            arguments.add(Integer.toString(windowWidth));
            arguments.add("--height");
            arguments.add(Integer.toString(windowHeight));
        }
        if (world != null)
        {
            arguments.add("--quickPlaySingleplayer");
            arguments.add(world);
        }
        if (serverAddress != null)
        {
            if (quickPlay)
            {
                String host = serverAddress;
                if (host.indexOf(':') >= 0 && !host.startsWith("["))
                    host = "[" + host + "]";
                arguments.add("--quickPlayMultiplayer");
                arguments.add(host + ":" + serverPort);
            }
            else
            {
                arguments.add("--server");
                arguments.add(serverAddress);
                arguments.add("--port");
                arguments.add(serverPort);
            }
        }
        Class<?> game;
        Method main;
        try
        {
            game = ClassLoader.getSystemClassLoader().loadClass(mainClass);
            main = game.getMethod("main", String[].class);
            main.setAccessible(true);
        }
        catch (ClassNotFoundException failure)
        {
            System.err.println("Failed to find the Minecraft main class:");
            failure.printStackTrace(System.err);
            return FAILED;
        }
        catch (NoSuchMethodException | SecurityException failure)
        {
            System.err.println("Failed to acquire the main method:");
            failure.printStackTrace(System.err);
            return FAILED;
        }
        try
        {
            main.invoke(null, (Object) arguments.toArray(new String[0]));
            return 0;
        }
        catch (Exception failure)
        {
            System.err.println("Failed to start Minecraft:");
            actualCause(failure).printStackTrace(System.err);
        }
        return FAILED;
    }

    private int launchAppletEra()
    {
        Class<?> game;
        try
        {
            game = ClassLoader.getSystemClassLoader().loadClass(mainClass);
            Field folder = gameFolder(game);
            if (folder == null)
                System.err.println("Could not find Minecraft path field.");
            else
            {
                folder.setAccessible(true);
                folder.set(null, new File(gameDirectory));
            }
        }
        catch (Exception failure)
        {
            System.err.println("Could not set base folder. Failed to find/access Minecraft main class:");
            failure.printStackTrace(System.err);
            return FAILED;
        }
        System.setProperty("minecraft.applet.TargetDirectory", gameDirectory);
        if (!traits.contains("noapplet"))
        {
            Log.launcher("Launching with applet wrapper...");
            try
            {
                Applet applet = (Applet) ClassLoader.getSystemClassLoader().loadClass(appletClass).newInstance();
                new AppletGameWindow(windowTitle).open(applet, userName, sessionId, windowWidth, windowHeight, maximize,
                                                       serverAddress, serverPort);
                return 0;
            }
            catch (Exception failure)
            {
                Log.error("Applet wrapper failed:");
                failure.printStackTrace(System.err);
                Log.blank();
                Log.launcher("Falling back to using main class.");
            }
        }
        try
        {
            Method main = game.getMethod("main", String[].class);
            main.setAccessible(true);
            main.invoke(null, (Object) parameters.toArray(new String[0]));
            return 0;
        }
        catch (Exception failure)
        {
            Log.fatal("Failed to invoke the Minecraft main class:");
            actualCause(failure).printStackTrace(System.err);
        }
        return FAILED;
    }

    /** Old Minecraft versions keep their game folder in a private static File field. */
    private static Field gameFolder(Class<?> game)
    {
        for (Field field : game.getDeclaredFields())
            if (field.getType() == File.class && field.getModifiers() == (Modifier.PRIVATE | Modifier.STATIC))
                return field;
        return null;
    }

    private static Throwable actualCause(Throwable failure)
    {
        return failure instanceof InvocationTargetException && failure.getCause() != null ? failure.getCause() : failure;
    }
}
