# Report for Mesa: contexts leave memory behind when they are destroyed (zink on NVK)

Written to be sent upstream, not sent: that is the owner's decision (it needs an account at gitlab.freedesktop.org). Everything from
"Title" on can be pasted as it is; attach `tools/dev/egl-context-leak.c`.

What Shelf does about it meanwhile: each window gives up its context at most three times, then it keeps it; a rarely used panel
that has been taken down three times stays for good (`shell/backend/surfacememory.h`, `shell/OnDemand.qml`). `tools/dev/soak.sh` shows
whether memory levels off.

Tried and dropped: handing the context of a closed window on to the next window. It stops the leak, but KWin then ended the
connection now and then ("wp_linux_drm_syncobj_surface_v1: error 1: Surface got destroyed already"): 1 of 60 runs of 300 windows with
every core busy, even with extra drawing in between, against 0 of 40 without. A trace showed eglSwapBuffers of a new window sending
its frame to the surface of one destroyed 25 ms earlier. Likely reason, from reading Mesa's source and not proven: zink finds its
display target by the address of the wl_surface (`screen->dts` in zink_kopper.c), the kept context still holds the old window's, and
a new wl_surface can get the same address.

---

**Title:** zink/nvk: heap grows with every destroyed GL context while another context is alive

**System:** Mesa 26.3.1 (Arch Linux 1:26.3.1-3), Linux 7.3.7, NVIDIA GeForce RTX 3060 (NVK GA106), GL through zink.

**What happens:** a process that keeps one GL context and again and again creates another one, draws with it, deletes all of its
objects and destroys it grows without end. With no second context alive it doesn't, and llvmpipe doesn't either.

**How to see it:** `egl-context-leak.c`, plain EGL, surfaceless, no toolkit; heap as `mallinfo2()` counts it, 200 contexts after 20 to
warm up.

| Contexts that stay | Programs per context | Left behind per destroyed context |
|---|---|---|
| 0 | 6 | 1.2 KB |
| 1 | 1 | 37 KB |
| 1 | 6 | 38 KB |
| 1 | 12 | 35 KB |
| 3 | 6 | 38 KB |
| 1 (llvmpipe) | 6 | 0.0 KB |

It is worse in real use: Qt Quick windows, each with a render thread and a context of its own, leave 140 KB per closed window
(`tools/dev/gl-context-leak.cpp`), 8 KB when no other window is open. A desktop shell that closed its panels' contexts to save memory
grew by about 100 MB in the equivalent of eight hours.

**Where it comes from** (sampling heap profile of the Qt program; the distribution's library is stripped, so offsets into
`libgallium-26.3.1-arch1.3.so`, build id 1fa4354c0c65a36a94b672ca2071b0ce1f844858): most of what stays are 4096-byte blocks from one place:

    realloc
    +5d2eec    looks like grow_to_fit() in util/blob.c (first size 4096)
    +5d31a6
    +6f9a32
    +f7eb11
    +f80902
    +f67c06
    +f6ac6e
    +885f17
    +321f86
    +3237d7
    (draw call at the end of a frame)

So probably serialized shaders of programs that are made while drawing and aren't freed with their context. A smaller part comes from
NVK (`libvulkan_nouveau.so` +432ba9, +151bb9). The names are guesses from the code's shape; the offsets are measured.

From reading the source, not followed up: zink_context_destroy() hands the context's batch states to the screen's list of free ones,
and create_gfx_program() serializes each stage into prog->blobs, freed only with the program.

**Tried without effect:** ZINK_DEBUG=noshobj, noopt, nobgc, nopc, noreorder; ZINK_DESCRIPTORS=lazy; no shader caches; glFinish before
eglDestroyContext; different shader sources per context.

**Avoids it:** not destroying contexts.
