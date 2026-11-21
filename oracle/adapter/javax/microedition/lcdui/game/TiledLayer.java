package javax.microedition.lcdui.game;

import javax.microedition.lcdui.Graphics;
import javax.microedition.lcdui.Image;

/** Oracle-only TiledLayer (MIDP 2.0): the cells and animated tiles, as the native runtime has them. */
public class TiledLayer extends Layer {
    final int columns, rows;
    int tileW, tileH, staticTiles;
    final int[] cells;
    int[] animated = new int[0];
    Image image;

    public TiledLayer(int cols, int rws, Image img, int tw, int th) {
        super(cols < 1 || tw < 1 ? 0 : cols * tw, rws < 1 || th < 1 ? 0 : rws * th);
        if (img == null) throw new NullPointerException();
        if (cols < 1 || rws < 1 || tw < 1 || th < 1 || img.getWidth() % tw != 0 || img.getHeight() % th != 0)
            throw new IllegalArgumentException();
        columns = cols; rows = rws;
        cells = new int[cols * rws];
        image = img; tileW = tw; tileH = th;
        staticTiles = (img.getWidth() / tw) * (img.getHeight() / th);
    }
    public void setStaticTileSet(Image img, int tw, int th) {
        if (img == null) throw new NullPointerException();
        if (tw < 1 || th < 1 || img.getWidth() % tw != 0 || img.getHeight() % th != 0) throw new IllegalArgumentException();
        int n = (img.getWidth() / tw) * (img.getHeight() / th);
        if (n < staticTiles) {
            for (int i = 0; i < cells.length; i++) cells[i] = 0;
            animated = new int[0];
        }
        image = img; tileW = tw; tileH = th; staticTiles = n;
        width = columns * tw; height = rows * th;
    }
    public int createAnimatedTile(int staticIndex) {
        if (staticIndex < 0 || staticIndex > staticTiles) throw new IndexOutOfBoundsException();
        int[] a = new int[animated.length + 1];
        System.arraycopy(animated, 0, a, 0, animated.length);
        a[animated.length] = staticIndex;
        animated = a;
        return -animated.length;
    }
    public void setAnimatedTile(int index, int staticIndex) {
        if (index >= 0 || -index > animated.length || staticIndex < 0 || staticIndex > staticTiles) throw new IndexOutOfBoundsException();
        animated[-index - 1] = staticIndex;
    }
    public int getAnimatedTile(int index) {
        if (index >= 0 || -index > animated.length) throw new IndexOutOfBoundsException();
        return animated[-index - 1];
    }
    private void checkIndex(int index) {
        if (index > staticTiles || -index > animated.length) throw new IndexOutOfBoundsException();
    }
    public void setCell(int col, int row, int index) {
        if (col < 0 || col >= columns || row < 0 || row >= rows) throw new IndexOutOfBoundsException();
        checkIndex(index);
        cells[row * columns + col] = index;
    }
    public int getCell(int col, int row) {
        if (col < 0 || col >= columns || row < 0 || row >= rows) throw new IndexOutOfBoundsException();
        return cells[row * columns + col];
    }
    public void fillCells(int col, int row, int numCols, int numRows, int index) {
        if (numCols < 0 || numRows < 0) throw new IllegalArgumentException();
        if (col < 0 || row < 0 || col + numCols > columns || row + numRows > rows) throw new IndexOutOfBoundsException();
        checkIndex(index);
        for (int r = row; r < row + numRows; r++)
            for (int c = col; c < col + numCols; c++) cells[r * columns + c] = index;
    }
    public final int getCellWidth() { return tileW; }
    public final int getCellHeight() { return tileH; }
    public final int getColumns() { return columns; }
    public final int getRows() { return rows; }
    public final void paint(Graphics g) {
        if (g == null) throw new NullPointerException();
    }
}
