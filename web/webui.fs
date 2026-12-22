\ *********************************************************************
\ Terminal web pour ESP32forth
\    Filename:      webui.fs
\    Date:          22 dec 2026
\    MCU:           ESP32-WROOM / ESP32-S2 / ESP32-S3 / ESP32-C3
\    Forth:         ESP32forth VSC v1.0.5 et +
\    Origine:       web-interface de Brad Nelson (ESP32forth 7.0.7.21)
\    Copie sur la carte : /spiffs/web/webui.fs
\    Page servie :        /spiffs/web/index.phtml
\    Usage:
\       needs /spiffs/web/webui.fs
\       z" monSSID" z" monPassword" webui
\ *********************************************************************

RECORDFILE /spiffs/web/webui.fs
\ deja charge : on ignore le reste du fichier
DEFINED? web-interface [IF] 
    cr ." web-interface already available... "
    [EOF] 
[THEN]

only forth definitions
also streams also httpd
vocabulary web-interface   also web-interface definitions

2000 constant out-size
200 stream input-stream
out-size stream output-stream
create out-string out-size 1+ allot align

z" /spiffs/web/index.phtml" value HTML-file

: web-index ( -- a n ) 
    HTML-file z>s ;

: set-HTML-file ( zstring -- )
    to HTML-file ;

: handle-index
   web-index file-exists? if
      s" text/html" ok-response
      web-index file-send
   else
      notfound-response
   then
  ;

: handle-input
   begin body dup >r input-stream >stream pause r> 0= until
   out-string out-size output-stream stream>
   s" text/plain" ok-response
   out-string z>s send
;

: serve-type ( a n -- ) output-stream >stream ;
: serve-key ( -- n ) input-stream stream>ch ;

: handle1
  handleClient if
    s" /" path str= if handle-index exit then
    s" /input" path str= if handle-input exit then
    notfound-response
  then
;

: do-serve    begin handle1 pause again ;
' do-serve 1000 1000 task webserver-task

( "server" redefinit volontairement celui de httpd : alerte coupee ici )
warnings @  0 warnings !
: server ( port -- )
   server
   ['] serve-key is key
   ['] serve-type is type
   webserver-task start-task
;
warnings !  ( retablit le reglage precedent )

( login et webui sont places dans FORTH )
only forth definitions
also sockets also WiFi also web-interface

: login ( z z -- )
   WIFI_MODE_STA Wifi.mode
   WiFi.begin begin WiFi.localIP 0= while 100 ms repeat WiFi.localIP ip. cr
   z" forth" MDNS.begin if ." MDNS started" else ." MDNS failed" then cr ;
: webui ( z z -- )
  login 80 server ;

only forth definitions

cr ." web/webui.fs loaded "
<EOF>
