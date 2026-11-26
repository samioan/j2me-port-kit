package javax.microedition.lcdui;

public class Alert extends Screen {
    public static final int FOREVER = -2;
    String text;
    AlertType type;
    int timeout = 2000;
    public Alert(String title) { this.title = title; }
    public Alert(String title, String text, Image image, AlertType type) { this.title = title; this.text = text; this.type = type; }
    public String getString() { return text; }
    public void setString(String s) { text = s; }
    public int getTimeout() { return timeout; }
    public void setTimeout(int t) { timeout = t; }
    public int getDefaultTimeout() { return 2000; }
    public AlertType getType() { return type; }
    public void setType(AlertType t) { type = t; }
}
