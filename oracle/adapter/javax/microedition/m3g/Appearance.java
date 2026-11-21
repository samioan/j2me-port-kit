package javax.microedition.m3g;

public class Appearance extends Object3D {
    static final int TEXTURE_UNITS = 2;
    int layer;
    CompositingMode compositing;
    Fog fog;
    PolygonMode polygon;
    Material material;
    final Texture2D[] textures = new Texture2D[TEXTURE_UNITS];
    public Appearance() {}
    void references(java.util.Vector out) {
        super.references(out);
        if (compositing != null) out.addElement(compositing);
        if (fog != null) out.addElement(fog);
        if (polygon != null) out.addElement(polygon);
        if (material != null) out.addElement(material);
        for (int i = 0; i < textures.length; i++) if (textures[i] != null) out.addElement(textures[i]);
    }
    public void setLayer(int l) {
        if (l < -63 || l > 63) throw new IndexOutOfBoundsException();
        layer = l;
    }
    public int getLayer() { return layer; }
    public void setFog(Fog f) { fog = f; }
    public Fog getFog() { return fog; }
    public void setPolygonMode(PolygonMode p) { polygon = p; }
    public PolygonMode getPolygonMode() { return polygon; }
    public void setCompositingMode(CompositingMode c) { compositing = c; }
    public CompositingMode getCompositingMode() { return compositing; }
    public void setTexture(int index, Texture2D t) {
        if (index < 0 || index >= TEXTURE_UNITS) throw new IndexOutOfBoundsException();
        textures[index] = t;
    }
    public Texture2D getTexture(int index) {
        if (index < 0 || index >= TEXTURE_UNITS) throw new IndexOutOfBoundsException();
        return textures[index];
    }
    public void setMaterial(Material m) { material = m; }
    public Material getMaterial() { return material; }
}
