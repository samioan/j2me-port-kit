package com.mascotcapsule.micro3d.v3;

/** -Doracle.dump3d=DIR: the oracle saves every model, animation and texture the game loads (a test corpus). */
final class Dump {
    private static int n;
    static void save(String kind, byte[] data) {
        String dir = System.getProperty("oracle.dump3d");
        if (dir == null || data == null) return;
        try {
            java.nio.file.Files.createDirectories(java.nio.file.Paths.get(dir));
            java.nio.file.Files.write(java.nio.file.Paths.get(dir, String.format("%04d.%s", n++, kind)), data);
        } catch (java.io.IOException e) {
            throw new RuntimeException(e);
        }
    }
    static byte[] resource(String name) throws java.io.IOException {
        if (name == null) throw new NullPointerException();
        java.io.InputStream in = oracle.OracleSyst.resource(Dump.class, name.startsWith("/") ? name : "/" + name);
        if (in == null) throw new java.io.IOException("missing resource " + name);
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        for (int k; (k = in.read(buf)) > 0;) out.write(buf, 0, k);
        return out.toByteArray();
    }
}
