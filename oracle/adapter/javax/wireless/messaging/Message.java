package javax.wireless.messaging;

/** WMA (JSR-120), present on the phones these games ran on: games probe for it with Class.forName
 *  (Orcs & Elves II). Nothing sends messages; the native runtime's Class.forName always succeeds. */
public interface Message {
    String getAddress();
    void setAddress(String address);
    java.util.Date getTimestamp();
}
