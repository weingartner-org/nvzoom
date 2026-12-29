# NVZoom – User Guide

NVZoom is a free screen magnifier for the NVDA screen reader. This guide is for people who can still see something and want to enlarge the screen. Many of you come from ZoomText. There is a chapter just for you (chapter 14).

The text is written in short chapters. At the start you will find the list of chapters. In the browser, press H in NVDA to jump from heading to heading. Press 2 to jump to the next second-level heading, which is always a chapter.

Status: October 2026. Everything described here really exists in NVZoom. What is missing is listed in chapter 15.

A note on names: NVZoom has an English and a German user interface. It follows the language of NVDA: with NVDA in German you see German names, with any other language you see English names. This guide uses the English names. The names of tiles, settings and menu items are written in quotation marks or in bold type, exactly as they appear on screen.

## 1. What is NVZoom

NVZoom enlarges the screen. It runs as an add-on inside NVDA. You do not need a second program. NVZoom is free and has no ads. It needs no activation and no licence key.

**What NVZoom can do:**

- Enlarge the whole screen or a part of it, from 1x to 64x.
- Seven views: full screen, lens window, line lens, and four docked strips. In addition the split: the screen is divided, the magnifier on one side and the program on the other.
- Change colours: invert, grey, smart invert and more.
- A large mouse pointer, a highlighted text cursor (the blinking line while you type) and a frame around the item that has the focus.
- Follow the focus, the text cursor and the mouse.
- Reading: NVDA reads aloud, and the magnifier marks the word being spoken.
- Control everything with the keyboard, without a mouse.

**What NVZoom does better than you might be used to:**

- **Sharpness.** Small text stays sharp even at high magnification. The magnifier smooths edges and removes coloured fringes. If you wish, it redraws the text from scratch at the large size (chapter 6).
- **Low use of resources.** NVZoom needs very little processing power and memory. It starts in a fraction of a second. On an old computer it switches itself to a lighter display.
- **Free.** For everyone.
- **No changes to Windows.** NVZoom does not change any Windows setting.
- **Keyboard and screen reader first.** NVDA tells you the name, value and key of every control.

**A few words used in this guide:**

- **Add-on:** An extension for NVDA. NVZoom is an add-on.
- **Focus:** The item that currently receives keyboard input, for example an edit field or a button.
- **Text cursor (caret):** The blinking line in a text field. It shows where the next letter will appear.
- **Mouse pointer:** The arrow you move with the mouse.
- **Profile:** A saved group of settings in NVDA. You can have a separate profile for each program.
- **Magnifier engine:** The part of NVZoom that draws the enlarged picture. It is part of the add-on.

In NVDA's add-on list the add-on is called "NVZoom - free screen magnifier for NVDA" (with NVDA in German: "NVZoom - Bildschirmlupe für NVDA"). Internally (folder name, settings) it is called "nvZoom". Earlier versions were called "freieLupe" internally, after the former name of NVZoom.

## 2. Installing and first start

### What you need

