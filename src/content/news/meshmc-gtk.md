---
title: MeshMC on GTK?
description: The renewed growth of MeshMC.
date: 2026-12-05
tags:
  - News
  - GTK
  - Port
---

Hey! How are you? I hope you’re doing well, because in a moment, I’m going to completely drain your mind and wits.

If you’re ready, I’m diving straight into the topic: MeshMC has been rewritten using GTK.

It’s really not a joke. Just listen.

I’ve been using GNOME for a long time. Honestly, Qt applications run like absolute garbage on GNOME, it used to drive me crazy every time I opened MeshMC. I figured I’d either port it to GTK or just throw myself off a cliff (joking, of course!). So, I chose to port it to GTK. But GTK doesn’t work very well on Windows; the hardware acceleration isn’t great, and it doesn’t look quite "native" enough. Because of this, I’ve decided not to retire the Qt version. The Qt version will remain active and continue to be supported on Windows, macOS, and Linux. As for the GTK version, while the Windows support isn’t ideal, I will be providing support for it on macOS and Linux.

So, what’s different?

* I’ve taken away your freedom to choose a theme, of course.
* The look is completely different. I’ve also revamped the design language.
* I aimed for GNOME HIG compliance.
* I kept only 2 subprojects in the repository and discarded the rest.
* I chose the C language; I selected GLib, GTK4, libarchive, libsoup, libxml, and a few other libraries.
* I migrated it to the Meson build system.
* I will not provide a compiled binary.
* The appearance no longer resembles other MultiMC forks.
