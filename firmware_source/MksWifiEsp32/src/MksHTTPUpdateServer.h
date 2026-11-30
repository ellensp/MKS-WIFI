#ifndef __HTTP_UPDATE_SERVER_H
#define __HTTP_UPDATE_SERVER_H

// The firmware image this build accepts at /update_sketch
#define FIRMWARE_FILE_NAME "MksWifi_ESP32.bin"

//class ESP8266WebServer;
class WebServer;

class MksHTTPUpdateServer
{
  private:
    bool _serial_output;
   // ESP8266WebServer *_server;
    WebServer *_server;
    static const char *_serverIndex;
    static const char *_failedResponse;
    static const char *_successResponse;
    char * _username;
    char * _password;
    bool _authenticated;
  public:
    MksHTTPUpdateServer(bool serial_debug=false);

  //  void setup(ESP8266WebServer *server)
    void setup(WebServer *server)
    {
      setup(server, NULL, NULL);
    }

    //void setup(ESP8266WebServer *server, const char * path)


    //void setup(ESP8266WebServer *server, const char * username, const char * password)


    //void setup(ESP8266WebServer *server, const char * path, const char * username, const char * password);
    void setup(WebServer *server,  const char * username, const char * password);
};


#endif
