package javax.microedition.m3g;

public class VertexBuffer extends Object3D {
    VertexArray positions, normals, colors;
    final VertexArray[] texCoords = new VertexArray[Appearance.TEXTURE_UNITS];
    int defaultColor = 0xFFFFFFFF;
    public VertexBuffer() {}
    void references(java.util.Vector out) {
        super.references(out);
        if (positions != null) out.addElement(positions);
        if (normals != null) out.addElement(normals);
        if (colors != null) out.addElement(colors);
        for (int i = 0; i < texCoords.length; i++) if (texCoords[i] != null) out.addElement(texCoords[i]);
    }
    /** The vertex count every array must share (0 while there is none). */
    int count(VertexArray except) {
        VertexArray[] all = {positions, normals, colors, texCoords[0], texCoords[1]};
        for (int i = 0; i < all.length; i++) if (all[i] != null && all[i] != except) return all[i].count;
        return 0;
    }
    private void sameCount(VertexArray a, VertexArray replaced) {
        int n = count(replaced);
        if (a != null && n != 0 && a.count != n) throw new IllegalArgumentException();
    }
    public int getVertexCount() { return count(null); }
    public void setPositions(VertexArray a, float scale, float[] bias) {
        if (a != null && a.components != 3) throw new IllegalArgumentException();
        if (a != null && bias != null && bias.length < 3) throw new IllegalArgumentException();
        sameCount(a, positions);
        positions = a;
    }
    public void setTexCoords(int index, VertexArray a, float scale, float[] bias) {
        if (index < 0 || index >= texCoords.length) throw new IndexOutOfBoundsException();
        if (a != null && a.components != 2 && a.components != 3) throw new IllegalArgumentException();
        if (a != null && bias != null && bias.length < a.components) throw new IllegalArgumentException();
        sameCount(a, texCoords[index]);
        texCoords[index] = a;
    }
    public void setNormals(VertexArray a) {
        if (a != null && a.components != 3) throw new IllegalArgumentException();
        sameCount(a, normals);
        normals = a;
    }
    public void setColors(VertexArray a) {
        if (a != null && (a.size != 1 || (a.components != 3 && a.components != 4))) throw new IllegalArgumentException();
        sameCount(a, colors);
        colors = a;
    }
    public VertexArray getPositions(float[] scaleBias) { return positions; }
    public VertexArray getTexCoords(int index, float[] scaleBias) {
        if (index < 0 || index >= texCoords.length) throw new IndexOutOfBoundsException();
        return texCoords[index];
    }
    public VertexArray getNormals() { return normals; }
    public VertexArray getColors() { return colors; }
    public void setDefaultColor(int argb) { defaultColor = argb; }
    public int getDefaultColor() { return defaultColor; }
}
