package io.github.mmdosduo;

import org.libsdl.app.SDLActivity;

/* SDL runs client/main.c's main() in libmain.so */
public class MainActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }
}
