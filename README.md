No bloat, no nonsense.  <br>"Here's a folder structure. Display it as menu items and shortcuts." <br>
Point it to any folder. <br>Heck, have multiple copies running, pointing to different folders if you want.<br>
I won't stop you, and yes, it supports that.<br>
I made a C:\Launchers directory.<br>
I populated it with some folders. <br>I named them and used Unicode emojis in the filenames instead of messing with folder icons.<br>
Yes, it supports that too.<br>
The shortcuts, same thing. <br>It strips the extension and just shows the filename.<br>
Click, it runs the shortcut.<br>
I also made a Quicklink option to display a common shortcut I use regularly so I didn't have to hunt for it. <br>
It will display as many Quicklinks as you want.<br>
They don't even have to be in the folder structure. Drop in a filepath to a shortcut, any filepath.  It just Works. <br>
If it's a folder path - it will open it like a folder.  it's that simple.
 <br> <br>
It doesn't need to refresh. <br>Every time it opens, it scans and populates the menu dynamically.  <br>It's faster, easier, and uses less memory and code than caching.<br>
It has a settings window to configure your chosen directory.<br>
The settings window also configures your main menu quick items.<br>
<br>
It's as small as I could make it, as fast as I could make it.  <br>Yes, I had AI help, but I did it as a learning experience so I could start learning C++.
<br>
I think it turned out pretty well.<br>
The computer I developed this for has security restrictions that prevented reading INI settings using the usual methods. 
<br>So behind the scenes, it reads the INI file as a text file and just parses the data it needs.  
<br>The INI is still laid out like an INI file, for eventual forward compatibility.<br>
 <br>Don't know if it actually needs it, but there it is.<br>
It can be edited manually if you really want. <br>But the settings window makes it easy to see what's going where and why.
<br>
And it can be pointed at any folder. <br>Even the existing Start Menu folder. <br>It's wild.

I compiled with the following:
g++.exe quicklaunchtray.cpp -o quicklaunchtray.exe -Os -s -fno-exceptions -fno-rtti -mwindows -municode -lole32
