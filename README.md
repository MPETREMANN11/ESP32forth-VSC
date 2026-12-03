# ESP32forth-VSC
<h2>ESP32forth compilable by VSC &amp; Plateformio</h2>
<img src="banner.png"/>
<h3>Versions</h3>
<p>**ESP32forth VSC** is a fork of Brad Nelson's ESP32forth version 7.0.7.21.</p>
<p>The ESP32forth kernel source code is no longer contained in a file with an **.ino** extension, but rather in a file with a **.cpp** extension. This change required adapting the code so that it could be compiled using **PlatformIO**.</p>
<p>PlatformIO compiles C code more quickly and offers advanced debugging options. Compilation settings are managed via the **platformio.ini** file.</p>
<ul>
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
