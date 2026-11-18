package javax.microedition.rms;

public interface RecordEnumeration {
    int numRecords();
    boolean hasNextElement();
    int nextRecordId() throws InvalidRecordIDException;
    byte[] nextRecord() throws RecordStoreException;
    void reset();
    void destroy();
}
