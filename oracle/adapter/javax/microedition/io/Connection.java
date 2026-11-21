package javax.microedition.io;

/** Oracle-only Generic Connection Framework: the port has no network, Connector.open always fails. */
public interface Connection {
    void close() throws java.io.IOException;
}
