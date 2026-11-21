package com.mascotcapsule.micro3d.v3;

/**
 * Oracle-only Graphics3D: drawing is a no-op; the argument checks kit/runtime/micro3d.cpp makes
 * (a null figure, layout or bound target throws) happen here too.
 */
public class Graphics3D {
    public static final int COMMAND_LIST_VERSION_1_0 = -33554432, COMMAND_END = Integer.MIN_VALUE, COMMAND_NOP = -2130706432,
        COMMAND_FLUSH = -2113929216, COMMAND_ATTRIBUTE = -2097152000, COMMAND_CLIP = -2080374784,
        COMMAND_CENTER = -2063597568, COMMAND_TEXTURE = -2046820352, COMMAND_AFFINE_INDEX = -2030043136,
        COMMAND_PARALLEL_SCALE = -1879048192, COMMAND_PARALLEL_SIZE = -1862270976,
        COMMAND_PERSPECTIVE_FOV = -1845493760, COMMAND_PERSPECTIVE_WH = -1828716544,
        COMMAND_AMBIENT_LIGHT = -1610612736, COMMAND_DIRECTION_LIGHT = -1593835520, COMMAND_THRESHOLD = -1358954496,
        PRIMITVE_POINTS = 16777216, PRIMITVE_LINES = 33554432, PRIMITVE_TRIANGLES = 50331648,
        PRIMITVE_QUADS = 67108864, PRIMITVE_POINT_SPRITES = 83886080,
        ENV_ATTR_LIGHTING = 1, ENV_ATTR_SPHERE_MAP = 2, ENV_ATTR_TOON_SHADING = 4, ENV_ATTR_SEMI_TRANSPARENT = 8,
        PATTR_LIGHTING = 1, PATTR_SPHERE_MAP = 2, PATTR_COLORKEY = 16, PATTR_BLEND_NORMAL = 0, PATTR_BLEND_HALF = 32,
        PATTR_BLEND_ADD = 64, PATTR_BLEND_SUB = 96, PDATA_NORMAL_NONE = 0, PDATA_NORMAL_PER_FACE = 512,
        PDATA_NORMAL_PER_VERTEX = 768, PDATA_COLOR_NONE = 0, PDATA_COLOR_PER_COMMAND = 1024,
        PDATA_COLOR_PER_FACE = 2048, PDATA_TEXURE_COORD_NONE = 0, PDATA_TEXURE_COORD = 12288;
    private Object target;
    public Graphics3D() {}
    public final void bind(javax.microedition.lcdui.Graphics graphics) {
        if (graphics == null) throw new NullPointerException();
        if (target != null) throw new IllegalStateException("already bound");
        target = graphics;
    }
    public final void release(javax.microedition.lcdui.Graphics graphics) {
        if (graphics == null) throw new NullPointerException();
        target = null;
    }
    public final void flush() {
        if (target == null) throw new IllegalStateException("not bound");
    }
    public final void dispose() { target = null; }
    public final void renderFigure(Figure figure, int x, int y, FigureLayout layout, Effect3D effect) {
        if (figure == null || layout == null || effect == null) throw new NullPointerException();
        if (target == null) throw new IllegalStateException("not bound");
    }
    public final void drawFigure(Figure figure, int x, int y, FigureLayout layout, Effect3D effect) {
        renderFigure(figure, x, y, layout, effect);
        flush();
    }
    public final void renderPrimitives(Texture texture, int x, int y, FigureLayout layout, Effect3D effect, int command,
                                       int numPrimitives, int[] vertexCoords, int[] normals, int[] textureCoords, int[] colors) {
        if (layout == null || effect == null || vertexCoords == null) throw new NullPointerException();
        if (target == null) throw new IllegalStateException("not bound");
    }
    public final void drawCommandList(Texture[] textures, int x, int y, FigureLayout layout, Effect3D effect, int[] commandlist) {
        if (layout == null || effect == null || commandlist == null) throw new NullPointerException();
    }
    public final void drawCommandList(Texture texture, int x, int y, FigureLayout layout, Effect3D effect, int[] commandlist) {
        drawCommandList(texture == null ? null : new Texture[]{texture}, x, y, layout, effect, commandlist);
    }
}
