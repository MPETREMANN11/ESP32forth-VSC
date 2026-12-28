RECORDFILE /spiffs/web/webui6.fs
\ *********************************************************************
\ Serveur webui accessible en IPv4 ET en IPv6
\    Filename:      webui6.fs
\    Date:          28 dec 2026
\    MCU:           ESP32-WROOM / ESP32-S2 / ESP32-S3 / ESP32-C3
\    Forth:         ESP32forth VSC v1.0.5 et +
\    Copie sur la carte : /spiffs/web/webui6.fs
\    Usage:
\       include /spiffs/web/webui6.fs
\       z" monSSID" z" monPassword" webui6
\ *********************************************************************

needs /spiffs/web/webui.fs

\ deja charge : on ignore le reste du fichier
DEFINED? webui6 [IF] [EOF] [THEN]

only forth also sockets also WiFi also httpd
also web-interface definitions

10 constant AF_INET6
28 constant sizeof(sockaddr_in6)

( len famille port flowinfo adresse[16]=:: scope )
create httpd6-port   sizeof(sockaddr_in6) c,  AF_INET6 c,  0 bs,
   0 l,   0 l, 0 l, 0 l, 0 l,   0 l,

( Un socket AF_INET6 lie a l'adresse :: recoit aussi les clients IPv4 )
: listen6 ( port -- )
   httpd6-port ->port!
   ." Listening on port " httpd6-port ->port@ . ." (IPv4 + IPv6)" cr
   AF_INET6 SOCK_STREAM 0 socket to sockfd
   sockfd non-block throw
   sockfd httpd6-port sizeof(sockaddr_in6) bind throw
   sockfd max-connections listen throw
;

: server6 ( port -- )
   listen6
   ['] serve-key is key
   ['] serve-type is type
   webserver-task start-task
;

( vrai si une adresse IPv6 globale est attribuee, "::" sinon )
: global6? ( -- f )   WiFi.globalIPv6 nip 2 > ;

( attend l'adresse globale annoncee par la box, 10 s au maximum )
: wait-global6 ( -- )
   100 begin
      dup 0<>  global6? 0=  and
   while
      1-  100 ms
   repeat drop ;

: .url6 ( -- )
   global6? if
      ." http://[" WiFi.globalIPv6 type ." ]/" cr
   else
      ." Pas d'adresse IPv6 globale : utiliser l'IPv4" cr
   then ;

( webui6 est place dans FORTH, comme webui )
only forth definitions
also WiFi also web-interface

: webui6 ( z z -- )
   login
   1 WiFi.enableIPv6 drop
   wait-global6  .url6
   80 server6 ;

only forth definitions

cr ." web/webui6.fs loaded "
<EOF>
