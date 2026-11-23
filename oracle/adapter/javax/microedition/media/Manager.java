package javax.microedition.media;

import java.io.InputStream;

public final class Manager {
    public static Player createPlayer(InputStream in, String type) throws java.io.IOException, MediaException {
        if (in == null) throw new NullPointerException();
        // sampled audio by its RIFF header or its type, as the native Manager::createPlayer
        final int[] head = new int[4];
        int n = 0;
        for (int b; (b = in.read()) >= 0; n++) if (n < 4) head[n] = b;
        final boolean riff = n >= 4 && head[0] == 'R' && head[1] == 'I' && head[2] == 'F' && head[3] == 'F';
        return new PlayerImpl(riff || (type != null && type.indexOf("wav") >= 0));
    }
    public static void playTone(int n, int d, int v) {}
}
