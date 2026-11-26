package javax.microedition.lcdui;

/** As midp.h's TextField: typed characters are checked against the constraints and the size. */
public class TextField extends Item {
    public static final int ANY = 0, EMAILADDR = 1, NUMERIC = 2, PHONENUMBER = 3, URL = 4, DECIMAL = 5,
        PASSWORD = 0x10000, UNEDITABLE = 0x20000, SENSITIVE = 0x40000, NON_PREDICTIVE = 0x80000,
        INITIAL_CAPS_WORD = 0x100000, INITIAL_CAPS_SENTENCE = 0x200000, CONSTRAINT_MASK = 0xFFFF;
    final StringBuffer text = new StringBuffer();
    int maxSize, constraints;

    public TextField(String label, String text, int maxSize, int constraints) {
        super(label);
        if (maxSize <= 0) throw new IllegalArgumentException();
        this.maxSize = maxSize;
        this.constraints = constraints;
        setString(text);
    }
    public String getString() { return text.toString(); }
    public void setString(String t) {
        String v = t != null ? t : "";
        if (v.length() > maxSize) throw new IllegalArgumentException();
        text.setLength(0);
        text.append(v);
    }
    public int size() { return text.length(); }
    public int getMaxSize() { return maxSize; }
    public int setMaxSize(int m) {
        if (m <= 0) throw new IllegalArgumentException();
        maxSize = m;
        if (text.length() > m) text.setLength(m);
        return m;
    }
    public int getConstraints() { return constraints; }
    public void setConstraints(int c) { constraints = c; }
    public int getCaretPosition() { return size(); }

    void typed(int code) {
        if ((constraints & UNEDITABLE) != 0 || text.length() >= maxSize) return;
        int kind = constraints & CONSTRAINT_MASK;
        boolean digit = code >= '0' && code <= '9';
        if (kind == NUMERIC && !digit && !(code == '-' && text.length() == 0)) return;
        if (kind == PHONENUMBER && !digit && code != '+' && code != '*' && code != '#') return;
        if (kind == DECIMAL && !digit && code != '.' && !(code == '-' && text.length() == 0)) return;
        text.append((char) code);
    }
}
