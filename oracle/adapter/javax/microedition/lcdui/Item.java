package javax.microedition.lcdui;

public abstract class Item {
    String label;
    Item(String label) { this.label = label; }
    public String getLabel() { return label; }
    public void setLabel(String l) { label = l; }
}
