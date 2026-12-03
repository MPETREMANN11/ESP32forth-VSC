# ESP32forth-VSC
<h2>ESP32forth compilable by VSC &amp; Plateformio</h2>
<img src="banner.png"/>
<h3>Versions</h3>
<p>**ESP32forth VSC** is a fork of Brad Nelson's ESP32forth version 7.0.7.21.</p>
<p>The ESP32forth kernel source code is no longer contained in a file with an **.ino** extension, but rather in a file with a **.cpp** extension. This change required adapting the code so that it could be compiled using **PlatformIO**.</p>
<i>PlatformIO compiles C code more quickly and offers advanced debugging options. Compilation settings are managed via the **platformio.ini** file.</i>
<ul>
  <li><b>src/ESP32forth_VSC_v100.cpp</b><br/>
  &nbsp;&nbsp;version 1.0.0 - 27 nov 2026
  <ul>
    <li>added the **serial1** library</li>
    <li>added the **spi** library</li>
    <li>added the word **RECORDFILE**</li>
    <li>removed the **editor** vocabulary and the block-management words</li>
    <li>removed the **visual** vocabulary</li>
    <li>added the word **rgbLedWrite**</li>
    <li>removed redundant global variables in the C code</li>
    <li>added support for the **%** prefix for binary values, e.g., <code>%101</code></li>
    <li>fix for a warning regarding **_OP** in the C code</li>
  </ul>
  </li>
</ul>
