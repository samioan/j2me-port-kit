package javax.microedition.lcdui;

public class Form extends Screen {
    final java.util.ArrayList<Item> items = new java.util.ArrayList<>();
    public Form(String title) { this.title = title; }
    public int append(Item item) { items.add(item); return items.size() - 1; }
    public int append(String s) { return append(new StringItem(null, s)); }
    public Item get(int i) { return items.get(check(i)); }
    public void set(int i, Item item) { items.set(check(i), item); }
    public void insert(int i, Item item) {
        if (i < 0 || i > items.size()) throw new IndexOutOfBoundsException();
        items.add(i, item);
    }
    public void delete(int i) { items.remove(check(i)); }
    public void deleteAll() { items.clear(); }
    public int size() { return items.size(); }
    private int check(int i) {
        if (i < 0 || i >= items.size()) throw new IndexOutOfBoundsException();
        return i;
    }
    TextField field() {
        for (Item it : items) if (it instanceof TextField) return (TextField) it;
        return null;
    }
    @Override void typed(int code) { TextField f = field(); if (f != null) f.typed(code); }
    @Override void erase() { TextField f = field(); if (f != null && f.text.length() > 0) f.text.setLength(f.text.length() - 1); }
}
