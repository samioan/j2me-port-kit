package javax.microedition.io;

public interface HttpConnection extends ContentConnection {
    String HEAD = "HEAD", GET = "GET", POST = "POST";
    int HTTP_OK = 200, HTTP_MULT_CHOICE = 300, HTTP_NOT_FOUND = 404;
    void setRequestMethod(String method) throws java.io.IOException;
    void setRequestProperty(String key, String value) throws java.io.IOException;
    int getResponseCode() throws java.io.IOException;
    String getHeaderField(String name) throws java.io.IOException;
}
