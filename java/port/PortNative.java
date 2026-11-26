import javax.microedition.lcdui.Graphics;

/**
 * Compile-time stand-in for native hooks (implemented by the kit: runtime/midp.cpp records the layer
 * markers, host/host_win32.cpp answers the settings calls). j2pk translate adds it and does
 * not translate this class.
 *
 * Layer markers label the draw calls that follow so the host can interpolate presentation between
 * simulation ticks; they never touch game state. The settings calls let the in-game options menu
 * (PortMenu) read and change host settings.
 */
final class PortNative {
   /** Following draws are fixed to the screen (HUD, panels, bars). */
   static void layerScreen() {
   }

   /** Following draws move with the world; (originX, originY) is where world (0,0) lands on screen. */
   static void layerWorld(int originX, int originY) {
   }

   /** A tile layer with its own scroll rate; id distinguishes far (0), middle (2) and main (1). */
   static void layerTiles(int id, int originX, int originY) {
   }

   /** Following draws belong to one actor drawn at this screen position. */
   static void layerActor(Object actor, int screenX, int screenY) {
   }

   /** A scroll buffer the world is blitted from with wrap-around (period w x h). */
   static void tileBuffer(javax.microedition.lcdui.Image image, int w, int h) {
   }

   /**
    * The screen outside columns [left, right) (a level narrower than the wide screen): a blurred,
    * darkened copy of the level, scaled by fade / 256. Works on the target's pixels; recorded, so
    * replayed frames redo it.
    */
   static void sides(Graphics g, int left, int right, int fade) {
   }

   /**
    * Number of settings pages: 0 display, 1 audio, 2 keyboard, 3 gamepad, 4 controls (input
    * smoothing), and on Android 5 touch. A menu lists pageName(0 .. pageCount() - 1).
    */
   static int pageCount() {
      return 0;
   }

   static String pageName(int page) {
      return null;
   }

   /** Number of entries on a settings page. */
   static int settingCount(int page) {
      return 0;
   }

   static String settingName(int page, int index) {
      return null;
   }

   static String settingValue(int page, int index) {
      return null;
   }

   /** direction: -1 / +1 to step a value, 0 to activate (toggle, or start capturing a key or button). */
   static void settingChange(int page, int index, int direction) {
   }

   /** True while the host is waiting for the key or button to bind. */
   static boolean settingCapturing() {
      return false;
   }

   static void settingsClosed() {
   }

   /**
    * Whether the game draws and hit-tests its own on-screen touch controls now. A port wraps that code in
    * {@code if (PortNative.gameTouchControls())} and sets GAME_OWN_TOUCH_CONTROLS 1 (game_host.h); the
    * host answers from GAME'S TOUCH CONTROLS. True here, so the oracle runs the original code.
    */
   static boolean gameTouchControls() {
      return true;
   }
}
