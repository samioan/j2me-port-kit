package javax.microedition.lcdui;

public class StringItem extends Item {
    String text;
    public StringItem(String label, String text) { super(label); this.text = text; }
    public String getText() { return text; }
    public void setText(String t) { text = t; }
}
