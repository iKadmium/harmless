// SPDX-License-Identifier: GPL-3.0-or-later
// Additional permission under GPLv3 section 7: see LICENSING.md

package io.github.ikadmium.harmless.probe;

import org.libsdl.app.SDLActivity;

public class ProbeActivity extends SDLActivity {
    // SDL is linked into libmain.so, so there is no libSDL3.so to load.
    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }
}
