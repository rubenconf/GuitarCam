GuitarCam
=========

Play through your VST3 plugins, with a song if you like, film yourself, and get one video with the sound already in sync.


Start
-----
1. Run GuitarCam-<version>-windows-x64-setup.exe. It installs GuitarCam for you only, without asking for administrator
   rights, and adds it to the Start menu and the desktop. A newer version installs over it; Settings > Apps removes it.
   Your settings and takes stay. Or, with the ZIP: unzip the whole folder anywhere and keep its files together.
2. Open GuitarCam. Windows may say that it protected your PC, because the app is not signed yet: choose "More info", then
   "Run anyway".
3. Wear headphones, and turn off "direct monitoring" on your audio interface. Otherwise you hear your guitar twice.


Your first take
---------------
1. Audio settings...    Choose your interface. With ASIO you hear yourself with the least delay. Close your DAW first: many
                        ASIO drivers work with one program at a time.
2. Input                Choose where the guitar is plugged in. Play: the meter moves. Keep it below CLIP.
3. Plugins > Add...     The first time, press Rescan to find your plugins. Then add your amp and open it to pick a tone.
4. Choose camera...     Choose the camera, its size and frames per second.
5. Choose song...       Optional. Click the waveform to choose where the song starts.
6. Record               Choose a countdown next to it if you need time to get ready. Press Record again, or Space, to finish.

The video is made right after that, in the background: you can record the next take at once. "Open folder" shows it:
the file is take.mp4, in Videos\GuitarCam unless you choose another folder in Settings.

GuitarCam remembers all of this. Next time you only open it and press Record. Large plugins need a few seconds to start:
until then they say "loading" and your instrument is silent.


Keys
----
Space     play or stop the song; while recording, finish the take
R         start or finish a take
M         mute or unmute the instrument
Ctrl+,    settings

They work while GuitarCam's main window is in front. Click it if you were in a plugin's window.


Film with your phone (experimental)
----------------------------------
Nothing to install. The phone must be in the same Wi-Fi as the PC.
1. Choose camera... > Phone (Wi-Fi) > Use this mode. Windows may ask whether GuitarCam may use the network: allow it, also in
   public networks.
2. Scan the code with the phone's camera app and open the page. The browser warns that it does not know the page, because your
   own PC makes it: go on.
3. Press "Use this camera" and put the phone in its place. Plug it in for long takes. It films as smoothly as its browser
   allows, at the largest picture, upright or lying as you hold it. GuitarCam never limits it.
4. Record and stop on the PC as always. Keep the page open and the screen on until the video is ready.
The video travels encrypted and only to this PC. To remove the browser's warning for good, press "Remove the browser's security
warning" on the page and install the certificate of your PC, once. Do the same if the phone does not lend its camera.


Is the sound in sync with the picture?
--------------------------------------
It should be. To check, hit the muted strings hard a few times where the camera sees your hand, and look at the video slowly.
If one comes before the other, correct it in Settings > Sync. The correction is remembered for that camera.


If something goes wrong
-----------------------
No sound                 Check Audio settings..., the Outputs of the monitor, and that your DAW is closed.
Crackles                 Choose a larger buffer in Audio settings..., for example 256 samples.
The camera is black      Close video calls. In Windows settings > Privacy > Camera, let desktop apps use the camera.
The camera is slow       Use more light, or a smaller size.
The phone finds no page  Check that it is in the same Wi-Fi, not on mobile data, and that the firewall lets GuitarCam through.
A plugin is missing      Only VST3 effects are found, not VST2 or instruments. "Add from file" opens one directly.
GuitarCam closed itself  Open it again. It offers to finish the take you were recording, and loads your plugins bypassed.


Tell us about it
----------------
Open an issue on GuitarCam's GitHub page: say what you did, what you expected and what happened.
Two files help a lot:
- the newest one in Settings > Open logs;
- take.json, in the folder of the take.
They hold the names of your devices, plugins and folders. Nothing is sent by itself: GuitarCam does not use the internet. The
video of a phone goes straight to this PC through your own network.


Not possible yet
----------------
More than one instrument, editing the video, or recording the sound of other programs.


GuitarCam is made by Ruben. It is free software under the GNU AGPLv3 and comes without any warranty.
Its licence and those of the software it uses are in the "licenses" folder.
