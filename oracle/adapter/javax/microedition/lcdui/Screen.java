package javax.microedition.lcdui;

/**
 * The high-level screens (Form, Alert), as midp.h's Screen: while one is current the canvas is hidden
 * (isShown false; repaint and serviceRepaints do nothing) and key events go to it (EngineOracle):
 * a printable character code types into the Form's first TextField, -8 (Clear) or 8 deletes the last
 * character, -5/-6/10/13 fire the first command and -7 the second, through commandAction.
 */
public abstract class Screen extends Displayable {
    public static boolean current() { return Display.shown instanceof Screen; }

    public void oracleKey(int code, boolean down) {
        if (!down) return;
        if (code == -8 || code == 8) erase();
        else if (code == -5 || code == -6 || code == 10 || code == 13) fire(0);
        else if (code == -7) fire(commands.size() > 1 ? 1 : 0);
        else if (code >= 32 && code <= 126) typed(code);
    }

    void fire(int index) {
        if (index >= commands.size() || listener == null) return;
        listener.commandAction(commands.get(index), this);
    }

    void typed(int code) {}
    void erase() {}
}
