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
import java.applet.AppletContext;
import java.applet.AppletStub;
import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.Frame;
import java.awt.Image;
import java.awt.event.WindowEvent;
import java.awt.event.WindowListener;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.net.MalformedURLException;
import java.net.URL;
import java.util.Map;
import java.util.TreeMap;
import javax.imageio.ImageIO;

/**
 * Hosts applet-era Minecraft, which was written as a browser applet. The
 * nested bridge stands in for the browser half of the applet contract while
 * the frame provides the window around the game.
 */
final class AppletGameWindow extends Frame implements WindowListener
{
    private Applet game;
    private Bridge bridge;

    AppletGameWindow(String title)
    {
        super(title);
        try
        {
            Image icon = ImageIO.read(new File("icon.png"));
            if (icon != null)
                setIconImage(icon);
        }
        catch (IOException failure)
        {
            failure.printStackTrace();
        }
        addWindowListener(this);
    }

    void open(Applet game, String user, String session, int width, int height, boolean maximized, String address,
              String port)
    {
        this.game = game;
        bridge = new Bridge(game);
        applyMultiplayerTicket();
        if (address != null)
        {
            bridge.setParameter("server", address);
            bridge.setParameter("port", port);
        }
        bridge.setParameter("username", user);
        bridge.setParameter("sessionid", session);
        bridge.setParameter("stand-alone", "true");
        bridge.setParameter("haspaid", "true");
        bridge.setParameter("demo", "false");
        bridge.setParameter("fullscreen", "false");
        game.setStub(bridge);
        setLayout(new BorderLayout());
        add(game, BorderLayout.CENTER);
        game.setPreferredSize(new Dimension(width, height));
        pack();
        setLocationRelativeTo(null);
        setResizable(true);
        if (maximized)
            setExtendedState(Frame.MAXIMIZED_BOTH);
        validate();
        game.init();
        game.start();
        bridge.setActive(true);
        setVisible(true);
    }

    /**
     * Classic multiplayer needs a ticket file written by an external tool next
     * to the instance. When present, it carries the server, the port and the
     * login pass the game applet expects as parameters.
     */
    private void applyMultiplayerTicket()
    {
        File ticket = new File(System.getProperty("user.dir"), "../mpticket");
        if (!ticket.isFile())
            return;
        try
        {
            BufferedReader reader = new BufferedReader(new InputStreamReader(new FileInputStream(ticket), "US-ASCII"));
            String server = reader.readLine();
            String port = reader.readLine();
            String pass = reader.readLine();
            reader.close();
            if (server == null || port == null || pass == null)
                throw new IllegalArgumentException();
            bridge.setParameter("server", server);
            bridge.setParameter("port", port);
            bridge.setParameter("mppass", pass);
            ticket.delete();
        }
        catch (IllegalArgumentException malformed)
        {
            File corrupt = new File(ticket.getParentFile(), "mpticket.corrupt");
            if (corrupt.isFile())
                corrupt.delete();
            ticket.renameTo(corrupt);
            System.err.println("Malformed mpticket file, missing argument.");
            System.exit(-1);
        }
        catch (IOException failure)
        {
            failure.printStackTrace();
            System.exit(-1);
        }
    }

    @Override
    public void windowClosing(WindowEvent event)
    {
        /* Old Minecraft versions can hang on exit; force the JVM to close if
         * stopping the applet does not finish within thirty seconds. */
        new Thread()
        {
            @Override
            public void run()
            {
                try
                {
                    Thread.sleep(30000L);
                }
                catch (InterruptedException failure)
                {
                    failure.printStackTrace();
                }
                System.out.println("FORCING EXIT!");
                System.exit(0);
            }
        }.start();
        if (game != null)
        {
            game.stop();
            bridge.setActive(false);
            game.destroy();
        }
        System.exit(0);
    }

    @Override
    public void windowActivated(WindowEvent event)
    {
    }

    @Override
    public void windowClosed(WindowEvent event)
    {
    }

    @Override
    public void windowDeactivated(WindowEvent event)
    {
    }

    @Override
    public void windowDeiconified(WindowEvent event)
    {
    }

    @Override
    public void windowIconified(WindowEvent event)
    {
    }

    @Override
    public void windowOpened(WindowEvent event)
    {
    }

    /** The browser half of the applet contract, answering the game applet's stub calls. */
    private static final class Bridge implements AppletStub
    {
        private final Applet game;
        private final Map<String, String> parameters = new TreeMap<String, String>();
        private boolean active;

        Bridge(Applet game)
        {
            this.game = game;
        }

        void setParameter(String name, String value)
        {
            parameters.put(name, value);
        }

        void setActive(boolean active)
        {
            this.active = active;
        }

        @Override
        public boolean isActive()
        {
            return active;
        }

        @Override
        public String getParameter(String name)
        {
            return parameters.get(name);
        }

        @Override
        public AppletContext getAppletContext()
        {
            return null;
        }

        @Override
        public void appletResize(int width, int height)
        {
            game.resize(width, height);
        }

        @Override
        public URL getCodeBase()
        {
            try
            {
                return new URL("http://www.minecraft.net/game/");
            }
            catch (MalformedURLException failure)
            {
                failure.printStackTrace();
            }
            return null;
        }

        @Override
        public URL getDocumentBase()
        {
            try
            {
                String name = game.getClass().getCanonicalName();
                if (name != null && name.startsWith("com.mojang"))
                    return new URL("http", "www.minecraft.net", 80, "/game/", null);
                return new URL("http://www.minecraft.net/game/");
            }
            catch (MalformedURLException failure)
            {
                failure.printStackTrace();
            }
            return null;
        }
    }
}
