# ESP32forth-VSC
<h2>ESP32forth compilable by VSC & PlatformIO</h2>
<img src="banner.png"/>
<h3>Versions</h3>
<p><b>ESP32forth VSC</b> is a fork of Brad Nelson's ESP32forth version 7.0.7.21.</p>
<p>The ESP32forth kernel source code is no longer contained in a file with an <b>.ino</b> extension, but rather in a file with a <b>.cpp</b> extension. This change required adapting the code so that it could be compiled using <b>PlatformIO</b>.</p>
<p>PlatformIO compiles C code more quickly and offers advanced debugging options. Compilation settings are managed via the <b>platformio.ini</b> file.</p>

<h3>files and directories in this repository</h3>
<ul>
  <li><b>build</b> Contains the binary versions of the ESP32forth VSC kernel. Allows for uploading executable code without the need to recompile the ESP32forth kernel.<br/>
  Instructions for installation: <a href="https://esp32.arduino-forth.com/article/installation_instalESP32forth" target="_blank">Install ESP32Forth</a></li>
  <li><b>src</b> Contains the source code for the various versions of ESP32forth VSC. The source code has been adapted to be compiled using PlatformIO.</li>
  <li><b>extensions</b> contains extensions that can be compiled on demand from within ESP32forth. These files must be transferred to the ESP32 board's SPIFFS storage system.</li>
  <li><b>optional</b> contains special libraries that supplement the ESP32forth vocabulary: rmt2.0, oled, espnow, etc...</li>
</ul>

<h3>Evolution</h3>
<ul>
  <li><b>src/ESP32forth_VSC_v103.cpp</b><br/>
  &nbsp;&nbsp;version 1.0.3 - 10 dec 2026
  <ul>
    <li>add <code>BLEUI</code></li>
  </ul>
</li>
<li><b>src/ESP32forth_VSC_v102.cpp</b><br/>
  &nbsp;&nbsp;version 1.0.2 - 07 dec 2026
  <ul>
    <li>removal of the HTML code used by <code>WEBUI</code></li>
    <li>transfer of the HTML code to <b>/spiffs/web/index.phtml</b></li>
    <li>creation of the word <code>file-send</code>, intended to replace <code>send</code></li>
  </ul>
</li>
<li><b>src/ESP32forth_VSC_v101.cpp</b><br/>
  &nbsp;&nbsp;version 1.0.1 - 03 dec 2026
  <ul>
     <li>integration of ESP-NOW as optional</li>
    <li>integration of RMT 2.0 as optional</li>
    <li>moved <code>assembler</code> from optional to extensions</li>
    <li>add <b>strings.fs</b> in extensions directory</li>
    <li>add <code>[EOF]</code> in core. Stop execution of INCLUDE befeore end of file</li>
  </ul>
  <li><b>src/ESP32forth_VSC_v100.cpp</b><br/>
  &nbsp;&nbsp;version 1.0.0 - 27 nov 2026
  <ul>
    <li>added the <code>serial1</code> library</li>
    <li>added the <code>spi</code> library</li>
    <li>added the word <code>RECORDFILE</code></li>
    <li>removed the <code>editor</code> vocabulary and the block-management words</li>
    <li>removed the <code>visual</code> vocabulary</li>
    <li>added the word <code>rgbLedWrite</code></li>
    <li>removed redundant global variables in the C code</li>
    <li>added support for the <b>%</b> prefix for binary values, e.g., <code>%101</code></li>
    <li>fix for a warning regarding <b>_OP</b> in the C code</li>
  </ul>
  </li>
</ul>
