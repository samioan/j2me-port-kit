package javax.microedition.m3g;

/** Float matrix helpers shared by Transform and Transformable (m3g.cpp has the same). */
final class M {
    private M() {}
    static void mul(float[] a, float[] b, float[] out) {
        float[] r = new float[16];
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++)
                r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
        System.arraycopy(r, 0, out, 0, 16);
    }
    static float[] rotation(float angle, float ax, float ay, float az) {
        float len = (float) Math.sqrt(ax * ax + ay * ay + az * az);
        if (angle == 0 || len == 0) return new float[]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        double a = Math.toRadians(angle);
        float h = (float) Math.sin(a / 2) / len;
        return quat(ax * h, ay * h, az * h, (float) Math.cos(a / 2));
    }
    static float[] quat(float x, float y, float z, float w) {
        float n = (float) Math.sqrt(x * x + y * y + z * z + w * w);
        x /= n; y /= n; z /= n; w /= n;
        return new float[]{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0,
                           2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0,
                           2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0, 0, 0, 0, 1};
    }
    static boolean invert(float[] m, float[] inv) {
        double[] a = new double[16];
        for (int i = 0; i < 16; i++) a[i] = m[i];
        double[] r = new double[16];
        for (int i = 0; i < 4; i++) r[i * 5] = 1;
        for (int c = 0; c < 4; c++) {
            int p = c;
            for (int i = c + 1; i < 4; i++) if (Math.abs(a[i * 4 + c]) > Math.abs(a[p * 4 + c])) p = i;
            if (a[p * 4 + c] == 0) return false;
            for (int k = 0; k < 4; k++) {
                double t = a[c * 4 + k]; a[c * 4 + k] = a[p * 4 + k]; a[p * 4 + k] = t;
                t = r[c * 4 + k]; r[c * 4 + k] = r[p * 4 + k]; r[p * 4 + k] = t;
            }
            double d = a[c * 4 + c];
            for (int k = 0; k < 4; k++) { a[c * 4 + k] /= d; r[c * 4 + k] /= d; }
            for (int i = 0; i < 4; i++) {
                if (i == c) continue;
                double f = a[i * 4 + c];
                for (int k = 0; k < 4; k++) { a[i * 4 + k] -= f * a[c * 4 + k]; r[i * 4 + k] -= f * r[c * 4 + k]; }
            }
        }
        for (int i = 0; i < 16; i++) inv[i] = (float) r[i];
        return true;
    }
}
