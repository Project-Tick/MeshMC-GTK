# Vendored libraries and Java helpers

This folder documents the vendored libraries and the Java helpers needed for other parts to work.

## hoedown
Hoedown is a revived fork of Sundown, the Markdown parser based on the original code of the Upskirt library by Natacha Porté.

See [github repo](https://github.com/hoedown/hoedown).

## javacheck
A trivial Java tool that prints the identity of the JVM that runs it: version, architecture and vendor, one `key=value` line each. The launcher uses it to validate a Java installation, because a JVM that cannot run this class cannot run the game either.

Part of MeshMC, available under the GNU General Public License version 2 or later.

## launcher
The Java launcher part for Minecraft, written for MeshMC.

It:
* Starts a process
* Waits for a launch script on stdin
* Consumes the launch script you feed it
* Proceeds with the game launch when it gets the `launch` command

This means the process is essentially idle until the final command is sent. You can, for example, attach a profiler before you send it.

The script is a stream of `key value` lines: `mainClass` selects the game entry point, `param` lines become the game arguments, `cp` lines describe the classpath, `natives` points at the native libraries, `userName` and `sessionId` carry the account, `windowTitle` and `windowParams` size the game window, `traits` select launch behavior such as the applet wrapper for applet-era versions, and `launcher onesix` picks the launch implementation.

A minimal script:

```
mainClass net.minecraft.client.main.Main
param --username
param Player
param --width
param 854
param --height
param 480
userName Player
sessionId token
windowTitle MeshMC
windowParams 854x480
natives /path/to/natives
cp /path/to/minecraft.jar
launcher onesix
launch
```

Part of MeshMC, available under the GNU General Public License version 2 or later.

## tomlc99

A TOML language parser. Used by Forge 1.14+ to store mod metadata.

See [github repo](https://github.com/cktan/tomlc99).

Licenced under the MIT licence.
