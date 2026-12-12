package io.github.mmdosduo;

import android.content.Context;
import android.content.Intent;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

import org.libsdl.app.SDLActivity;

/* SDL runs platform/main.c's main() in libmain.so.
 *
 * LauncherActivity (the app's start) has the game data and starts us with the game to play
 * (EXTRA_GAME: "mm1" or "mm3", main.c's argument for starting it at once). "Game data..." on the
 * game list opens the launcher again (pickGameFolder, called from C); when we come back, main.c
 * looks for the games again (nativeGameFolderStatus) and starts the one Play was pressed for
 * (nativeRequestGame).
 *
 * The touch controls (TouchControlsView, platform/android_touch.c) lie over SDL's surface. Touch
 * controls on Auto: they start hidden when a gamepad is connected (a handheld's built-in one
 * included), go when one is used and come back when the screen is touched. Gamepads themselves
 * are SDL's (main.c): Select/Back opens the settings. */
public class MainActivity extends SDLActivity implements InputManager.InputDeviceListener {
    static final String EXTRA_GAME = "game";
    /* the game runs (this activity is there): the launcher brings it back rather than starting it */
    static volatile boolean running;

    private TouchControlsView touch;
    private boolean launcherOpen;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    /* the game to start at once, from the launcher */
    @Override
    protected String[] getArguments() {
        String game = getIntent() != null ? getIntent().getStringExtra(EXTRA_GAME) : null;
        return game != null ? new String[] { game } : new String[0];
    }

    public static native void nativeGameFolderStatus(int busy, String message);
    public static native void nativeRequestGame(String game);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        running = true;
        if (mLayout == null || mBrokenLibraries) return;
        touch = new TouchControlsView(this);
        mLayout.addView(touch, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        touch.setMenuListener(new TouchControlsView.MenuListener() {
            @Override public void onMenuRequested() {           /* F12: the settings */
                onNativeKeyDown(KeyEvent.KEYCODE_F12);
                onNativeKeyUp(KeyEvent.KEYCODE_F12);
            }
        });
        InputManager im = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (im != null) im.registerInputDeviceListener(this, null);
        touch.setGamepadInUse(anyGamepadConnected());
    }

    @Override
    protected void onDestroy() {
        running = false;
        InputManager im = (InputManager) getSystemService(Context.INPUT_SERVICE);
        if (im != null && touch != null) im.unregisterInputDeviceListener(this);
        super.onDestroy();
    }

    /* called from C, on SDL's thread: "Game data..." on the game list */
    public void pickGameFolder() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                launcherOpen = true;
                Intent i = new Intent(MainActivity.this, LauncherActivity.class);
                i.putExtra(LauncherActivity.EXTRA_SHOW_PICKER, true);
                startActivity(i);
            }
        });
    }

    /* Play in the launcher while we run */
    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        String game = intent.getStringExtra(EXTRA_GAME);
        if (game != null && !mBrokenLibraries) {
            launcherOpen = false;
            String status = LauncherActivity.lastStatus;
            LauncherActivity.lastStatus = null;
            nativeGameFolderStatus(0, status != null ? status : "");
            nativeRequestGame(game);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (launcherOpen && !mBrokenLibraries) {    /* back from the launcher (Back there): look again */
            launcherOpen = false;
            String status = LauncherActivity.lastStatus;
            LauncherActivity.lastStatus = null;
            nativeGameFolderStatus(0, status != null ? status : "");
        }
    }

    // SDL hides the system bars when its window goes full screen; again whenever we get focus back,
    // and on the overlay too (the window takes the flags of all its views together).
    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemBars();
    }

    private void hideSystemBars() {
        int flags = View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE;
        getWindow().getDecorView().setSystemUiVisibility(flags);
        if (touch != null) touch.setSystemUiVisibility(flags);
    }

    // ---- a gamepad in use hides the touch controls (Auto) ----

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (touch != null && isGamepadSource(event.getSource()) && event.getAction() == KeyEvent.ACTION_DOWN)
            touch.setGamepadInUse(true);
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (touch != null && isGamepadSource(event.getSource()) && event.getAction() == MotionEvent.ACTION_MOVE) {
            for (int axis : new int[] { MotionEvent.AXIS_X, MotionEvent.AXIS_Y, MotionEvent.AXIS_Z,
                    MotionEvent.AXIS_RZ, MotionEvent.AXIS_HAT_X, MotionEvent.AXIS_HAT_Y }) {
                if (Math.abs(event.getAxisValue(axis)) > 0.5f) {
                    touch.setGamepadInUse(true);
                    break;
                }
            }
        }
        return super.dispatchGenericMotionEvent(event);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        if (touch != null && isGamepad(InputDevice.getDevice(deviceId))) touch.setGamepadInUse(true);
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        if (touch != null && !anyGamepadConnected()) touch.setGamepadInUse(false);
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
    }

    private static boolean isGamepadSource(int source) {
        return (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
                || (source & InputDevice.SOURCE_DPAD) == InputDevice.SOURCE_DPAD;
    }

    private static boolean isGamepad(InputDevice device) {
        if (device == null || device.isVirtual()) return false;
        int s = device.getSources();
        return (s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
    }

    private static boolean anyGamepadConnected() {
        for (int id : InputDevice.getDeviceIds())
            if (isGamepad(InputDevice.getDevice(id))) return true;
        return false;
    }
}