- NVDA 2026.2 or newer.
- Windows in the version that NVDA 2026.2 requires. Screen capture needs Windows 8 or newer and a graphics driver of type WDDM 1.2. This is true for almost every PC.
- The **installed** NVDA, not the portable one and not the temporary copy started from the installer ("Continue running"). Only the installed NVDA may place the magnifier above all other windows. Otherwise the Start menu, search, taskbar thumbnails and tooltips appear small and unmagnified above the magnifier, as do windows running with administrator rights. NVZoom says so once when you turn it on. If NVDA runs as a portable or temporary copy, NVZoom offers to install NVDA right away ("Install now" opens NVDA's installation window; leave the box for copying the configuration ticked so NVZoom comes along; "Don't ask again" turns off both the question and the message). If you are not allowed to install NVDA (for example on a school computer): while the Start menu, search, notification center, quick settings or a taskbar thumbnail is open, NVZoom switches to the built-in Windows magnification, with the same zoom and filter (inverted or grayscale). It follows the mouse and the focus, but is softer than NVZoom and has no own pointer color, frame or caret marker; tooltips stay small. When the Start menu closes, the NVZoom picture comes back. The system info (Shift+I in the layer) shows it in the line "UIAccess".

### Installing

1. Find the file with the extension **.nvda-addon**. It is called, for example, `nvZoom-0.2.0.nvda-addon`.
2. Open the file in File Explorer with the Enter key.
3. NVDA asks whether you want to install the add-on. Answer Yes.
4. NVDA offers to restart. Restart.

**If you have an earlier version (internally "freieLupe"):** Simply install the new package over it. NVZoom marks the old add-on for removal, and it disappears at the restart. NVZoom takes over your settings (including those in program profiles) and your files by itself at the first start: the section `freieLupe` in the NVDA configuration becomes `nvZoom`, the folder `%LOCALAPPDATA%\FreieLupe` becomes `%LOCALAPPDATA%\NVZoom`, and the files `freieLupe-zonen.json` and `freieLupe-einfrieren.json` are then called `nvZoom-zonen.json` and `nvZoom-einfrieren.json`. You do not have to set anything again. If a folder cannot be moved, NVZoom keeps reading the old one.

### First start: the setup assistant

At the first start, the **setup assistant "NVZoom: Set up"** opens. It appears only when no other dialog is open, for example NVDA's welcome dialog. It does not appear on secure screens such as the Windows sign-in.

The assistant has a few pages. Each page has a heading, an explanation and a choice. At the bottom there are the buttons **Back**, **Next** (on the last page **Finish**) and **Cancel**. Escape cancels.

| Page | What you choose |
|---|---|
| Welcome | text only |
| Magnification | 2x, 3x, 4x, 6x or 8x |
| Colours | normal, inverted, smart invert, brightness inverted, yellow on black, plus six more colour pairs and five colours for tinting the page |
| Mouse pointer | size, and colour |
| Text cursor | highlight (off, bar, wedges, frame, one wedge, circle) and colour |
| Start | whether the magnifier starts with NVDA: off, on or as when you last quit |
| View | full screen or split |
| Finish | summary |

The choice first shows your **current** value. With Finish the values are saved and applied at once. With Cancel nothing changes. In both cases the assistant does not come back by itself.

You can open it again at any time: **NVDA menu > Preferences > Settings … > NVZoom > Setup assistant …**.

### Changing everything later

All settings are in NVDA's settings: **NVDA menu > Preferences > Settings…**. NVZoom has three categories there: **NVZoom** (the important things), **NVZoom: Reading** and **NVZoom: Advanced** (chapter 13).

### Magnifier on the sign-in screen

NVZoom can also magnify the Windows sign-in screen and other secure screens (for example User Account Control prompts, UAC). To do this, copy NVZoom once into NVDA's system configuration:

1. Set NVZoom up the way you want it on the sign-in screen (magnification, colours, "Magnifier at NVDA start").
2. Open **NVDA menu > Preferences > Settings… > General**.
3. Choose the button **Use currently saved settings during sign-in and on secure screens…**. A dialog opens in which you tick the add-ons to copy there. Tick **NVZoom**. Windows asks for administrator rights (UAC).
4. Repeat this after every new version of NVZoom and after every change to the settings that should apply there.

On the sign-in screen the magnifier starts according to your setting "Magnifier at NVDA start". If it is set to "as when last closed", it always starts there. The control panel and all magnifier keys work, as do reading with the text view and following along.

**What deliberately does not work there:** on secure screens NVZoom writes nothing to disk and opens nothing. So there is no setup assistant, no per-program settings (Shift+U), no saving of the magnifier picture, no export and import, no saving of zones and freeze views (existing ones are read), no audio files and no manual. The **Manage** dialog shows only the Zones and Freeze views tabs there. Changes to the settings last only until the secure screen closes. The fast first picture comes from shaders that are already compiled inside the package.

## 3. The most important things in 5 minutes

### Magnifier on and off

- **NVDA+Shift+W** turns the magnifier on or off (like NVDA's built-in magnifier; NVDA+Ctrl+Shift+Z still works).
- Or: Press **NVDA+Z**, let go, and then press **Ctrl+Enter**.

When the magnifier is off, you see the screen as usual.

### Zooming

Press **NVDA+Z**, then **Up arrow** to enlarge or **Down arrow** to reduce. The layer stays open for 2 seconds. So you can press several times in a row.

Without the layer, use **NVDA+Shift+Plus** (larger) and **NVDA+Shift+Minus** (smaller) - the plus and minus keys on the main keyboard. **NVDA+Ctrl+Shift+U** and **J** as well as **NVDA+Ctrl+Shift+Numpad Plus** and **Minus** work too.

With **NVDA+Z, then Enter** you switch between your magnification and 1x. The magnifier remembers the magnification and jumps back to it.

### The magnifier layer NVDA+Z

Most NVZoom keys are in the **magnifier layer**. "Layer" means: you first press **NVDA+Z** and let go. You hear a short tone and "Magnifier". Then you press **one single key**. The command runs, and the layer closes.

If you do not know the key: press **H** in the layer. NVDA announces the most important keys. Press **H again** right away and NVDA announces all keys. Press **Escape** to leave the layer.

While the layer is open, a small plaque appears at the top centre of the screen: "NVZoom commands: press a letter, H = help, Esc = back". It disappears when the layer ends (a key, Escape or the timeout). If the magnifier is off, the plaque appears in a small window of its own. To turn it off: Settings, page "NVZoom: Advanced", group "Magnifier layer".

If you use Caps Lock as your NVDA key, this is Caps Lock+Z.

### The control panel

The control panel is a bar with large tiles. It is like the toolbar of ZoomText. Open it with **NVDA+Ctrl+Shift+O**, or with **U** in the layer. Make it small with the same key again or **Escape**. More in chapter 11.

### A tip for the start

Try these three things:

1. **NVDA+Shift+W**: magnifier on.
2. **NVDA+Z, then C**: next colour filter. Repeat until you like a picture.
3. **NVDA+Z, then S**: NVDA announces the status.

## 4. The magnifier layer: all keys

How it works: press **NVDA+Z** and let go, then press **one** key from the tables below.

**Special features of the layer:**

- Keys that change something step by step (zoom, move, split line) keep the layer open for **2 seconds**. Then you can press several times in a row. After 2 seconds without a key, the layer ends with a low tone.
- **Escape** or **NVDA+Z** again leaves the layer at once. With no key at all, it ends by itself after 10 seconds. If the layer is still open after the help (H) or the zoom arrows, **NVDA+Z** starts a new command.
- An **unknown key** gives a short hint and leaves the layer. The key is not passed on to the program.
- If you press another NVDA command with the NVDA key in the layer, the layer is left. The command runs as usual.
- The letters **inside** the layer are fixed. You can change the entry key and the direct keys (see "Changing keys yourself" below).

**Why a layer?** For most people, Caps Lock is also the NVDA key. Many key combinations with the NVDA key are already used by NVDA itself. The layer does not get in NVDA's way, because it is open only for a short time.

A key written with "arrow keys" applies to all four arrows: up, down, left, right.

### All keys and exit

| Key in the layer | What happens |
|---|---|
| H or F1 | "All keys": H once = the most important keys (short); H again right away = all keys of the layer. |
| Escape | Leave the layer. |

### On, off and zoom

| Key in the layer | What happens |
|---|---|
| Up arrow or Numpad Plus | Increase magnification. The layer stays open for 2 seconds. |
| Down arrow or Numpad Minus | Decrease magnification. The layer stays open for 2 seconds. |
| Enter or Numpad Enter | Switch between magnification and 1x. The magnifier remembers the magnification. |
| Ctrl+Enter or Ctrl+Numpad Enter | Magnifier on or off. |

### Views and screen

| Key in the layer | What happens |
|---|---|
| Z or V | Next view: full screen, lens window, line lens, docked left, right, top, bottom, then full screen again. |
| T | Split screen on or off: programs from the "Split screen" tab unmagnified on the left, Windows magnified on the right. |
| Alt+arrow keys | Move the split line by 5 percent. The layer stays open. |
| Alt+Shift+arrow keys | Move the split line by 1 percent. The layer stays open. |
| O | Overview on or off: the whole screen with a frame around the enlarged section. |
| Shift+O | Switch the locator: off, frame, block, cross. Visible with a docked view or split. |
| Ctrl+N | Freeze the view, or release it again. |
| Ctrl+F | New freeze view: drag out an area, it appears as its own box in the magnifier (see chapter 10). |
| Shift+F | All freeze views off; a second press within 8 seconds deletes the list. |
| Shift+K | Context view on or off: shows extra information (Excel formula bar, search box, message text of a dialog, comments pane in Word) in a box (see chapter 10). |
| Shift+B | Bold text on or off |
| N | Magnify only the screen the mouse is on; once more: all screens again (see chapter 5, Several screens). |
| Shift+N | Put the program in the foreground on the other screen, large and unmagnified; once more: bring it back (see chapter 5, Several screens). |
| E | Reading line on or off. |
| Shift+E | Reading line at the top or bottom of the screen (a real bar that pushes the content aside). |
| A | Magnify the program in the foreground: cycle between yes, not now (until NVDA restarts) and never. |

### Colours and text

| Key in the layer | What happens |
|---|---|
| C | Next colour filter: normal, inverted, grey, smart invert, brightness inverted, yellow on black, two colours, dyed. For the last two, the colour you last chose in the list applies. |
| I | Smart invert on or off. Pressing I again restores the previous colour filter. |

### Pointer, text cursor and focus

| Key in the layer | What happens |
|---|---|
| P | Change the size of the mouse pointer. |
| Shift+P | Next colour of the mouse pointer. |
| L | Find pointer: rings show for 2.5 seconds where the mouse pointer is. |
| Shift+L | Switch the permanent pointer locator: off, circle, cross, crosshair. |
| R | Highlight the text cursor: off, bar, wedges, frame, one wedge, circle. Each press gives the next kind. |
| F | Focus frame on or off. |

### Moving and remembering

| Key in the layer | What happens |
|---|---|
| Shift+arrow keys | Move the view by a quarter in that direction. The layer stays open. At the edge: low tone. |
| Ctrl+arrow keys | Put the view at that edge of the screen. |
| Ctrl+Shift+arrow keys | Continuous scrolling: the view glides in that direction until something stops it. |
| Home | View to the centre of the screen. |
| G | Remember the view (centre and magnification). |
| Shift+G | Restore the remembered view. |
| M | Bring the mouse into the view. |
| K | Move the mouse along with the focus, on or off. |

### Reading

| Key in the layer | What happens |
|---|---|
| D | Read along from the text cursor, with the spoken word highlighted. Press D again to end it. |
| Shift+D | Read along from the mouse pointer. |
| Q | Speak tool: drag a region of the screen and have it read aloud. |
| Ctrl+T | Open or close the text view (large text, prompter or ticker). |
| Y | Read a zone aloud (the one chosen last). |
| Shift+Y | Choose the next zone and read it aloud. |
| J | Read the clipboard aloud. |
| Shift+J | Save text as an audio file (MP3): the selected text, otherwise the whole page. |
| X | Have the window in the foreground described by an AI (off by default, see chapter 9, AI help). |
| Shift+X | Follow-up question to the AI about the last picture. |
| Ctrl+K | Show or close the camera in large size (see chapter 5, Camera). |

### Control, status and troubleshooting

| Key in the layer | What happens |
|---|---|
| U | Show or hide the control panel. |
| Shift+U | Turn own settings for the program in the foreground on or off. |
| S | Announce the status: magnification, colour filter, smoothing, view, reading line. |
| Shift+S | Announce measured values: frames per second and drawing time. |
| B or Print Screen | Save magnifier picture: as a PNG file in the folder Pictures\NVZoom and on the clipboard. |
| Shift+I | Copy system information to the clipboard (for bug reports). |
| W | Say a voice command, for example "bigger" (must be allowed, see chapter 11, Voice commands). |

### Direct keys without the layer

The most important things work without the layer, with **the same keys as NVDA's built-in magnifier** (NVDA 2026.3): if you know NVDA, you already know them. NVZoom turns the built-in magnifier off while it runs (two magnifiers at once do not work); its keys then control NVZoom. In addition, **NVDA+Shift+T** splits the screen. You reach everything else in the layer (**first NVDA+Z, let go, then a letter**) or in the NVZoom window. The old keys with NVDA+Ctrl+Shift still work.

| Direct key | What happens |
|---|---|
| NVDA+Shift+W or NVDA+Ctrl+Shift+Z | Magnifier on or off. |
| NVDA+Shift+Plus or NVDA+Ctrl+Shift+U or NVDA+Ctrl+Shift+Numpad Plus | Increase magnification. |
| NVDA+Shift+Minus or NVDA+Ctrl+Shift+J or NVDA+Ctrl+Shift+Numpad Minus | Decrease magnification. |
| NVDA+Shift+I | Invert colours on or off (smart: photos stay). |
| NVDA+Shift+T | Split screen on or off. |
| NVDA+Shift+L | Overview on or off. |
| NVDA+Alt+arrow keys | Pan the view. |
| NVDA+Shift+Alt+arrow keys | View to the screen edge. |
| NVDA+Ctrl+W or NVDA+Ctrl+Shift+O | Show or hide the NVZoom window. |
| NVDA+Z | Open the magnifier layer (then a single key, H = help). |

### Changing keys yourself

Every command is listed in NVDA's **Input gestures** dialog (NVDA menu > Preferences > Input gestures…), category **NVZoom**. There you can change keys or assign new ones. This also applies to the entry key NVDA+Z. All commands that have a key only in the layer (for example colour filter, smoothing, focus frame) are listed there **without a default key**. You can give any of them a direct key. The letters inside the layer are fixed.

The keys of NVZoom do not override any default key of NVDA. NVDA's built-in magnifier uses different keys (NVDA+Shift+W, NVDA+Shift+Plus and Minus). NVZoom switches the built-in magnifier off at start. Running two magnifiers at once makes no sense.

## 5. Views

A **view** says how the magnifier lies on the screen. With **NVDA+Z, then Z** you switch on. The order is always:

1. Full screen
2. Lens window
3. Line lens
4. Docked left
5. Docked right
6. Docked top
7. Docked bottom
8. then full screen again

The settings page NVZoom (group "View and split") and the control panel (tile "View") offer the same list.

### Full screen

The magnifier fills the whole screen.

### Lens window

A rectangle with the aspect ratio of the screen moves with the mouse. It shows enlarged what lies under it, in place: the point under the mouse lies in the same spot inside the window as on the screen. The rest of the screen stays visible and usable without magnification. Clicks go through the lens window. A frame shows the edge.

You set the size as a percentage of the screen (10 to 80, settings page NVZoom, group "View and split").

### Line lens

A strip of full screen width lies upright with the mouse and shows the line around the mouse enlarged. The rest stays free. You set the height as a percentage (5 to 80).

In lens window and line lens, the magnifier follows the mouse. With focus tracking, it follows the NVDA focus. The lens window jumps along; it does not glide.

### Docked (left, right, top, bottom)

The magnifier takes a strip at the edge of the screen (20 to 80 percent). Maximised windows move into the rest. So you see the normal screen on one side and the enlarged one on the other.

### Split (dividing the screen)

The screen is divided into two halves. The window with the focus fills one half, **not enlarged**. The magnifier lies on the other half and shows what follows the focus, the mouse and the text cursor.

**Split screen (apps side):** **NVDA+Shift+T**, key T in the layer or the tile "Split screen" turns the split on and off. Which programs stand on the left is chosen in the NVZoom window, tab **Split screen**. If no program is chosen there yet, NVZoom takes the program that is in front right now (for example the camera) and remembers it permanently as "left, always"; if none that qualifies is in front, NVZoom says so and opens the tab. The button **Program: right/left** in the tab moves the program to the other side. If you set a program to "left", split screen turns on by itself; when a window of the program is open, NVZoom splits the screen at once. Turned on by hand, the split stays even when the program is not open. By default the **apps side** is on the **right** (made for board cameras): the app lies there unmagnified and directly usable, **full screen height, without a title bar and above the taskbar**. On the left lies all the rest of Windows, and the magnifier shows it magnified - like on a second screen - including the taskbar with Start and your programs: NVZoom temporarily moves the taskbar icons to the left for this and back afterwards (also after a crash of NVDA). Maximized windows fill only the magnifier side; a window that reaches into the apps side moves toward the magnifier. If the mouse moves to the apps side, the magnifier stays where it was. **Handle:** On the dividing line sits a wide knob with three grooves, in the middle of the screen height (big enough for a finger). Drag it with the mouse and both sides follow; when you let go, NVZoom announces the widths. It snaps at 25, 33, 50, 67 and 75 percent (not while Shift is held). Push it all the way to the edge and the program is **pushed away**: the magnifier fills the whole screen again and a narrow **tab** stays at the edge. The program keeps running behind the front window and covers nothing. A click on the tab brings the program back with its last width. When you close the program, the tab disappears. The keys Alt+arrows (layer) still work.

When you close the app, the split ends after one second and all windows return to their places.

- **Which apps:** in the NVZoom window, tab **Split screen** (see "Excluding apps"), or with key A in the layer (the app in the foreground).
- **Width:** Alt+arrow keys in the layer move the line between the apps side and the magnifier. NVZoom remembers the width for each app.
- If you switched the split on yourself (key T), yours applies and the apps side ends.

- **T** in the layer (like NVDA+Shift+T) turns "Split screen" on or off. The side of a split without programs (magnifier top, right, bottom, left) is set on the settings page NVZoom.
- **Alt+arrow keys** in the layer move the split line by 5 percent, **Alt+Shift+arrow keys** by 1 percent. NVDA says, for example, "Magnifier 55 percent". An arrow towards the magnifier makes the magnifier smaller.
- You can also drag the split line with the mouse. The windows move into place only when you let go.
- The tile "Split screen" in the NVZoom window switches the same way; the side is chosen on the settings page NVZoom (group "View and split": "Split" and "Magnifier share when split in %", 20 to 80 percent). Split and share are kept after a restart of NVDA.

How it works with windows:

- The window with the focus fills the free half. NVZoom remembers its old position only in memory. When you switch the split off, the window returns there, but only if it is still where NVZoom put it.
- NVZoom does not touch: NVDA and NVZoom windows, maximised windows (File Explorer moves them itself), full screen (the split pauses), menus, tooltips and excluded programs.
- Dialogs keep their size and are only moved into the free half.
- If a window cannot be resized (fixed size, minimum size, program with administrator rights), NVDA says once "This window cannot be resized".
- Some programs open their menu bar when you let go of Alt. This can happen with Alt+arrow keys in the layer.
- The view you chose with Z stays saved and applies again when the split is off.

### Locator

With a docked view and with the split, the **locator** marks, in the **non-enlarged** half, which area is currently enlarged. It moves with the magnifier.

- **Shift+O** in the layer switches on: off, frame, block (filled, semi-transparent), cross. If the view is not docked, the key still switches, and says that the locator is only visible with a docked view or split.
- Settings page NVZoom, group "View and split": "Locator" (default frame). The field can be used only when a docked view or the split is chosen. The colour is the **marking colour** (see chapter 7); the locator does not blink.
- In the control panel there is the tile "Locator" on the tab Magnifier.

### Overview

**O** in the layer switches the overview on or off. You see the whole screen at 1x with a frame around the section that the magnifier would show. The frame follows the mouse. When you switch it off, the magnifier jumps to the place of the frame with the same magnification.

### Freezing

**Ctrl+N** in the layer freezes the view. The section stays where it is. Mouse and focus are no longer followed. The picture inside stays live. Ctrl+N again releases the view. The tile "Freeze" is on the tab Tools.

(Freeze views are something different, see chapter 10.)

### Excluding apps

A program that is not magnified stays unmagnified and directly usable. This helps, for example, with the display of a document camera. Every program has one of three states:

- **magnified**: is magnified (this is how it starts).
- **left, for now**: is not magnified and stands on the left when splitting, until NVDA restarts. Nothing of this is saved.
- **left, always**: is permanently not magnified and stands on the left when splitting.

The easiest way is the NVZoom window, tab **Split screen**. A sentence at the top explains the list. It lists all open programs, plus programs that have "left, always" or their own settings, even when they are not open. Choose a program with the arrow keys. **Space** or **Enter** cycles: magnified, left for now, left always, magnified. With the mouse, click the field on the right of the row or the button **Place** below. The button **Split screen** turns the split on and off. A star ★ in the row shows that the program has its own settings; you switch them with the tile **Own settings** in the tab Tools (see chapter 12).

With **A** in the layer you cycle the program in the foreground one step in the same way. NVDA says, for example, "winword: left, for now". Changes apply at once. At most 16 programs can be left unmagnified at the same time.

### Several screens

With two or more screens NVZoom magnifies **all of them by default**: the magnifier sits on the screen where the mouse or the focus is, and moves to the other one with them. If one screen must **never** be magnified (for example a screen for the class or a camera), choose the screen the magnifier works on:

- **Settings page NVZoom**, at the very end, group **Several screens**, field **Magnify on**: "all screens (as before)" or "only screen 1 (left, 1920 x 1080)" and so on, one entry per connected screen. The number is the one from the Windows display settings. With only one screen the list has just "all screens".
- **Quick: NVDA+Z, then N.** The magnifier is limited to the screen the mouse is on; NVDA says, for example, "Only screen 1 is magnified". Press N once more while the mouse is on that screen: "All screens are magnified". If the mouse is on the other screen, N moves the choice to that one. With only one screen NVDA says "Only one screen connected".
- **Camera or lesson picture on the other screen: NVDA+Z, then Shift+N.** First bring the program to the front, for example the picture of the document camera. Shift+N puts it on the other screen in full size. It stays unmagnified there, and the magnifier works only on the screen it was on. Shift+N once more in the same program brings it back, and your earlier choice applies again. If you have closed the program in the meantime, press N to magnify all screens again.

With one screen chosen:

- The magnifier window sits on that screen only. The other screen is never magnified and never covered.
- If the mouse or the focus goes to the other screen, the magnifier stays where it is (it keeps showing the last place on its own screen) and does not follow. The mouse pointer there is completely normal, and everything works as without a magnifier. When the mouse or the focus comes back, the magnifier follows again.
- There is no split on the other screen either: NVZoom does not touch programs there.
- The choice is saved, with the device name and position of the screen. If it is no longer connected, NVZoom magnifies all screens again; when it is back, the choice applies again. It applies to all of NVZoom (not per program) and is not part of the export file.

### Camera

**Ctrl+K** in the layer shows a document camera or webcam in large size in its own window. If the magnifier is running, NVZoom splits the screen: the camera stands unmagnified on one side, Windows magnified on the other. Without the magnifier the camera fills the screen. The tile **Camera** on the Tools tab does the same. Ctrl+K again or Escape closes it.

In the camera window these keys work without NVDA+Z. NVDA announces every change:

- **Plus and minus** or the mouse wheel: larger and smaller, up to 24 times.
- **Arrow keys** or dragging with the mouse: move. **Home:** the whole picture again.
- **C:** next colours (natural, inverted, black on white, white on black, yellow on black, greyscale). Shift+C goes back. The three two-colour modes even out shadows on the page.
- **Space:** freeze, so you can read a board in peace. Again: the picture runs on.
- **R:** rotate by 90 degrees. **N:** next camera.
- **B:** save the visible picture (folder Pictures, NVZoom).
- **F** or double-click: full screen. **H:** announce all keys.

The camera is only on while the window is open. Nothing is recorded and nothing is sent. A picture is saved only when you press B. If the window shows no picture, another program is often using the camera, or Windows does not allow it (Windows Settings, Privacy, Camera, "desktop apps").

With two screens, **Shift+N** puts the camera window on the other screen.

## 6. Colours and text

### Colour filters

The key **C** in the layer changes the colour filter. There are five:

| Filter | Effect |
|---|---|
| normal | Colours stay as they are. |
| inverted | All colours are reversed. White becomes black. |
| grey | Everything is shown in shades of grey. |
| smart invert | Text and surfaces are inverted. Photos and pictures stay as they are. |
| brightness inverted | Only the brightness is mirrored, the hue stays. White becomes black, but red stays reddish and blue stays bluish. |
| yellow on black | Everything becomes yellow on a black background: black text turns yellow, white paper turns black. This applies to pictures too. The tint is paused meanwhile. |
| two colours | The whole picture consists of two colours and the steps between them: dark parts get the first colour, light parts the second. You can choose yellow on dark blue, white on black, black on yellow, green on black, blue on yellow and white on dark blue. If a window or page is already dark, NVZoom swaps the colours: the background keeps the second colour and does not dazzle. This happens shortly after you switch to that window. |
| dyed | Black stays black, white becomes yellow, orange, green, light blue or pink. This is like a coloured sheet over the paper and reduces glare. |

**Smart invert.** The magnifier looks at the surroundings of each spot. If it consists almost only of two colours (text and background) or of a calm surface, it is text or interface and is inverted. If the colours are spread over many tones (gradients, photos), it is a picture and stays unchanged. At the edge of a picture there is a soft transition of a few pixels. A perfectly smooth gradient without any noise looks like a picture to the magnifier.

The key **I** switches smart invert on. Pressing I again restores the colour filter you had before.

**Brightness inverted** is good for readers who want light pages dark, without the colours flipping to their opposites. The filter works with all smoothing modes and on an old graphics card too.

### Brightness, contrast, saturation and tint

These four settings work **after** the colour filter. Brightness and contrast are on the settings page NVZoom (group "Magnification and colours"). **All four** are in the control panel (tab Colours); saturation and tint exist only there.

| Setting | Choice |
|---|---|
| Brightness | -50 % to +50 % in steps of 10. Zero means unchanged. |
| Contrast | -50 % to +50 %. -50 % is half the contrast, +50 % is double. |
| Saturation | -50 % to +50 %. -50 % is fully grey, +50 % is twice as vivid. |
| Tint | off, sepia, blue, yellow, green, red. Tints the background of the whole view slightly. |

### Smoothing

When the magnifier enlarges a picture, every screen pixel becomes many. Smoothing decides how the gaps between them are filled. This is not a decision you have to make: NVZoom always draws **Sharp**, which suits text and almost everything else. Only if you want to know exactly, change the smoothing on the settings page **NVZoom: Advanced** (group **For experts**):

| Smoothing | Effect |
|---|---|
| Pixels (square) | Every pixel becomes a big square. Steps on slanted edges, but nothing gets blurred. |
| Soft | Gentle transitions between pixels. Good for photos; text looks a little blurred. |
| Sharp (recommended) | Finds edges between two colours (such as text on paper) and draws them smooth **and** sharp. Photos are drawn soft. In many programs (browsers, Word, Excel, LibreOffice, Thunderbird, Notepad, Windows Terminal), from 2x magnification, NVZoom draws the letters completely anew if the program names its font. This is the default. |

If the computer is too slow, the magnifier adjusts the quality by itself and invisibly, without an announcement and without a sign. The magnifier keeps running all the time. The measured values (NVDA+Z, then Shift+S) give only numbers.

**ClearType colour fringes** are always removed; there is no checkbox for it any more. ClearType is the way Windows makes text smoother with coloured edge pixels. At high magnification you can see these coloured edges. NVZoom removes them.

**Bold text** (NVDA+Z, then Shift+B, or the checkbox on the settings page NVZoom) makes all strokes heavier when letters look too thin or too pale. Spacing and line width stay the same. It works with “Sharp” from 2x and only where NVZoom draws the letters anew, for example in browsers, Notepad and Word. In other programs nothing changes.

## 7. Pointer, text cursor and focus

### Mouse pointer

The magnifier draws its own large mouse pointer.

- **Size:** the key **P** in the layer. The key steps through five sizes: 1x, 1.5x, 2x, 3x and 4x. After that comes "Own pointer off", and the magnifier shows no pointer of its own. The lists (NVZoom window, settings page) offer 15 sizes from 1x to 6x.
- **Colour:** **Shift+P**. The colours are Default (white with black outline, like Windows), Inverted, yellow, green, red, magenta and cyan. The colours are one colour right to the edge, as in ZoomText: a light outline was distracting on light, a dark one on dark backgrounds. **Inverted** turns each pixel white over dark and black over light backgrounds, so the pointer stays visible everywhere.

### Find pointer (short)

The key **L** in the layer: for 2.5 seconds, shrinking rings show where the mouse pointer is. The rings have a dark edge and can be seen on light and dark backgrounds.

### Pointer locator (permanent)

The pointer locator draws a **permanent** mark around the tip of the mouse pointer, so that you never lose it. Unlike "Find pointer", it stays. The line has a dark and a light edge. With cross and crosshair, a small gap stays free around the pointer tip.

The key **Shift+L** in the layer switches on: off, circle, cross, crosshair, off. NVDA says, for example, "Pointer locator: circle, medium, always".

| Kind | Look |
|---|---|
| Circle | A ring around the pointer. |
| Cross | A horizontal and a vertical line across the whole enlarged picture. |
| Crosshair | A short cross with four arms. |

On the settings pages (NVZoom, group "Mouse pointer and markings": the kind; NVZoom: Advanced, group "Pointer locator": the condition):

- "Pointer locator": the kind. Default off.
- **Colour and size** are no longer fields: the pointer locator has the **colour of the mouse pointer** (the fill colour of the pointer colour; yellow for "Standard white/black") and **grows with the pointer** (medium at 1x, large from 1.25x).
- "Show pointer locator when": always, or only when the mouse moves. With the second choice, it fades out softly after about one and a half seconds of rest and comes back with the next movement.


The colour filters do not recolour the pointer locator. It lies under the magnifier's own mouse pointer and above the picture, the text cursor and the focus frame. There is no tile for it in the control panel yet.

### Text cursor

The text cursor is the blinking line in text. The key **R** in the layer switches the highlight on:

| Kind | Look |
|---|---|
| off | No highlight. |
| bar | A strong vertical line. |
| wedges | Triangles above and below. |
| frame | A frame around the spot. |
| one wedge | Only the triangle below. The line above stays free. |
| circle | A circle around the spot. |

On the settings page NVZoom (group "Mouse pointer and markings") you choose the kind. **Colour and strength** are the shared marking colour and marking strength (see below). The text cursor exists only in text fields (document, edit field), not on buttons and lists.

The colour filters do not recolour the highlight.

### Focus frame

The focus frame lies around the item that currently has the focus. The key **F** in the layer switches it on or off. Default: on.

On the settings page NVZoom (group "Mouse pointer and markings") the field **Focus frame** chooses between **off** and the three types (as in ZoomText "Focus Enhancement"): **Frame** (default, coloured frame around the outside of the object), **Block** (semi-transparent area in the marking colour over the object, the text stays readable) or **Underline** (bar in the marking colour and strength directly below the object). Items that fill more than 70 percent of the screen (a whole document or window) get no frame.

### Marking colour and marking strength

Text cursor, focus frame, locator and reading along share **one colour**, so you choose a clearly visible colour only once. On the settings page NVZoom (group "Mouse pointer and markings"):

- **Marking colour:** magenta (default), orange, red, green, yellow or cyan.
- **Marking strength:** thin, medium (default), thick or very thick. It applies to the text cursor and to the line of the focus frame and the underline (and to the line of the reading-along mark if it is a frame).
- **Frame thickness:** on the settings page NVZoom in the group "Frame" (at the end of the page) and as the tile **Frame thickness** on the Colours tab of the NVZoom window. "automatic" (default) takes the thickness from the marking strength (2, 4, 8 or 12 pixels); otherwise you set 1 to 16 pixels in fine steps (a click on the tile makes the frame one step thicker, the list picks directly). The thickness applies to the focus frame, the underline, the reading-along mark as a frame and the frame of the frozen view - and, if you have switched on NVDA's **Visual Highlight** under Settings > Vision, to its frames too (focus, navigator, browse mode). With "automatic" NVDA's own thickness stays unchanged.

The pointer locator follows the **pointer colour** instead. The markings are always visible (the former choices "only when moving" and "only when still" no longer exist). **If you have settings from the old version:** at the first start after the update NVZoom takes colour and thickness of the old focus frame as marking colour and strength.

### Reading line

The reading line is a strip with one clear, large line: the text at the text cursor, otherwise the name and kind of the item with the focus. It helps especially in the browser, where pixel text is poor. In ZoomText this is called live text view.

The key **E** in the layer switches it on or off. On the settings page NVZoom: Reading (group "Reading line") you set: height as a percentage of the screen (5 to 50), colour pair and font (Segoe UI, Verdana, Arial, Tahoma, Atkinson Hyperlegible) and the edge: bottom or top.

**The reading line is a real bar at the edge of the screen.** In **full-screen** view it lies right at the edge, also below the taskbar: the whole Windows picture including the taskbar is shown in the magnifier above the bar. Move the mouse down and the taskbar appears directly above the bar, and clicks on it work as usual. At 1x magnification the picture does not quite fit above the bar and moves along with the mouse. In **docked view and screen split** you see the real screen beside the magnifier; so the taskbar stays visible at its edge there and the bar sits above it, with Windows keeping its space free. **Shift+E** in the layer switches between bottom and top. If the screen split is at the top, the bar sits at the bottom, and the other way round (two bars at the same edge would fight over the space); the announcement says so. With the lens window and the line lens there is no bar: the line lies over the picture at the bottom as before.

## 8. Tracking and moving

### What the magnifier follows

The magnifier follows the NVDA focus, the text cursor and the mouse. In the views lens window and line lens, it follows the mouse.

**Magnifier follows.** On the settings page NVZoom: Advanced (group "Tracking and mouse") you choose what the magnifier follows with the focus:

- **everything** (default): menus, controls (for example buttons) and text (editable fields and documents).
- **text and mouse:** the view follows only text and the mouse; on menus and buttons it stays where it is.
- **mouse only:** focus and text cursor do not move the view.

**Messages and tooltips.** If a message (for example a notification) or a tooltip (the small help bubble) appears outside the view, the view glides there briefly and then back. This happens only if you have not moved anything in the meantime (mouse, focus, view).

- "Jump briefly to messages and tooltips": one checkbox for both, default on.
- The **duration** depends on the length of the message text: 2 seconds, up to 6 for long texts.
- Objects that are too large (more than 40 percent of the screen) do not count as messages.

### Alignment

The setting "Alignment for mouse, focus and caret" decides how the view follows the mouse, the focus or the text cursor. "Centred" (default) keeps the mouse pointer in the middle, so the screen edge shows up as soon as the pointer is half a view away from it.

- **centred** (default): the focus always moves to the middle of the view.
- **within the edge:** the view stays put as long as the point lies inside the section minus a margin. If it reaches the margin, the view moves just far enough for it to lie inside again. The calm picture helps with typing and reading.

The margin is adjustable: 5 to 45 percent of the view, default 15. An object larger than the view shows its beginning.

**Keep text still while typing** (on by default, page "NVZoom: Advanced"): the text cursor has its own area in the middle, half as wide and half as high as the view. As long as it is inside, the text stays still. When it leaves the area, the view moves along just far enough. Switched off, the text cursor follows the alignment too; with "centred" the text then moves with every letter.

### Mouse follows and bring the mouse

- **K** in the layer: the mouse follows the focus. Then clicks hit what the magnifier shows. If "mouse follows" is on and the alignment is "within the edge", the mouse follows only when the view moves.
- **M** in the layer: brings the mouse pointer into the view.

### Smooth gliding

The view can glide softly to the new place instead of jumping. Settings page NVZoom: Advanced, group "Zoom steps, alignment and scrolling", "Smooth gliding": off, fast (100 ms), medium (150 ms, default), slow (250 ms). From 3x on, the picture also follows a slow mouse smoothly instead of in steps; "off" switches this off too.

### Moving and jumping

- **Shift+arrow keys** in the layer: the view moves by a quarter in that direction. The layer stays open for 2 seconds. At the edge you hear a low tone.
- **Ctrl+arrow keys**: the view jumps to that edge of the screen.

After moving, the next mouse movement or focus change brings tracking back.

### Continuous scrolling

**Ctrl+Shift+arrow keys** in the layer: the view glides in that direction until something stops it. The layer closes in the process.

- **Plus** and **Minus** (numpad too) change the speed. There are 5 steps: 150, 300, 600, 1200 and 2400 screen pixels per second. Default is step 3. NVDA says, for example, "Speed 4 of 5". The speed is also on the settings page NVZoom: Advanced.
- **Ctrl+Shift+another arrow** changes the direction.
- **Escape**, **any other key** (which then works normally), **mouse movement** or a **focus change** stop it. At the screen edge you hear a low tone and scrolling stops.

### Centre and remembering a view

- **Home** in the layer puts the view in the centre of the screen.
- **G** remembers the centre and the magnification. The memory lasts only until NVDA is closed.
- **Shift+G** restores the remembered view.

### Zoom steps

The setting "Zoom steps of the keys" applies to the layer, the direct keys and the Plus and Minus buttons in the control panel.

| Choice | Steps |
|---|---|
| fine (default) | 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 3.5, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64 |
| coarse | Whole numbers from 1 to 16, then 20, 24, 32, 48, 64. |
| continuous | Times or divided by 1.25. |
| my steps | Only the steps you tick in the list below (space bar). The list appears only with this choice. If nothing is ticked, the fine steps apply. |

If the zoom is between two steps, the key jumps to the next step. At the ends (1 and 64) you hear a low tone.

### Zoom with the mouse wheel

On the settings page NVZoom (group "View and split") there is the choice "Zoom with mouse wheel":

| Choice | Effect |
|---|---|
| off (default) | The mouse wheel stays unchanged. Safe for everyone who uses Ctrl+wheel in browsers. |
| Ctrl + wheel | Hold Ctrl and turn. Away from you means closer, towards you means farther away. |
| Ctrl + Alt + wheel | The same with Ctrl and Alt. |
| Ctrl + Shift + wheel | The same with Ctrl and Shift. |

**Exactly** the chosen keys count. With "Ctrl + wheel", Ctrl+Alt+wheel does not zoom but goes to the program. The new zoom is announced (when turning fast, only the final value). The wheel works only while the magnifier is on.

## 9. Reading

This chapter has four parts: reading along, speak tool, text view (with zones) and clipboard. The reading keys are in the layer. In the control panel they are on the tab **Lesen** (Reading).

All reading tools use the same mechanism as reading along: NVDA speaks word by word, and the magnifier highlights the spoken word. NVDA decides the voice, speed and volume.

### Reading along with word highlighting

NVDA reads, and the magnifier shows **the word being spoken**. The view follows the word. This is like AppReader and "speak and highlight" in ZoomText.

| Key (first NVDA+Z) | What happens |
|---|---|
| D | Read along from the text cursor. In the browser from the cursor in browse mode, otherwise from the focus. |
| Shift+D | Read along from the mouse pointer. In programs with text fields from the word under the mouse, in the browser from the start of the paragraph or link under the mouse. |
| D or Shift+D again | End reading along. |

**When it stops:** at Escape, Ctrl or any other key, at a focus change (other window, other field) or at the end of the text. Shift pauses NVDA's speech as always. The mark then stays where it is.

**The view follows the word without jitter.** It moves only when the word comes into the outer 12 percent of the view or lies completely outside.

**Settings** (settings page NVZoom: Reading, group "Read along"):

| Setting | Choice | Default |
|---|---|---|
| Form of the highlight | Block (semi-transparent), underline, frame | Block |
| Colour of the highlight | the marking colour (chapter 7) | Magenta |
| Opacity | fixed at 40 percent (applies to the block) | 40 |
| Unit of the highlight | Word, line, sentence | Word |

**Limits:**

- Programs without text access (pictures, some games, simple buttons): NVZoom says "NVZoom cannot read along here" and with D continues with NVDA's normal "Say all".
- Voices that do not report words: NVZoom says so and highlights only lines.
- If the program gives no rectangle for a word (some web pages), NVZoom shows the line or the whole object instead.
- If the magnifier is off, NVZoom still reads along, but without a mark.

### Searching and reading on from there

NVZoom has no search window of its own, it uses the search of NVDA. It works wherever NVDA shows a document in browse mode, for example on web pages.

1. Press **NVDA+Ctrl+F**, type the word, press Enter.
2. The match is now in the middle of the magnifier, large and highlighted like the spoken word when reading along.
3. **NVDA+F3** jumps to the next match, **NVDA+Shift+F3** to the previous one.
4. **NVDA+Z, then D** reads on from the match.

The highlight disappears as soon as you move on or switch windows.

### Speak tool

With **Q** in the layer you choose a region of the screen to be read aloud.

- **With the mouse:** a transparent window lies over the screen. Drag a region. When you let go, it is read aloud. A single click reads the line at that spot. Right mouse button or Escape cancels.
- **Without a mouse:** the arrow keys bring up a frame and move it (20 pixels, with Ctrl 100 pixels). Shift+arrow keys change its size. Enter reads aloud.

**How the text is found.** NVZoom asks NVDA, at a grid of points in the region, what lies there. Text fields and documents supply their lines, buttons and links their names. The words in the region are read, from top to bottom and left to right. If no text is found this way (pictures, drawn text), NVZoom uses **Windows text recognition (OCR)**. This takes a moment. It reads in the language that NVDA has set for text recognition. Any key ends the reading.

### Text view: prompter and ticker

**Ctrl+T** in the layer opens the text view. Ctrl+T again closes it. The text of the current document (in the browser: the page) from the text cursor to the end appears in a window, in large type and in a colour pair of your choice. This is like prompter and ticker in ZoomText. There are two kinds:

- **Prompter:** lines wrapped, the spoken word has a coloured background, the window scrolls along.
- **Ticker:** one line runs from right to left. The spoken word has a background and stays at about one third of the width. Below, the text appears small in a normal text field, so that NVDA can read it.

The window fills the screen or the lower half. The text is in a read-only text field. NVDA can read it with its reading commands.

| Key in the window | What happens |
|---|---|
| Space | Pause. Again: continue from the word where it stopped. |
| Left or right arrow | One word back or forward. In pause, NVDA says the word. |
| Up or down arrow | One sentence back or forward. |
| Plus or Minus | Text larger or smaller (steps of 4 points, 24 to 96). Applies to the next opening too. |
| F1 | Announce keys. |
| Escape | Close the text view. It also closes when you switch to another window. |

If "read aloud on opening" is off, the text view only shows the text. In the ticker the line then runs evenly, and Space stops it. The text view shows text only, no formatting (headings, bold type and pictures are missing).

### Zones

A **zone** has a name and is a region of the screen. It is either **fixed** (always the same place) or **relative to the window** of a program (it moves along when you move the window).

- **Create and change:** NVDA menu > Tools > NVZoom > **Manage …**, tab **Zones**. There you find: *New zone* (you drag the region as with the speak tool, then enter the name. If the region lies in a program window, NVZoom asks whether the zone should follow the window), *Rename*, *Delete*, *Read aloud* (for testing) and the checkbox **Report and read changes aloud**.
- **Reading aloud:** **Y** in the layer reads the zone chosen last. **Shift+Y** chooses the next zone, says its name and reads it.
- **Report changes:** every 2 seconds NVZoom checks whether the zone has changed. Then you hear a short tone, and the zone is read aloud (at most every 4 seconds per zone). For zones with a clock or an animation it reports constantly.
- The zones are stored in the file `%APPDATA%\nvda\nvZoom-zonen.json`. All NVDA profiles share the same zones.

### Read the clipboard

**J** in the layer reads the text that is on the clipboard (background reader). With the setting "Read clipboard: show the text in the text view" (default on) it appears in the text view while being read; otherwise it is only spoken.

NVDA itself **cannot** write speech to an audio file. The former option to also save the text as an audio file is no longer a field (niche function); it is off by default.

### Save text as an audio file

**Shift+J** in the layer saves text as an MP3 file, for example to listen to it on your phone. If text is selected, only that text is saved, otherwise the whole page or document. The tile **As audio file** on the Reading tab of the control panel does the same.

- The file is in the **Music** folder, subfolder **NVZoom**. It is named after the window. NVDA tells you when it is ready.
- Shift+J again cancels.
- The voices of Windows speak the text, without internet. If you use a Windows voice in NVDA, it is exactly that voice, at normal speed. Otherwise NVZoom takes a Windows voice in your language.
- Very long texts (more than 400,000 characters) are shortened; NVDA tells you.
- If Windows lacks the MP3 component (Windows "N"), you get a larger WAV file.

### AI help

AI help describes pictures, graphics, charts and the layout of a window. It is **off by default**. NVZoom does not bring its own AI but uses another free add-on: **AI Content Describer** by Carter Temm.

**Turning it on:** NVDA menu, Preferences, Settings, category NVZoom, at the very bottom "Let an AI describe pictures and windows". After OK an assistant opens:

1. It explains what will be downloaded and what you need.
2. The button **Download** gets the add-on from the NVDA Add-on Store. NVDA then restarts.
3. The new add-on asks whether it may download missing additional files. Answer Yes and confirm the message at the end with OK. The files need about 200 MB of space. NVDA restarts once more.
4. The assistant continues by itself. Choose your AI service and paste your key.

**Using it:**

- **X** in the layer takes a picture of the window in the foreground and has it described. The add-on shows the answer in its own window, NVDA reads it aloud.
- **Shift+X** opens the window for follow-up questions about the last picture.

**What you should know:**

- You need your own account and a key with an AI service. This can cost money. Many services have a minimum age.
- The picture goes to this service over the internet, but only when you press the key. It shows only the window in the foreground. Do not use AI help with confidential content.
- OpenRouter uses free models first. Their providers may be allowed to use your pictures for training.
- An AI can be wrong. Check numbers and names.
- With the check box "Answers in my language and following the description rules of NVZoom" the assistant enters a ready-made instruction: first one sentence saying what it is, then the most important things, axes and values for charts, and no solutions to school exercises.
- The add-on stores the key unencrypted in its settings on this computer.
- Further services and models are set in the NVDA settings, category AI Content Describer.

### Settings for the reading tools

Settings page NVZoom: Reading, group "Text view and clipboard":

| Setting | Choice | Default |
|---|---|---|
| Text view: kind | Prompter, Ticker | Prompter |
| Text view: place on the screen | Full screen, lower half | Full screen |
| Text view: read aloud on opening | on or off | on |
| Clipboard: show text in the text view | on or off | on |

**Colour pair and font** of the text view are those of the reading line (one reading look instead of two). Change the font size (24 to 96 points, default 48) in the text view with Plus and Minus.

**Limits:**

- Windows text recognition does not read handwriting. With very small or ornate type it makes mistakes.
- If reading is interrupted by a key, it is over. Only in the text view does it continue by itself after a moment when someone else interrupts (for example, an NVDA announcement).

## 10. Freeze views

A **freeze view** shows an area of the screen permanently magnified in its own box inside the magnifier, no matter where the magnifier is looking. This is handy for a clock, a status bar, a chat area or a formula bar. Up to four boxes can be shown at the same time (as in ZoomText).

**Create:** NVDA+Z, then **Ctrl+F**. A transparent selection window covers the screen (the same as for the speak tool). Drag a frame around the area with the mouse, or use the keyboard: arrow keys move the frame, Shift+arrow keys change its size, Enter confirms, Escape cancels. The box then appears at the top right of the magnifier (the next one in the next free corner), with a frame in the colour of the focus frame and a number from 1 to 4.

**Size:** The area is magnified twice as much as the magnifier (at most 16 times); the box takes at most 45 percent of the height and normally 45 percent of the width. For wide areas (status bar, line of text) it may become up to 95 percent wide, so that it magnifies at least as much as the magnifier.

**Live or still picture:** Normally a box is **live**: it always shows the current content of the area. As a **still picture** it shows the area as it was when it was switched on.

**Wide areas (line wrap):** A status bar, a line of text or the Excel formula bar is much wider than it is tall. In a box that may take up only a little less than half the width of the magnifier, it would barely get beyond 2x. NVZoom therefore cuts such an area automatically into pieces of equal width and shows them **one below the other** (the first piece on top), separated by a thin line in the frame colour. It uses as few lines as needed for the wanted magnification, at most eight; if even that is not enough, the number of lines with the greatest possible magnification. Example: a status bar 1500 pixels wide and 40 pixels high on a 4K screen, wanted at 8x, is shown in five lines at about 4.8x instead of about 2.4x. Small and tall areas stay on one line. When you create the box, NVDA announces "in N lines, one below the other". This also applies to still pictures and to the context view. An older magnifier engine without this function shows one line as before.

**Switch off:** NVDA+Z, then **Shift+F** switches all boxes off. Press Shift+F again within 8 seconds to delete the list.

**Manage:** NVDA menu > Tools > NVZoom > **Manage …**, tab **Freeze views** (or the tile "Freeze views" on the Tools tab of the control panel). It lists the boxes, and for each one: on/off, magnification, place (four corners, top centre, bottom centre), live or still picture, delete and new. Changes apply at once.

The boxes are saved (`%APPDATA%\nvda\nvZoom-einfrieren.json`) and come back the next time the magnifier starts. They work in all views; with a docked view or split they lie in the magnifier half. Colour filters, brightness and contrast also apply inside the box.

**Limits:** The area is a fixed place on the screen. If you move the window you are watching, the box stays at the old place; create it again. Inside the boxes "Sharp" is drawn as "Soft". In a still picture "smart invert" becomes plain inversion.

### Context view

The **context view** (like the context view of ZoomText) shows extra information that sits somewhere else on the screen **automatically** in a box inside the magnifier, as long as the focus is at the matching place. It is on by default. NVDA+Z, then **Shift+K** switches it on or off; NVDA announces it.

| Rule | When | What the box shows |
|---|---|---|
| Excel | The focus is in a spreadsheet cell. | The name box and the formula bar. |
| Search | The focus is in the result list of the Start menu or Windows search. | The search box, so that you can see what you typed. |
| Dialog | The focus is on a button such as OK, Cancel, Yes or No in a dialog. | The message text of the dialog. |
| Word | The caret is in commented text in Word. | The comment card next to the caret (column to the right of the page); otherwise the reviewing pane. |

**Search in Windows 11:** There the focus always stays in the search box; Windows only highlights the result. As soon as a result is highlighted (for example with Down Arrow), the box shows the search box if the magnifier is not showing it at that moment (if the magnifier follows the search box, nothing appears twice).

**Word comments:** As long as the caret is in commented text, the box shows the matching comment card from the column to the right of the page (the card closest to the caret). Without that column it shows the reviewing pane; if that is not open either, the box stays off. NVDA announces the comment text as usual.

The box sits **close to the focus** (above, below or beside it, without covering it); if nothing fits there, it sits in a corner. In **Excel** it sits at the edge opposite the cell (top centre or bottom centre), so that the rows above and below the active cell stay visible. It appears only when the information is not already visible in the magnifier, and it disappears when the focus leaves the place. When the magnifier is off, in the overview and in excluded programs the context view shows nothing.

The context view is the **fourth box** of the freeze views (with the number 4). While it is on, you can therefore create **at most three freeze views of your own**; an existing fourth one is not shown, but not deleted either. If you try to create a fourth one, NVDA announces this.

**Settings:** The settings page NVZoom: Advanced has the group **Context view** with two fields: on and off, and the **place** of the box (automatic, close to the focus, or a fixed place; available only when the context view is on). All rules (Excel, search, dialog, Word) always apply, the box appears only when the information is not already visible in the magnifier, and its magnification is automatic (twice the magnifier's, as for freeze views).

**Limits:** The places are found through roles, names and window classes that Excel and Windows report to NVDA. With another program version a place may not be found; then the box simply stays off.

## 11. The control panel

The control panel is the toolbar of NVZoom, as in ZoomText.

**Open:** **NVDA+Ctrl+Shift+O**, or **U** in the layer, or NVDA menu > Tools > NVZoom > **Control panel**. **Make small:** the same key again or **Escape**. The window then becomes the floating button (see below); it is not closed.

**When the magnifier starts** (key, zoom in, switch or automatically with NVDA), the control panel opens by itself and gets the focus. So people who know NVDA only through NVZoom find everything important right away. To turn this off: settings page NVZoom, group "Start", "Open control panel when the magnifier starts".

**Floating button:** If you minimize the control panel with the minimize button in its title bar, a round, semi-transparent button with a magnifier symbol stays on top of all windows, also above the magnified view, and it is not magnified. Clicking it opens the control panel again. Drag it with the mouse button held down to move it; NVZoom remembers the place. The control panel key (NVDA+Ctrl+Shift+O) also brings the window back. **Escape** in the control panel does the same as the minimize button: the window becomes small, the floating button appears and NVDA says so. If the choice list of a tile is open, Escape closes only the list. In NVDA you find the button with object navigation as the button "Open NVZoom control panel"; NVDA+Enter activates it.

**Layout:**

- At the top six **tabs**: Magnifier, Reading, Pointer, Colours, Split screen, Tools. Switch with **Ctrl+Tab** and **Ctrl+Shift+Tab**, on a tab also with **left arrow** and **right arrow**. Move between the tiles with the **arrow keys** or with **Tab**.
- Next to them the switch **Magnifier on/off** and an arrow to the **mini bar**. The mini bar shows only zoom and on/off.
- On the left the **magnification** with Minus, Plus and the quick choices 2×, 4×, 8× and 16×.
- On the right up to six **tiles** (two rows of three). Each tile shows a large symbol at the top and, if it is short, the key in the corner, below that its **name** and the current value in bold type. A large label to the right of the tile repeats name and key as soon as the mouse is over it or the tile has keyboard focus. The focus ring lies outside around the whole tile.

**Using it:**

- Click, **Space** or **Enter** does the same as the key: next value, or on and off.
- Tiles with several values have an arrow at the bottom right. Click it, press **Alt+Down arrow** or **F4** to open the list of all values. The list is drawn in the same design as the window (large text, a check mark at the current value, the highlight in the colour of the focus ring) and sits right below the tile. Keys: **Up arrow** and **Down arrow**, **Home**, **End**, **Page Up** and **Page Down** move the highlight, a **first letter** jumps to the next matching entry, **Enter** or **Space** chooses, **Escape** closes only the list, a click chooses, a click elsewhere closes it. NVDA says each entry with its name, its position ("2 of 5") and "current". On tiles that bundle several functions (for example "Find pointer") the list chooses the function; a click on the tile runs the one chosen last.
- NVDA announces name, value and key for every tile, for example "View: full screen, key Z".

**Colours of the window:** the default is **automatic**: the window follows Windows (light or dark mode, Yellow on black with high contrast). If you like, choose Dark, Light or Yellow on black on the settings page NVZoom: Advanced, group "Control panel", "Colours of the control panel".

### Tab Magnifier

| Tile | Key | What it does |
|---|---|---|
| View | Z | Change the view. |
| Split screen | T | On or off: programs from the "Split screen" tab unmagnified on the left, Windows magnified on the right. |
| Reading line, overview | E, O | Choice: switch the reading line or the overview on and off. A click toggles the one chosen last; the tile shows what is on. |
| Locator | Shift+O | Change the locator (marks the enlarged area). |

The colour filters are in the tab **Colours** only, no longer twice. Key only now (no tile any more): save magnifier picture (B), status (S) and measured values (Shift+S).

### Tab Reading

This tab holds everything about reading. There used to be a separate tab "Read aloud". It was only a second remote control for NVDA's speech and was dropped. You set voice, rate, volume, typing echo and punctuation in NVDA. The tile "Settings" on the Tools tab, choice "Voice and rate", opens NVDA's **Speech** page for that.

| Tile | Key | What it does |
|---|---|---|
| Read all | NVDA+Down arrow | Start or stop NVDA's "Say all". It reads in the program last used, from the text cursor. |
| Read along | D, Shift+D | Choice: off, from the text cursor (D) or from the mouse pointer (Shift+D). A click starts or ends reading along from the text cursor. |
| Speak tool | Q | Choose a region and read it aloud. |
| Text view | Ctrl+T | Open or close the text view. |
| Zone or clipboard | Y, J | Choice: read a zone aloud (Y and Shift+Y) or the clipboard (J). |
| As audio file | Shift+J | Saves the selected text, otherwise the whole page, as an MP3. |

### Tab Pointer

| Tile | Key | What it does |
|---|---|---|
| Mouse pointer | P | Size of the mouse pointer. |
| Pointer colour | Shift+P | Colour of the mouse pointer. |
| Find pointer | L, M | Choice: show rings around the mouse pointer (L) or bring the mouse into the view (M). |
| Text cursor | R | Highlight of the text cursor. |
| Pointer locator | Shift+L | Change the permanent mark around the mouse pointer. |
| Focus frame | F | On or off: extra frame around the element with the keyboard focus (off by default, because many programs draw their own). "Mouse follows" is key K. |

### Tab Colours

| Tile | Key | What it does |
|---|---|---|
| Colours | C | Change the colour filter. |
| Tint | none | Choose the tint. |
| Saturation | none | Choose the saturation. |
| Brightness | none | Choose the brightness. |
| Contrast | none | Choose the contrast. |
| Frame thickness | none | Thickness of the frames around focus, word and freeze view. |

### Tab Split screen

Instead of tiles, this tab shows an explaining sentence at the top and the list of programs below. Each row names the program, its window title (or "not open") and, on the right, where it stands: **magnified**, **left, for now** (until NVDA restarts) or **left, always**. A star ★ means: the program has its own settings.

- The **arrow keys** choose a program. **Space** or **Enter** cycles: magnified, left for now, left always, magnified. Clicking the field on the right of the row does the same.
- Button **Split screen**: split on or off (like NVDA+Shift+T).
- Button **Place**: like Space, for the chosen program.
- If an open program is set to "left", it moves to the apps side by itself (see "Split").

More under "Excluding apps" in chapter 5.

### Tab Tools

| Tile | Key | What it does |
|---|---|---|
| Camera | Ctrl+K | Shows a document camera or webcam in large size, or closes it (chapter 5, Camera). |
| Freeze | Ctrl+N | Freeze the view. |
| Context view | Shift+K | Box with extra information (for example the formula bar of Excel) on or off. |
| Keys and manual | H | Choice: announce all keys of the layer (H) or open this manual in the browser. |
| Settings | none | Choice: settings page NVZoom, "Voice and rate" (NVDA's settings on the Speech page) or "Manage" (for example the freeze views, fixed boxes showing a screen area). |
| Own settings | Shift+U | Keeps the current settings for the program you were last in, or turns them off again (see chapter 12). The tile shows which program it applies to. |

### Voice commands

You can control the magnifier with single words. This is off by default.

1. Turn it on: NVDA menu, Settings, category NVZoom, at the very bottom "Allow voice commands".
2. **Press NVDA+Z, then W (as in word).** A high tone means: speak now.
3. Say a command. A short high tone means understood, a low tone means not understood.

The microphone listens for 6 seconds at most and closes after the first command it understands. NVDA+Z, W once more cancels. Recognition runs on your computer. Nothing is recorded and nothing is sent to the internet.

| You say | What happens |
|---|---|
| bigger, smaller | change the magnification |
| zoom two, three, four, six, eight, ten, sixteen | fixed magnification |
| no magnification | switch between magnification and 1x |
| magnifier on, magnifier off | turn the magnifier on or off |
| invert colors, next color | change the colours |
| find mouse, pointer size | show the pointer, change its size |
| split screen, other screen | splitting on or off, move the program over |
| overview, freeze picture, toggle frame | on or off |
| move up, move down, move left, move right, go to center | move the view |
| read aloud | read along from the caret |
| control window, say status | show the control panel, hear the status |
| help | hear all commands |

- **Quiet helps.** In a noisy room Windows often does not understand the commands. A headset helps.
- **NVDA must be quiet too.** NVZoom interrupts NVDA while listening. If NVDA speaks anyway, press Ctrl.
- **Language:** with NVDA in German the German words apply, otherwise the English ones. Windows must have speech recognition installed for that language.

## 12. Settings per program, export and import

### Settings for one program

NVZoom can remember different settings for each program. For example strong zoom in Word and weak zoom in the browser.

1. Set the magnifier the way it should be in that program.
2. Open the NVZoom window, tab **Tools**, and press the tile **Own settings** (it applies to the program you were last in). Or bring the program to the foreground and press **NVDA+Z, then Shift+U**.
3. NVZoom creates an NVDA configuration profile called "NVZoom - winword" (for Word; the program name is lower case and without .exe). It writes the current NVZoom values into it and says, for example: "Microsoft Word now remembers its own settings".
4. As soon as this program is in the foreground, NVDA switches the profile, and the magnifier takes over the values at once. If you change anything about the magnifier in that program, it goes into that program's profile.

Good to know:

- Only the **NVZoom values** go into the profile, no other NVDA settings. The values that apply to the whole add-on are not included: start with NVDA, excluded programs, and whether the assistant has been shown.
- If an NVDA window is in front (for example the settings), the last used foreign program counts.
- If the program already has its own settings, Shift+U turns them off without asking. If that was a mistake, press it once more within a minute: exactly the old values are back.
- In the NVZoom window, tab **Split screen**, programs with their own settings have a star ★. The tile **Own settings** in the tab Tools turns them off again.
- You also see all profiles in NVDA's "Configuration profiles" dialog. There you can change the trigger by hand.

### Export and import

On the settings page **NVZoom**, group **Back up** (at the very bottom):

- **Export settings…** saves the most recently saved NVZoom values to a file (default name `NVZoom-Einstellungen.json`). The file is text and can be read with any editor.
- **Import settings…** reads such a file. Every value is checked: unknown entries are ignored, values of the wrong type are skipped, numbers outside the limits are adjusted to the limits. Afterwards NVZoom announces how many settings were taken over. Close the settings with **OK** so that everything takes effect. Changes you made earlier on the same page then do not apply.
- A file that is not JSON or does not come from NVZoom is rejected with an error message. Nothing changes.

With export and import you can take your settings to another PC or back them up.

## 13. The settings pages

Open: **NVDA menu > Preferences > Settings…**. NVZoom has **three pages** (categories) there. So that the first page stays short, rarely needed details are on the third. All settings apply at once and after a profile switch. Each page saves only its own fields.

- **NVZoom** – what you change often. The tile Settings in the control panel opens this page.
- **NVZoom: Reading** – everything about reading.
- **NVZoom: Advanced** – details.

**Every field explains itself.** Each field has one sentence about what it does and one about when you need it. You see it as a tooltip when the mouse is over the field, and NVDA announces it as the description of the field. **F1** on a field opens this manual at the matching place.

**Fields that apply only sometimes** stay in place and are switched off then (NVDA reports them as unavailable): the size of the magnifier only for a view other than full screen, the share only with split, the locator only with a docked view or split, the reading-line fields only when the reading line is on, the place of the context box only when the context view is on, the condition of the pointer locator only when the pointer locator is on.

### Page NVZoom

| Group | What is there |
|---|---|
| Magnification and colours | Magnification, colour filter, brightness, contrast. |
| Mouse pointer and markings | Mouse pointer size and colour, pointer locator (kind), text cursor (kind), focus frame (off, frame, block, underline), marking colour, marking strength. At the end of the page the group Frame with the frame thickness. |
| View and split | View, size of the magnifier, split, share at split, locator (kind). |
| Start | Magnifier at NVDA start, open control panel when the magnifier starts, button **Setup assistant …**. |
| Several screens | At the very end of the page: Magnify on (all screens or only one screen). |
| New versions | At the end of the page: search for new versions at startup (default on). |

### Page NVZoom: Reading

| Group | What is there |
|---|---|
| Reading line | Show reading line, height, colour pair, font, edge (bottom or top). Colour pair and font also apply to the text view. |
| Read along | Shape and unit of the highlight (the colour is the marking colour). |
| Text view and clipboard | Text view (kind, place, read aloud), show the clipboard in the text view. |

### Page NVZoom: Advanced

| Group | What is there |
|---|---|
| Zoom steps, alignment and scrolling | Zoom steps, alignment and margin, speed of continuous scrolling, smooth gliding. |
| Tracking and mouse | Magnifier follows (everything, text and mouse, mouse only), jump briefly to messages and tooltips, mouse follows focus, zoom with mouse wheel. |
| Pointer locator | When the pointer locator is shown (always or only when the mouse moves). |
| Context view | On and off, place of the box. |
| Control panel | Colours of the control panel (automatic, Dark, Light, Yellow on black). |
| For experts | Smoothing (default Sharp). |

The lists **Zones** and **Freeze views** are not on the settings pages but in the dialog **Manage …** (NVDA menu > Tools > NVZoom). Which programs are magnified and which have their own settings is in the NVZoom window, tab **Split screen**.

**Back up:** At the end of the page NVZoom there are the buttons **Export settings …** and **Import settings …** (see chapter 12).

**Magnifier at the start of NVDA** ("Magnifier when NVDA starts"): "Off: I switch the magnifier on myself" (default), "On: the magnifier starts with NVDA", or "As when NVDA was last closed". With the third choice the magnifier starts only if it was on when NVDA was last closed. The start comes a few seconds after the add-on has loaded.

**Setup assistant …:** The button at the end of the group Start opens the assistant with the most important questions. It applies its choice directly; unsaved changes on the NVZoom pages are then no longer saved (NVZoom asks first).

**Automatic and fixed:** Some former fields no longer exist because there is only one sensible choice for them. ClearType colour fringes are always removed. The **quality always adjusts automatically**: the magnifier measures how long a picture takes and, on a slow computer, chooses a lighter display by itself. This happens invisibly, without an announcement and without a sign. On a fast computer nothing happens. **Rewrite text** is no longer a switch, and the smoothing is only on the Advanced page now. Also fixed: the markings are always visible, the locator does not blink, the highlight of reading along has 40 percent opacity, the hint at the top of the picture while the magnifier layer is open always appears, and the context-view rules always apply.

Some fields appear only if the magnifier engine can do them. An older version does not show them.

### Announcing new versions

About 15 seconds after NVDA starts, NVZoom asks openlearnspace.org whether a newer version exists (then every 24 hours; it is announced at most once per NVDA session). If there is one, NVDA says so and a small dialog asks: **Download** opens the download page in the browser, **Later** asks again at the next start of NVDA, **Do not announce this version again** remembers the number (an even newer version is announced again). NVZoom never installs anything by itself; no personal data is sent. To switch it off: on the page **NVZoom**, at the very bottom, group **New versions**, **Search for new versions at startup**. It never searches on the sign-in screen or in the Store version of NVDA.

## 14. For switchers from ZoomText

The keys are chosen so that you find the same letters again.

### The difference in principle

In ZoomText you press the ZoomText key (Caps Lock) plus Space and then **one single key**. ZoomText calls this command mode. In NVZoom it is called the **magnifier layer**. It works like this:

1. Press **NVDA+Z** and let go. With Caps Lock as the NVDA key, this is Caps Lock+Z.
2. Press the key you know from ZoomText.

Why not Caps Lock+Space? If Caps Lock is the NVDA key, that is NVDA+Space. In NVDA this key switches between browse mode and focus mode, and it cannot be touched.

### ZoomText keys and NVZoom keys

In the layer (first NVDA+Z, then the key):

| ZoomText | NVZoom in the layer | Note |
|---|---|---|
| Zoom in or out: Up or Down arrow | Up arrow or Down arrow | The layer stays open for 2 seconds. |
| Switch zoom and 1x: Enter | Enter | The magnifier remembers the magnification. |
| ZoomText on or off: Ctrl+Enter | Ctrl+Enter | Magnifier on or off. |
| C: enhance colour | C | Next colour filter. |
| Smart Invert: I | I | Works with pixels and so applies in every program. |
| P: pointer | P | Size. Plus Shift+P for the colour. |
| R: caret | R | Next kind of highlight. |
| L: locator | L | Find pointer. Plus Shift+L for the permanent pointer locator. |
| F: focus | F | Focus frame. |
| Z: window type | Z | Next view. |
| O: overview | O | Plus Shift+O for the view locator. |
| Ctrl+N: freeze | Ctrl+N | Freeze the view. |
| E: live text view | E | Reading line. |
| AppReader: Caps Lock+Alt+R | D | Read along. Plus Shift+D from the mouse. |
| Ctrl+U: user interface | U | Control panel. |
| Shift+arrows: move | Shift+arrow keys | A quarter of the view. |
| Ctrl+arrows: jump | Ctrl+arrow keys | To the screen edge. |
| Ctrl+Shift+arrows: scroll | Ctrl+Shift+arrow keys | Continuous scrolling. |
| Ctrl+Home: to the centre | Home | View to the centre of the screen. |
| Save view and go back | G and Shift+G | Only until NVDA is closed. |
| F1: command help | H or F1 | Announce keys. |
| Speak tool | Q | Drag a region and read it aloud. |
| Text view: prompter, ticker | Ctrl+T | Text view. |
| Zones | Y and Shift+Y | Read zone, next zone. |
| Background reader | J | Read the clipboard aloud. |

### What NVZoom has in addition

Keys that ZoomText does not have: M (bring mouse), K (mouse follows), A (exclude program), S and Shift+S (status and measured values), B (save magnifier picture), T (split), Alt+arrow keys (split line), Shift+U (settings for one program), Shift+I (system information).

In addition: zoom up to 64x in fine steps, brightness inverted, saturation, split with real window management, lens window and line lens, edge-sharp smoothing and an invisible quality control for old computers.

### What is different

- **Configurations** (groups of settings) are called **profiles** in NVDA. You create a profile for a program with Shift+U (chapter 12). You find everything else about profiles in NVDA's user guide.
- **Settings** are in NVDA's settings dialog, not in a window of their own. The control panel is the toolbar.
- **Setup assistant:** There is one, called "NVZoom: Set up". You open it with the **Setup assistant …** button on the NVZoom settings page.
- **Reading aloud** is done by NVDA, not by the magnifier. You set voice, speed, keyboard echo and punctuation in NVDA. The tile "Settings" on the Tools tab of the control panel, choice "Voice and rate", opens NVDA's Speech page.

### What NVDA does itself

- Speech output: voice, speed, pitch, volume, speech mode, punctuation.
- Echo while typing, mouse echo, announcing time and date.
- "Say all" (NVDA+Down arrow).
- Searching in the document and the elements list (NVDA+F7).
- Text recognition (OCR) for the navigator object with NVDA+R.
- Braille.

### What ZoomText has and NVZoom does not have yet

- **Free speech.** NVZoom only understands its fixed voice commands (chapter 11). For free speech, Windows 11 has its own voice access.
- **Scripts and control from outside:** not available.

## 15. Solving problems and limits

### Try first

1. **The magnifier does not start.** Press NVDA+Z, then S. NVDA announces the status. If NVDA says that the magnifier engine is missing or a newer engine is needed, install the add-on again and restart NVDA.
2. **A key does nothing.** In NVDA's "Input gestures" dialog, category NVZoom, check whether another assignment overrides the key. Press NVDA+Z, then H. NVDA then announces all keys.
3. **The picture stutters.** Check the measured values: NVDA+Z, then Shift+S. The automatic quality adjustment is always on and works invisibly; the measured values give the numbers.
4. **The picture looks wrong.** Switch the magnifier off with NVDA+Shift+W and on again. If it still looks wrong, set the smoothing to Soft (settings page NVZoom: Advanced, group For experts).
5. **NVDA+Shift+W does nothing (Caps Lock as NVDA key).** With NVDA's laptop keyboard layout, **NVDA+Shift+Z** is sleep mode: NVDA then ignores all NVDA keys in that program. Press NVDA+Shift+Z again. To check: NVDA+1 (input help), then press Caps Lock+Shift+W - NVDA says what the key does. If NVDA only says "W" or "Shift", the key does not arrive (some keyboards cannot report Caps Lock, Shift and W at the same time). Then use NVDA+Control+Shift+Z.

### System information for bug reports

Press **NVDA+Z, then Shift+I**. NVZoom copies a text to the clipboard and says "System information copied". The text contains:

- NVDA version, add-on version, Windows version,
- whether the magnifier engine is present and what it can do,
- the graphics (feature level, quality step),
- all screens with size and scaling,
- all NVZoom settings.

Paths with your user name are not included. Paste the text into your bug report.

With **NVDA+Z, then B** (or **Print Screen**) you save the picture of the magnifier. NVZoom puts it as a PNG file into the folder **Pictures\NVZoom** (the name contains date and time, for example `NVZoom 2026-11-12 14.30.05.png`) and on the clipboard at the same time. So you can paste it straight into an e-mail or a document with Ctrl+V. NVDA says "Magnifier picture saved". The normal Print Screen key and the Snipping Tool do not show the magnifier, because the magnifier is excluded from screenshots.

### Old or weak computer

- Automatic quality (chapter 13) lowers the display by itself and invisibly when things get too slow.
- With an **old graphics card** (Direct3D feature level 10_0 or 10_1), the magnifier runs with a simple display: magnifying off, bilinear or bicubic, all colour filters except smart invert, pointer, frames, text cursor, reading line. "Edge-sharp" then draws bicubic, "smart invert" like "normal". NVZoom chooses this silently, without an announcement.

### Limits, honestly said

- **Several screens.** The magnifier can capture several screens, but switching between them is **not tested on a PC with two real screens**, only with simulated ones. Try it carefully and report what happens. If one screen must never be magnified, choose "Magnify on" (chapter 5, Several screens).
- **Windows sign-in screen and security prompts (UAC).** The magnifier works there only if NVZoom is copied into NVDA's system configuration (chapter 2). Without that step use the Windows Magnifier (Windows key+Plus). Whether the magnifier comes back cleanly after such a prompt has not been checked. If in doubt, switch it off and on again.
- **Start menu and notifications.** Whether they lie above or below the magnifier has not been finally checked. If a window lies above the magnifier, it appears small and unmagnified at its real place. NVDA reads notifications aloud if you choose so in NVDA's settings.
- **Portable NVDA.** There the magnifier does not lie above windows with administrator rights and system prompts. Only the installed NVDA has the right for that (UIAccess).
- **Old programs without support for Windows scaling (DPI).** With scaling above 100 %, Windows reports the position of single characters wrongly for them (at 200 % only half as far from the window edge). The word highlight when reading along and the text cursor then appear at the wrong place. This is caused by Windows, not by NVZoom; modern programs (Notepad, Word, Edge) are not affected.
- **Programs with administrator rights and fixed window sizes** cannot be adjusted by the split.
- **Reading along** needs programs that give their text to NVDA (chapter 9).
- **No effect on Windows.** NVZoom changes no Windows settings.

### Report a problem

NVDA menu > Tools > NVZoom > **NVZoom: Report a problem**. Describe what happened and press **Send**. An e-mail address for questions is optional. Sent along: versions of the add-on, NVDA and Windows, language, braille display and synthesizer. Errors from the NVDA log are only included if you tick the box. You can assign your own key under Input gestures, category NVZoom.

### The picture flickers: record a picture log

If the picture flickers or keeps getting blurry: NVDA menu > Tools > NVZoom > **Record picture log (15 seconds)**, then do what makes it flicker. NVZoom must be on. After 15 seconds there is a file "NVZoom-Bildprotokoll-…csv" on the desktop that you can send with your report. It contains only numbers (times, how many parts of the picture were recalculated, magnification, filter), no texts and no pictures. You can assign your own key under Input gestures, category NVZoom.

## 16. Quick reference

### Magnifier layer (first NVDA+Z)

| Key in the layer | Function |
|---|---|
| H or F1 | Announce keys |
| Escape | Leave the layer |
| Up arrow or Numpad Plus | Zoom higher |
| Down arrow or Numpad Minus | Zoom lower |
| Enter or Numpad Enter | Switch zoom and 1x |
| Ctrl+Enter or Ctrl+Numpad Enter | Magnifier on or off |
| Z or V | Next view |
| T | Split screen on or off |
| Alt+arrow keys | Split line 5 percent |
| Alt+Shift+arrow keys | Split line 1 percent |
| O | Overview |
| Shift+O | Locator next |
| Ctrl+N | Freeze |
| Ctrl+F | New freeze view |
| Shift+F | Freeze views off (twice: delete) |
| Shift+K | Context view on or off |
| Shift+B | Bold text on or off |
| N | Only one screen magnified, or all |
| Shift+N | Program to the other screen or back |
| W | Say a voice command |
| E | Reading line |
| Shift+E | Reading line at the top or bottom |
| A | Magnify program: yes, not now, never |
| C | Next colour filter |
| I | Smart invert |
| P | Pointer size |
| Shift+P | Pointer colour |
| L | Find pointer |
| Shift+L | Pointer locator next |
| R | Highlight text cursor |
| F | Focus frame |
| Shift+arrow keys | Move view |
| Ctrl+arrow keys | View to the edge |
| Ctrl+Shift+arrow keys | Continuous scrolling |
| Home | View to the centre |
| G | Remember view |
| Shift+G | Restore remembered view |
| M | Bring mouse into the view |
| K | Mouse follows |
| D | Read along from text cursor |
| Shift+D | Read along from mouse |
| Q | Speak tool |
| Ctrl+T | Text view |
| Y | Read zone |
| Shift+Y | Next zone |
| J | Read clipboard |
| Shift+J | Save text as audio file |
| X | Have a window described by an AI |
| Shift+X | Follow-up question to the AI |
| Ctrl+K | Camera |
| U | Control panel |
| Shift+U | Own settings for the program on or off |
| S | Announce status |
| Shift+S | Announce measured values |
| B or Print Screen | Save magnifier picture |
| Shift+I | Copy system information |

### Direct keys

| Direct key | Function |
|---|---|
| NVDA+Shift+W or NVDA+Ctrl+Shift+Z | Magnifier on or off. |
| NVDA+Shift+Plus or NVDA+Ctrl+Shift+U or NVDA+Ctrl+Shift+Numpad Plus | Increase magnification. |
| NVDA+Shift+Minus or NVDA+Ctrl+Shift+J or NVDA+Ctrl+Shift+Numpad Minus | Decrease magnification. |
| NVDA+Shift+I | Invert colours on or off (smart: photos stay). |
| NVDA+Shift+T | Split screen on or off. |
| NVDA+Shift+L | Overview on or off. |
| NVDA+Alt+arrow keys | Pan the view. |
| NVDA+Shift+Alt+arrow keys | View to the screen edge. |
| NVDA+Ctrl+W or NVDA+Ctrl+Shift+O | Show or hide the NVZoom window. |
| NVDA+Z | Open the magnifier layer (then a single key, H = help). |

### Important paths in the NVDA menu

| Where | What |
|---|---|
| NVDA menu > Tools > NVZoom > Control panel | Control panel |
| NVDA menu > Tools > NVZoom > Settings … | Settings page NVZoom (with the Setup assistant … button) |
| NVDA menu > Tools > NVZoom > Manage … | Dialog "Manage NVZoom" with the tabs Zones and Freeze views. **Ctrl+Tab** switches tabs |
| NVDA menu > Tools > NVZoom > Manual | This manual |
| NVDA menu > Tools > NVZoom > Record picture log (15 seconds) | Measurements to the desktop when the picture flickers |
| NVDA menu > Preferences > Settings…, categories NVZoom, NVZoom: Reading and NVZoom: Advanced | The three settings pages |
| NVDA menu > Preferences > Input gestures…, category NVZoom | Change keys |
| NVDA menu > Configuration profiles… | View and change profiles |
